#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION

#include "ControllerSession.h"

#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using Cmd = EepromEmulatedCommand;
using Reg = SystemRegister;

// DS00003421B pp. 324, 331–334, 367, 369–370 and DS00003422B
// pp. 346, 353–356, 389, 391–392. Only this emulation service writes
// the upper DATA bytes or acknowledges commands through the PDI.
constexpr std::uint16_t event = 1u << 5, emulation = 1u << 5;
constexpr std::uint16_t busy = 1u << 15, commandMask = 7u << 8;
constexpr std::uint16_t errors = 0x2800;
constexpr std::uint16_t loading = 1u << 12;
constexpr std::uint16_t dataAddress = 0x508;
// Three observed microsecond ticks cover 1.5 us even across a tick edge.
constexpr unsigned dataHoldUs = 3;

EepromEmulationResult outcome(Operation op, Code code) noexcept {
    EepromEmulationResult result{};
    result.detail.code = code;
    result.detail.operation = op;
    return result;
}

unsigned dataWidth(unsigned offset, unsigned count) noexcept {
    if (!(offset % 4) && count >= 4) return 4;
    return !(offset % 2) && count >= 2 ? 2 : 1;
}

unsigned dataFrames(unsigned offset, unsigned count) noexcept {
    unsigned frames{};
    while (count) {
        const auto width = dataWidth(offset, count);
        offset += width;
        count -= width;
        ++frames;
    }
    return frames;
}

bool staticFraming(const SpiProfile& profile) noexcept {
    (void)profile;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (profile.directWait != DirectWait::Continuous) return false;
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    if (profile.setConfig || profile.longFrames || profile.higherDirectClock || profile.segments) return false;
#endif
#endif
    return true;
}
} // namespace

std::uint8_t emulationBootPdi(Device device, std::uint8_t selector) noexcept {
    if (device != Device::Lan9253 && device != Device::Lan9254) return 0;
    // Tables 13-3/13-4, DS00003421B pp. 369–371 and DS00003422B pp. 391–393.
    constexpr std::uint8_t modes[]{0x80,0x95,0x91,0x93,0x82,0x05};
    if (selector >= sizeof(modes)) return 0;
    if (selector == 1 && device == Device::Lan9254) return 0x97;
    return modes[selector];
}

bool detail::emulationPdiMatches(std::uint8_t boot, std::uint8_t loaded) noexcept {
    if (boot == 0x80 || boot == 0x82) return loaded == 0x80 || loaded == 0x82;
    return boot && (loaded == boot || (boot >= 0x90 && loaded == boot - 8));
}

Controller::Controller(const EmulationPorts& ports, StartupBoard board) noexcept
    : port_{}, profile_{}, board_(board), emulationPorts_(&ports) {
    if (board.emulationSelector) bindEmulation();
}

void Controller::selectEmulationPort(bool loaded) noexcept {
    emulationLoaded_ = loaded;
    emulationReloaded_ = false;
    if (!emulationPorts_) return;
    if (const auto* spi = std::get_if<EmulationSpiPorts>(emulationPorts_)) {
        port_ = loaded ? spi->loaded : spi->boot;
        profile_ = loaded ? spi->loadedProfile : spi->bootProfile;
    }
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    else {
        const auto& parallel = std::get<EmulationParallelPorts>(*emulationPorts_);
        auto* bus = loaded ? parallel.loaded : parallel.boot;
        port_ = {bus, 3 + 16 * 4, observeParallel, nullptr};
        profile_ = {bus->profile_.device, bus->direct() ? SpiPdi::Direct : SpiPdi::Compatibility,
                    parallel.designRevision, 0, 1, 1, true};
    }
#endif
    profile_.externalEepromDefaults = true; // Internal framing only, never public probe admission.
}

void Controller::bindEmulation() noexcept {
    const auto selector = *board_.emulationSelector;
    if (board_.addressBytes || (board_.emulationAleHigh && selector != 2)) return;
    if (!emulationPorts_) {
        bool portMatch = true;
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
        portMatch = detail::beckhoffPortMatches(profile_, port_);
        if (port_.beckhoff)
            portMatch &= board_.spiConfiguration == detail::beckhoffConfiguration(*port_.beckhoff);
#endif
        emulationBound_ = emulationBootPdi(profile_.device, selector) == static_cast<std::uint8_t>(profile_.pdi) &&
                          portMatch && staticFraming(profile_) && StartupRecipe(profile_, board_, 1).next();
    } else if (const auto* spi = std::get_if<EmulationSpiPorts>(emulationPorts_)) {
        const auto& boot = spi->bootProfile;
        const auto& loaded = spi->loadedProfile;
        const auto pdi = emulationBootPdi(boot.device, selector);
        auto bootBoard = board_;
        bootBoard.spiConfiguration = 0;
        bool portMatch = true;
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
        portMatch = detail::beckhoffPortMatches(boot, spi->boot) && detail::beckhoffPortMatches(loaded, spi->loaded);
        if (pdi == 5 && spi->boot.beckhoff && spi->loaded.beckhoff) {
            bootBoard.spiConfiguration = static_cast<std::uint8_t>(detail::beckhoffConfiguration(*spi->boot.beckhoff));
            portMatch &= spi->boot.beckhoff->selectHigh == spi->loaded.beckhoff->selectHigh &&
                board_.spiConfiguration == detail::beckhoffConfiguration(*spi->loaded.beckhoff);
        }
#endif
        const auto capacity = [](SpiProfile p, const SpiPort& port) {
            p.externalEepromDefaults = true;
            const auto signature = hostReadBytes(p);
            if (!signature || signature > port.maxBytes) return false;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
            if (p.pdi == SpiPdi::Direct)
                return planDirect(p, {DirectCommand::FastRead, 0x504, 4}, port.maxBytes).ready();
#endif
            return true;
        };
        emulationBound_ = spi->change.select && portMatch && boot.device == loaded.device &&
            boot.revision == loaded.revision && pdi == static_cast<std::uint8_t>(boot.pdi) &&
            (boot.pdi != SpiPdi::Compatibility || spi->csrTailUs) &&
            staticFraming(boot) && staticFraming(loaded) && spi->boot.observe && spi->boot.exchange &&
            spi->loaded.observe && spi->loaded.exchange &&
            capacity(boot,spi->boot) && capacity(loaded,spi->loaded) &&
            StartupRecipe(boot, bootBoard, 1).next() && StartupRecipe(loaded, board_, 1).next();
    }
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    else {
        const auto& parallel = std::get<EmulationParallelPorts>(*emulationPorts_);
        if (!parallel.boot || !parallel.loaded || !parallel.change.select) return;
        const auto& boot = parallel.boot->profile_;
        const auto& loaded = parallel.loaded->profile_;
        const auto validPort = [](const ParallelBinding& binding) {
            const auto& port = binding.port_;
            return port.observe && port.latchAddress && port.readUnit && port.writeUnit &&
                   port.releaseBus && port.cycleUs;
        };
        emulationBound_ = boot.device == loaded.device && boot.pdi == emulationBootPdi(boot.device, selector) &&
            boot.strobes == ParallelStrobes::ReadWrite && !boot.selectHigh && !loaded.selectHigh &&
            !boot.readHigh && !boot.writeHigh && !boot.qualifyAle &&
            boot.aleHigh == board_.emulationAleHigh && boot.wait == ParallelWait::Fixed && !boot.waitHigh &&
            !boot.nonPostedWrite && !boot.delayReadAck && !boot.byteEnableHigh &&
            validPort(*parallel.boot) && validPort(*parallel.loaded) &&
            StartupRecipe(boot, parallel.designRevision, board_, 1).next() &&
            StartupRecipe(loaded, parallel.designRevision, board_, 1).next();
    }
#endif
    // The verified declaration authorizes the same static serial framing.
    // Public discovery and external EEPROM commands still check the binding.
    if (emulationBound_) {
        selectEmulationPort(false);
        profile_.externalEepromDefaults = true;
    }
    else profile_.clockHz = 0;
}

Controller::EepromEmulation::~EepromEmulation() {
    if (!session_) return;
    result_.detail.code = Code::Invalidated;
    release();
}

void Controller::EepromEmulation::release() noexcept {
    auto& d = result_.detail;
    d.open.writePossiblyCommitted |= mayHaveWritten_ && d.code != Code::Success;
    if (d.open.writePossiblyCommitted || d.open.csrCommandOutstanding || d.open.busNotReleased) {
        owner_.revokedGeneration_ = session_->system_.last().generation;
        owner_.emulationGeneration_.reset();
    }
    session_->releaseField(d);
    session_->~Session();
    session_ = nullptr;
    data_ = nullptr;
    result_.checkAfterUs.reset();
    if (d.code != Code::Success) result_.request.reset();
}

bool Controller::EepromEmulation::changePort(bool loaded, std::int64_t deadlineUs, OperationResult& d) noexcept {
    const auto& ports = *owner_.emulationPorts_;
    const auto change = std::visit([](const auto& pair) { return pair.change; }, ports);
    const auto before = owner_.port_.observe(owner_.port_.context);
    const auto previous = session_ ? session_->system_.last() : owner_.last_;
    if (before.nowUs < previous.nowUs) {
        d.attempt.invalidTime = true;
        d.code = Code::ClockError;
        return false;
    }
    if (before.nowUs >= deadlineUs) {
        d.attempt.deadlineReached = true;
        d.attempt.deadlineAfterReturn = d.attempt.requested != 0;
        d.code = Code::Deadline;
        return false;
    }
    if (session_ && before.generation != previous.generation) {
        d.attempt.generationChanged = true;
        d.code = Code::Invalidated;
        return false;
    }
    const auto switched = change.select(change.context, loaded, deadlineUs);
    owner_.emulationPortUncertain_ = true;
    d.nativeError = switched.nativeError;
    d.cleanupError = switched.cleanupError;
    d.open.busNotReleased |= switched.open.busNotReleased || switched.cleanupError != 0;
    if (switched.code != Code::Success || switched.nativeError || d.open.busNotReleased ||
        switched.attempt.clocks == ClockActivity::Possible || switched.sent || switched.received) {
        d.code = d.open.busNotReleased ? Code::CleanupError :
                 (switched.code == Code::Pending || switched.code == Code::Success) ? Code::TransferError : switched.code;
        return false;
    }
    owner_.selectEmulationPort(loaded);
    const auto after = owner_.port_.observe(owner_.port_.context);
    owner_.emulationPortGeneration_ = before.generation;
    d.attempt.generationChanged |= before.generation != after.generation;
    d.attempt.invalidTime |= after.nowUs < before.nowUs;
    d.attempt.deadlineReached |= after.nowUs >= deadlineUs;
    if (d.attempt.deadlineReached && d.attempt.requested) d.attempt.deadlineAfterReturn = true;
    if (d.attempt.generationChanged || d.attempt.invalidTime || d.attempt.deadlineReached) {
        d.code = d.attempt.generationChanged ? Code::Invalidated :
                 d.attempt.invalidTime ? Code::ClockError : Code::Deadline;
        return false;
    }
    owner_.last_ = after;
    owner_.emulationPortUncertain_ = false;
    if (session_) {
        auto& system = session_->system_;
        system.resume(after);
        system.continueWire(after.nowUs, 0, 0); // New endpoint may run at a different rate.
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
        if (owner_.parallelBinding()) system.bootstrapParallel();
#endif
    }
    return true;
}

EepromEmulationResult Controller::EepromEmulation::poll(std::int64_t deadlineUs, std::uint16_t csrPolls) noexcept {
    constexpr auto op = Operation::EmulationPoll;
    if (session_ || owner_.busy_) return outcome(op, Code::Busy);
    if (!owner_.emulationBound_ || !csrPolls || deadlineUs < 0) return outcome(op, Code::InvalidRequest);
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    if (owner_.powerHold_ != PowerHold::None) return outcome(op, Code::NotReady);
#endif
    if (!owner_.port_.observe || (!owner_.port_.exchange
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
        && !owner_.parallelBinding()
#endif
    )) return outcome(op, Code::InvalidPort);
    if (owner_.port_.maxBytes < hostReadBytes(owner_.profile_)) return outcome(op, Code::FrameTooLarge);
    const bool ready = owner_.state_ == AccessState::Ready;
    owner_.busy_ = true;
    auto now = owner_.port_.observe(owner_.port_.context);
    owner_.busy_ = false;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    // Both endpoints share the physical bus and transfer counter. Check
    // quarantine before reconfiguring pins or admitting any bus cycles.
    if (const auto* pair = std::get_if<EmulationParallelPorts>(owner_.emulationPorts_)) {
        for (auto* bus : {pair->boot, pair->loaded}) {
            if (!bus->faultGeneration_) continue;
            if (!bus->externalReset_ || bus->faultGeneration_ == now.generation) {
                auto result = outcome(op, Code::Invalidated);
                result.detail.open.parallelResetRequired = true;
                return result;
            }
            bus->faultGeneration_.reset();
            bus->externalReset_ = false;
        }
    }
#endif
    if (owner_.revokedGeneration_ == now.generation) return outcome(op, Code::Invalidated);
    if (now.nowUs < 0 || now.nowUs < owner_.last_.nowUs) {
        owner_.state_ = AccessState::Closed;
        owner_.emulationGeneration_.reset();
        auto result = outcome(op, Code::ClockError);
        result.detail.attempt.invalidTime = true;
        return result;
    }
    if (now.nowUs >= deadlineUs) {
        auto result = outcome(op, Code::Deadline);
        result.detail.attempt.deadlineReached = true;
        return result;
    }
    // One advance for a completed runtime reload leaves the chip and the
    // endpoint as they are. A reset counts on its own and selects boot.
    const bool reloaded = owner_.emulationReloaded_ && now.generation == owner_.emulationPortGeneration_ + 1u;
    const bool restoring = owner_.emulationPorts_ && (owner_.emulationPortUncertain_ ||
        (owner_.emulationLoaded_ && now.generation != owner_.emulationPortGeneration_ && !reloaded));
    if (restoring) {
        auto result = outcome(op, Code::Pending);
        owner_.busy_ = true;
        const auto switched = changePort(false, deadlineUs, result.detail);
        owner_.busy_ = false;
        owner_.state_ = AccessState::Closed;
        owner_.emulationGeneration_.reset();
        if (!switched) {
            owner_.revokedGeneration_ = now.generation;
            return result;
        }
        now = owner_.last_;
    }
    if (owner_.revokedGeneration_ || now.generation != owner_.last_.generation) {
        owner_.abortable_.reset();
        owner_.fifoOpen_ = {};
    }
    if (!ready || now.generation != owner_.last_.generation)
        owner_.state_ = AccessState::Closed;
    // Every new poll supersedes the last idle sample, even if it fails.
    owner_.emulationGeneration_.reset();
    owner_.revokedGeneration_.reset();
    owner_.last_ = now;
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(EepromEmulation));
    session_ = ::new (storage_) Session(owner_, deadlineUs);
    session_->beginGroup();
    result_ = outcome(op, Code::Pending);
    step_ = owner_.state_ == AccessState::Ready ? Step::Event : Step::Signature;
    polls_ = csrPolls;
    deadline_ = deadlineUs;
    mayHaveWritten_ = false;
    configuration_ = reloading_ = false;
    if (restoring) return result_; // Defer all bus traffic to a later call.
    return check();
}

EepromEmulationResult Controller::EepromEmulation::supply(const std::uint8_t* bytes, std::size_t count) noexcept {
    constexpr auto op = Operation::EmulationSupply;
    if (running_) return outcome(op, Code::Busy);
    if (!session_ || step_ != Step::AwaitAnswer || !bytes || !count ||
        count > 8u - result_.suppliedBytes || result_.request->command == Cmd::Write || configuration_)
        return outcome(op, Code::InvalidRequest);
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (session_->system_.parallelDirect() &&
        !session_->system_.supportsParallelCore(dataAddress + result_.suppliedBytes, count))
        return outcome(op, Code::InvalidRequest);
#endif
    return startSupply(bytes, count);
}

EepromEmulationResult Controller::EepromEmulation::supplyConfiguration(const ConfigImage& image) noexcept {
    constexpr auto op = Operation::EmulationSupply;
    if (running_) return outcome(op, Code::Busy);
    if (!session_ || step_ != Step::AwaitAnswer || !configuration_ || result_.suppliedBytes ||
        (result_.request->wordAddress != 0 && result_.request->wordAddress != 4))
        return outcome(op, Code::InvalidRequest);
    auto pdi = static_cast<std::uint8_t>(owner_.profile_.pdi);
    auto config = owner_.board_.spiConfiguration.value_or(0);
    std::uint8_t extendedMask{}, extended{};
    if (owner_.emulationPorts_) {
        if (const auto* spi = std::get_if<EmulationSpiPorts>(owner_.emulationPorts_))
            pdi = static_cast<std::uint8_t>(spi->loadedProfile.pdi);
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
        else {
            const auto& parallel = std::get<EmulationParallelPorts>(*owner_.emulationPorts_);
            const auto& loaded = parallel.loaded->profile_;
            const StartupRecipe recipe(loaded, parallel.designRevision, owner_.board_, 1);
            pdi = loaded.pdi;
            config = static_cast<std::uint8_t>(recipe.parallelCheck(EscRegister::PdiConfiguration)->expected);
            const auto ext = *recipe.parallelCheck(EscRegister::ExtendedPdiConfiguration);
            extended = static_cast<std::uint8_t>(ext.expected);
            extendedMask = static_cast<std::uint8_t>(ext.mask);
        }
#endif
    }
    ConfigArea decoded;
    if (!decodeConfigArea(owner_.profile_.device,pdi,image,decoded).ok() || image[2] != config ||
        (image[6] & extendedMask) != extended) return outcome(op, Code::ConfigurationMismatch);
    return startSupply(image.data() + result_.request->wordAddress * 2u, 8);
}

EepromEmulationResult Controller::EepromEmulation::startSupply(const std::uint8_t* bytes, std::size_t count) noexcept {
    data_ = bytes;
    remaining_ = static_cast<std::uint8_t>(count);
    step_ = Step::GuardSupply;
    result_.detail.operation = Operation::EmulationSupply;
    return check();
}

EepromEmulationResult Controller::EepromEmulation::finish(EepromEmulatedError error) noexcept {
    constexpr auto op = Operation::EmulationFinish;
    if (running_) return outcome(op, Code::Busy);
    const auto bits = static_cast<std::uint16_t>(error);
    if (!session_ || step_ != Step::AwaitAnswer || (bits & ~errors) ||
        (!bits && result_.request->command != Cmd::Write && result_.suppliedBytes != 8))
        return outcome(op, Code::InvalidRequest);
    error_ = bits;
    step_ = Step::GuardFinish;
    result_.detail.operation = op;
    return check();
}

EepromEmulationResult Controller::EepromEmulation::check() noexcept {
    const auto op = result_.detail.operation;
    if (running_) return outcome(op, Code::Busy);
    if (!session_) return outcome(op, Code::InvalidRequest);
    running_ = true;
    auto result = advance();
    running_ = false;
    // Publish the command, address and optional write word together.
    if (op == Operation::EmulationPoll && result.detail.code == Code::Pending)
        result.request.reset();
    if (!session_) result_ = {};
    else if (op == Operation::EmulationPoll && result.detail.code == Code::Success && result_.request)
        result_.request->writeWord.reset();
    return result;
}

bool Controller::EepromEmulation::hold(unsigned extraUs) noexcept {
    const auto& system = session_->system_;
    holdUs_ = dataHoldUs + extraUs;
    if (!system.canWait(holdUs_)) {
        result_.detail.code = Code::Deadline;
        release();
        return false;
    }
    result_.checkAfterUs = system.last().nowUs + holdUs_;
    holdChecks_ = polls_;
    return true;
}

EepromEmulationResult Controller::EepromEmulation::advance() noexcept {
    auto& system = session_->system_;
    auto& d = result_.detail;
    const auto op = d.operation;
    if (step_ == Step::AwaitAnswer) {
        d.code = Code::Pending;
        system.publish(d);
        if (d.code != Code::Pending) release();
        return result_;
    }
    if (result_.checkAfterUs) {
        system.publish(d);
        if (d.code != Code::Pending || (system.last().nowUs < *result_.checkAfterUs && !--holdChecks_)) {
            if (d.code == Code::Pending) d.code = Code::NotReady;
            release();
            return result_;
        }
        if (system.last().nowUs < *result_.checkAfterUs) return result_;
        result_.checkAfterUs.reset();
        system.finishHold(holdUs_);
        if (step_ == Step::SwitchGap) {
            if (!changePort(true, deadline_, d)) {
                release();
                return result_;
            }
            if (owner_.profile_.pdi != SpiPdi::Compatibility) session_->step_ = Session::Step::Idle;
            step_ = Step::SwitchSignature;
            return result_;
        }
        if (step_ == Step::DataGap) {
            step_ = remaining_ ? Step::GuardSupply : Step::AwaitAnswer;
            if (!remaining_) {
                data_ = nullptr;
                d.code = Code::Success;
            }
            return result_;
        }
    }

    if (step_ == Step::Signature || step_ == Step::SwitchSignature) {
        const bool switching = step_ == Step::SwitchSignature;
        const bool outstanding = d.open.eepromCommandOutstanding;
        const bool csr = d.open.csrCommandOutstanding;
        session_->reserveGroup(switching ? 1u : 2u, 0);
        const auto reply = system.read(Reg::ByteTest);
        d = reply.detail;
        d.operation = op;
        d.phase = OperationPhase::ByteTest;
        d.open.eepromCommandOutstanding = outstanding;
        d.open.csrCommandOutstanding = csr;
        if (d.code == Code::Success) {
            system.publish(d);
            if (d.code == Code::Success) {
                d.code = detail::checkHostSample(owner_.profile_, Reg::ByteTest, *reply.value);
                // The signature confirms the endpoint after a reload. Without
                // it the next poll selects boot for the new generation.
                const auto generation = system.last().generation;
                if (owner_.emulationReloaded_ && generation != owner_.emulationPortGeneration_) {
                    owner_.emulationReloaded_ = false;
                    if (d.code == Code::Success) owner_.emulationPortGeneration_ = generation;
                }
            }
        }
        if (d.code == Code::Success) {
            if (!switching) {
                step_ = Step::Event;
                d.code = Code::Pending;
            } else if (session_->step_ == Session::Step::Pending) {
                step_ = Step::SwitchCsr;
                d.code = Code::Pending;
            } else {
                // A new mapped signature confirms the reconfiguration. A
                // pending CSR tail cannot be polled on the previous map.
                d.open.csrCommandOutstanding = false;
                result_.suppliedBytes = 8;
                step_ = Step::AwaitAnswer;
                data_ = nullptr;
            }
        } else release();
        return result_;
    }

    detail::CoreRequest field{0x502, 2};
    unsigned laterReads{}, laterWrites{};
    if (step_ == Step::Event) { field = {0x220, 4}; laterReads = 1; }
    if (step_ == Step::Status) laterReads = 1;
    if (step_ == Step::Address) {
        field = {0x504, 4};
        laterReads = unsigned(result_.request->command == Cmd::Write);
    }
    if (step_ == Step::Word) field = {dataAddress, 2};
    if (step_ == Step::GuardFinish) laterWrites = 1;
    if (step_ == Step::Supply) {
        const auto offset = result_.suppliedBytes;
        const auto width = dataWidth(offset, remaining_);
        std::uint32_t value{};
        for (unsigned i = 0; i < width; ++i) value |= std::uint32_t{data_[i]} << (8 * i);
        field = {dataAddress + unsigned(offset), width, value};
    }
    if (step_ == Step::Finish)
        field.data = (static_cast<std::uint32_t>(result_.request->command) << 8) | error_;

    const bool outstanding = d.open.eepromCommandOutstanding;
    const bool csrPending = session_->step_ == Session::Step::Pending;
    const bool switchingFragment = (step_ == Step::Supply || step_ == Step::GuardSupply) &&
        configuration_ && !owner_.emulationLoaded_ && owner_.emulationPorts_ && result_.request->wordAddress == 4;
    const bool switchingTail = switchingFragment && step_ == Step::Supply && field.width == remaining_;
    unsigned tailUs{};
    if (switchingFragment && owner_.profile_.pdi == SpiPdi::Compatibility)
        tailUs = std::get<EmulationSpiPorts>(*owner_.emulationPorts_).csrTailUs;
    detail::CoreReply reply{};
    if (step_ == Step::SwitchCsr) {
        reply = session_->checkCore();
    } else if (step_ == Step::Supply || step_ == Step::GuardSupply) {
        const auto frames = dataFrames(result_.suppliedBytes, remaining_);
        const auto later = frames - 1;
        const auto writes = later + unsigned(step_ == Step::GuardSupply);
        const auto holds = frames * 2 - unsigned(step_ == Step::Supply && csrPending);
        // Reserve the subsequent busy guards, data writes and their gaps.
        system.reserve(static_cast<std::uint16_t>(later * 3 + writes * 2),
                       static_cast<std::uint16_t>(later + writes * 2), holds * dataHoldUs + tailUs);
        if (detail::directMapped(owner_.profile_.pdi)) {
            reply = session_->advanceGroup(field, polls_, later, writes, {}, 0, 0, frames * dataHoldUs);
        } else if (csrPending) reply = session_->checkCore();
        else {
            session_->field_ = field;
            session_->left_ = polls_;
            reply = session_->launchCore();
        }
    } else {
        reply = session_->advanceGroup(field, polls_, laterReads, laterWrites);
    }
    d = reply.detail;
    d.operation = op;
    d.open.eepromCommandOutstanding = outstanding;
    if (d.code == Code::Pending) {
        if (step_ == Step::Supply && d.phase == OperationPhase::CsrLaunch) {
            mayHaveWritten_ = true;
            if (switchingTail) step_ = Step::SwitchGap;
            (void)hold(switchingTail ? tailUs : 0);
        }
        return result_;
    }
    if (d.code != Code::Success) {
        release();
        return result_;
    }

    switch (step_) {
    case Step::Event:
        d.open.eepromCommandOutstanding = bool(*reply.value & event);
        step_ = d.open.eepromCommandOutstanding ? Step::Status : Step::IdleStatus;
        break;
    case Step::IdleStatus:
        d.open.eepromCommandOutstanding = bool(*reply.value & busy);
        if (!(*reply.value & emulation)) d.code = Code::ConfigurationMismatch;
        else if ((*reply.value & (busy | loading | errors)) || (owner_.emulationPorts_ && !owner_.emulationLoaded_))
            d.code = Code::NotReady;
        else owner_.emulationGeneration_ = system.last().generation;
        release();
        return result_;
    case Step::Status: {
        const auto status = *reply.value;
        const auto command = static_cast<Cmd>((status & commandMask) >> 8);
        if (!(status & emulation)) d.code = Code::ConfigurationMismatch;
        else if (!(status & busy)) d.code = Code::NotReady;
        else if (command != Cmd::Read && command != Cmd::Write && command != Cmd::Reload)
            d.code = Code::InvalidRequest;
        if (d.code != Code::Success) {
            d.open.eepromCommandOutstanding = bool(status & busy);
            release();
            return result_;
        }
        result_.request = EepromEmulatedRequest{command};
        configuration_ = command == Cmd::Reload || (command == Cmd::Read && bool(status & loading));
        reloading_ = configuration_ && owner_.emulationLoaded_;
        if (configuration_) {
            owner_.state_ = AccessState::Closed;
            owner_.emulationReloaded_ = false;
        }
        step_ = Step::Address;
        break;
    }
    case Step::Address:
        result_.request->wordAddress = *reply.value;
        step_ = result_.request->command == Cmd::Write ? Step::Word : Step::AwaitAnswer;
        break;
    case Step::Word:
        result_.request->writeWord = static_cast<std::uint16_t>(*reply.value);
        step_ = Step::AwaitAnswer;
        break;
    case Step::GuardSupply: case Step::GuardFinish:
        if ((*reply.value & (busy | emulation | commandMask)) !=
            (busy | emulation | (static_cast<unsigned>(result_.request->command) << 8))) {
            d.code = Code::Invalidated;
            d.open.eepromCommandOutstanding = bool(*reply.value & busy);
            release();
            return result_;
        }
        step_ = step_ == Step::GuardSupply ? Step::Supply : Step::Finish;
        break;
    case Step::Supply:
        mayHaveWritten_ = true;
        data_ += field.width;
        remaining_ = static_cast<std::uint8_t>(remaining_ - field.width);
        result_.suppliedBytes = static_cast<std::uint8_t>(result_.suppliedBytes + field.width);
        // The indirect write may complete after launch. Re-anchor the gap
        // at the confirmed completion before starting any following access.
        step_ = switchingTail ? Step::SwitchGap : Step::DataGap;
        d.code = Code::Pending;
        (void)hold();
        return result_;
    case Step::SwitchCsr:
        remaining_ = 0;
        result_.suppliedBytes = 8;
        step_ = Step::DataGap;
        d.code = Code::Pending;
        (void)hold();
        return result_;
    case Step::Finish:
        d.open.eepromCommandOutstanding = false;
        owner_.emulationReloaded_ |= reloading_ && !error_ && result_.request->wordAddress == 4;
        release();
        return result_;
    default: break;
    }
    if (step_ != Step::AwaitAnswer) d.code = Code::Pending;
    return result_;
}
} // namespace lan925x
#endif
