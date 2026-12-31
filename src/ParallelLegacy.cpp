#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS

#include "LAN925x/Controller.h"
#include "FieldAccess.h"
#include "SystemAccess.h"
#include "SystemTiming.h"

namespace lan925x {
namespace {
using Code = OperationCode;
using Target = ParallelTarget;

SpiPdi parallelMap(const ParallelProfile& profile) noexcept {
    return profile.pdi >= 0x90 ? SpiPdi::Direct : SpiPdi::Compatibility;
}

std::uint8_t config(const ParallelProfile& p) noexcept {
    const bool enb = p.strobes == ParallelStrobes::DirectionEnable;
    const bool rd = enb ? !p.readHigh : p.readHigh;
    return static_cast<std::uint8_t>((p.qualifyAle << 7) | (enb << 6) | (p.selectHigh << 5) |
        (rd << 4) | (p.writeHigh << 3) | (p.aleHigh << 2) |
        (p.waitHigh << 1) | (p.wait == ParallelWait::OpenDrain));
}

std::uint16_t swapWord(std::uint16_t value) noexcept {
    return static_cast<std::uint16_t>((unsigned(value) >> 8) | (unsigned(value) << 8));
}
} // namespace

SpiObservation Controller::observeParallel(void* context) noexcept {
    const auto& port = static_cast<ParallelBinding*>(context)->port_;
    return port.observe(port.context);
}

ParallelBinding* Controller::parallelBinding() const noexcept {
    return port_.observe == observeParallel ? static_cast<ParallelBinding*>(port_.context) : nullptr;
}

Controller::Controller(ParallelBinding& bus, std::uint16_t designRevision, StartupBoard board) noexcept
    : port_{&bus, 3 + 16 * 4, observeParallel, nullptr},
      // The private profile selects the register map and existing host
      // sizing rules. The HBI port owns the electrical timing.
      profile_{bus.profile_.device, parallelMap(bus.profile_), designRevision, 0, 1, 1, true},
      board_(board) {}

StartupRecipe::StartupRecipe(const ParallelProfile& profile, std::uint16_t designRevision,
                             StartupBoard board, std::uint16_t pollLimit) noexcept
    : device_(profile.device), pdi_(parallelMap(profile)), board_(board), limit_(pollLimit),
      parallelPdi_(profile.pdi), parallelConfig_(config(profile)), parallelExtended_(
          static_cast<std::uint8_t>((profile.byteEnableHigh << 2) |
                                   (profile.nonPostedWrite << 1) | profile.delayReadAck)) {
    const auto test = registerInfo(device_, pdi_, SystemRegister::ByteTest);
    bool memory = board.addressBytes == 1 || board.addressBytes == 2;
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
    if (board.emulationSelector)
        memory = !board.addressBytes && detail::emulationPdiMatches(
            emulationBootPdi(device_, *board.emulationSelector), profile.pdi);
#endif
    if (test && planParallel(profile, {Target::SystemPoll, ParallelDirection::Read, test->address},
                             {true}).status == ParallelStatus::Ready &&
        designRevision != 0xFFFF && limit_ && board.siliconRevision &&
        board.chipMode == profile.chipMode && memory &&
        !board.spiConfiguration) result_.status = StartupStatus::Pending;
}

std::optional<StartupRead> StartupRecipe::parallelCheck(EscRegister field) const noexcept {
    using E = EscRegister;
    if (!parallelPdi_) return {};
    const auto path = pdi_ == SpiPdi::Direct ? RegisterPath::EscDirect : RegisterPath::EscCsr;
    switch (field) {
    case E::PdiControl: return StartupRead{path, 0x140, 1, 0xFF, parallelPdi_};
    case E::PdiConfiguration: return StartupRead{path, detail::hbiConfiguration.address,
        detail::hbiConfiguration.widthBytes,
        static_cast<std::uint16_t>(device_ == Device::Lan9252 ? 0xFC : 0xFF), parallelConfig_};
    case E::ExtendedPdiConfiguration:
        // 52 pp.248–250 specify no extended HBI field. Read the word,
        // but compare only the fields documented on 53 p.320 and 54 p.342.
        return StartupRead{path, 0x152, 2, static_cast<std::uint16_t>(
            device_ == Device::Lan9252 ? 0 : (parallelPdi_ & 6) == 4 ? 3 : 7), parallelExtended_};
    default: return {};
    }
}

namespace detail {

OperationCode SpiSystem::admitParallel(std::size_t cycles, unsigned followingSystem) noexcept {
    auto& d = progress_;
    const auto& bus = *static_cast<ParallelBinding*>(port_.context);
    const auto& port = bus.port_;
    if (bus.faultGeneration_) {
        d.open.parallelResetRequired = true;
        return Code::Invalidated;
    }
    if (!port.observe || !port.latchAddress || !port.readUnit || !port.writeUnit ||
        !port.releaseBus || !port.cycleUs) return Code::InvalidPort;
    if (!anchored_ && !d.attempts) previous_ = port.observe(port.context);
    const auto admission = checkpoint(d.attempt);
    if (admission != Code::Success) return admission;

    const bool indexed = bus.profile_.addressing == ParallelAddressing::Indexed;
    const unsigned units = bus.profile_.dataBits == 16 ? 2 : 4;
    const auto normal = units * (indexed ? 2u : 1u);
    const auto probe = indexed ? units / 2 + 1 : 0;
    const auto later = std::int64_t{followingSystem} + reservedReads_ + reservedWrites_;
    const auto pending = static_cast<std::int64_t>(cycles) + later * (normal + probe) +
                         std::int64_t{reservedWireBytes_} * (!bus.direct() && indexed ? 2 : 1);
    if (!wireBytes_ || (!reservedHoldUs_ && !elapsedHoldUs_ &&
                         previous_.nowUs - start_ >= std::int64_t{wireBytes_} * port.cycleUs)) {
        start_ = previous_.nowUs;
        wireBytes_ = 0;
    }
    const auto time = pending * port.cycleUs + reservedHoldUs_;
    if (deadline_ - previous_.nowUs <= time ||
        deadline_ - start_ <= time + std::int64_t{wireBytes_} * port.cycleUs + elapsedHoldUs_ ||
        static_cast<std::uint64_t>(pending) * 3 > UINT32_MAX - d.attempts) {
        shortOfTime_ = true;
        return Code::Deadline;
    }
    return Code::Success;
}

ParallelPlan SpiSystem::parallelPlan(const ParallelAccess& access, const ParallelProfile* declared) const noexcept {
    const auto& bus = *static_cast<const ParallelBinding*>(port_.context);
    auto profile = declared ? *declared : bus.profile_;
    const bool bootstrap = bus.direct() && (parallelBootstrap_ || bus.timingGeneration_ != previous_.generation);
    if (bootstrap) {
        profile.wait = ParallelWait::Fixed;
        profile.waitHigh = false;
        profile.delayReadAck = true;
        profile.nonPostedWrite = false;
    }
    auto plan = planParallel(profile, access, {true, {}, bus.postedGeneration_ == previous_.generation});
    if (bootstrap) {
        // Index writes precede the EEPROM timing check. Meet both leading
        // and trailing data requirements and allow the previous and current
        // internal write bounds before ending the strobe.
        for (unsigned i = 0; i < plan.count; ++i) {
            auto& cycle = plan.cycles[i];
            // Until 0150h has been checked the chip may drive WAIT_ACK
            // even though we are using fixed timing (53/54 Table 8-5).
            cycle.timing.waitReleaseNs = 9;
            if (cycle.direction == ParallelDirection::Write) {
                cycle.dataBeforeStrobe = true;
                cycle.timing.fixedActiveNs = profile.dataBits == 16 ? 560 : 400;
            }
        }
    }
    return plan;
}

bool SpiSystem::runParallel(const ParallelPlan& plan, std::uint32_t& word) noexcept {
    auto& d = progress_;
    if (plan.status != ParallelStatus::Ready || !plan.count) {
        d.code = Code::InvalidRequest;
        return false;
    }
    auto& bus = *static_cast<ParallelBinding*>(port_.context);
    const auto& p = bus.profile_;
    const auto& port = bus.port_;
    SpiObservation observed{};
    const auto observe = [&] {
        observed = port.observe(port.context);
        return checkpoint(d.attempt, observed);
    };
    bool partial = false;
    for (unsigned i = 0; i < plan.count; ++i) {
        const auto& cycle = plan.cycles[i];
        const bool read = cycle.direction == ParallelDirection::Read;
        const auto entry = observe();
        const auto start = previous_.nowUs;
        if (entry != Code::Success) {
            d.code = entry;
            if (!partial) return false;
            break;
        }
        ++wireBytes_; // This backend accounts cycles in the private time budget.
        const auto address = port.latchAddress(port.context, p, cycle, deadline_);
        ++d.attempts;
        enum class Stage { Address, Data, Release };
        const auto merge = [&](const OperationResult& r, Stage stage) {
            auto& a = d.attempt;
            const auto code = observe();
            const bool release = stage == Stage::Release;
            const bool badCount = r.attempt.lengthMismatch ||
                                  (stage != Stage::Data && (r.sent || r.received));
            const bool conflict = r.attempt.clockConflict ||
                (r.attempt.clocks == ClockActivity::NotStarted &&
                 (r.sent || r.received || r.deviceEffectPossible || r.attempt.deviceEffectPossible));
            a.generationChanged |= r.attempt.generationChanged;
            a.deadlineReached |= r.attempt.deadlineReached;
            a.invalidTime |= r.attempt.invalidTime;
            a.deadlineAfterReturn |= r.attempt.deadlineAfterReturn;
            a.lengthMismatch |= badCount;
            a.clockConflict |= conflict;
            d.open.transferNotRetired |= r.open.transferNotRetired;
            d.open.busNotReleased |= r.open.busNotReleased;
            d.open.parallelResetRequired |= r.open.parallelResetRequired;
            d.open.writePossiblyCommitted |= r.open.writePossiblyCommitted;
            if (release && (r.code != Code::Success || r.nativeError || r.cleanupError ||
                            badCount || conflict || r.open.transferNotRetired))
                d.open.busNotReleased = true;
            if (!release && !d.nativeError) d.nativeError = r.nativeError;
            if (!d.cleanupError) d.cleanupError = r.cleanupError ? r.cleanupError :
                                                  release ? r.nativeError : 0;
            if (r.code != Code::Success) return r.code == Code::Pending ? Code::TransferError : r.code;
            if (r.nativeError || conflict || r.open.transferNotRetired) return Code::TransferError;
            if (r.cleanupError || r.open.busNotReleased) return Code::CleanupError;
            if (badCount) return Code::LengthMismatch;
            if (r.open.parallelResetRequired) return Code::Invalidated;
            if (a.generationChanged) return Code::Invalidated;
            if (a.invalidTime) return Code::ClockError;
            if (a.deadlineReached || previous_.nowUs - start > port.cycleUs) return Code::Deadline;
            return code;
        };
        d.code = merge(address, Stage::Address);
        if (!d.attempt.requested && address.attempt.clocks == ClockActivity::NotStarted)
            d.attempt.clocks = ClockActivity::NotStarted;
        std::uint16_t sample{};
        bool strobePossible = false;
        if (d.code == Code::Success) {
            ++d.attempts;
            const auto unit = read ? port.readUnit(port.context, p, cycle, sample, deadline_)
                                   : port.writeUnit(port.context, p, cycle, deadline_);
            const unsigned sent = read ? 0u : cycle.dataBytes;
            const unsigned received = read ? cycle.dataBytes : 0u;
            auto& a = d.attempt;
            a.requested += cycle.dataBytes;
            a.sent += unit.sent;
            a.received += unit.received;
            d.code = merge(unit, Stage::Data);
            strobePossible = unit.attempt.clocks != ClockActivity::NotStarted || a.clockConflict ||
                             unit.open.transferNotRetired || unit.open.writePossiblyCommitted;
            if (strobePossible) a.clocks = ClockActivity::Possible;
            a.lengthMismatch |= unit.sent != sent || unit.received != received;
            d.deviceEffectPossible |= strobePossible && (!bus.direct() || !cycle.indexSetup);
            a.deviceEffectPossible |= strobePossible && !cycle.indexSetup;
            if (!a.clockConflict && unit.sent <= sent) d.sent += unit.sent;
            if (!a.clockConflict && unit.received <= received) d.received += unit.received;
            if (d.code == Code::Success && (a.lengthMismatch || !strobePossible))
                d.code = Code::LengthMismatch;
            if (bus.direct() && strobePossible) {
                if (!read && (!p.nonPostedWrite || parallelBootstrap_ ||
                              bus.timingGeneration_ != previous_.generation))
                    bus.postedGeneration_ = observed.generation;
                else if (d.code == Code::Success) bus.postedGeneration_.reset();
            }
        }
        if (address.attempt.clocks != ClockActivity::NotStarted || address.code == Code::Success ||
            address.open.busNotReleased || address.open.transferNotRetired || address.cleanupError ||
            d.attempt.clockConflict) {
            ++d.attempts;
            const auto release = port.releaseBus(port.context, p, cycle, deadline_);
            const auto cleaned = merge(release, Stage::Release);
            if (d.code == Code::Success) d.code = cleaned;
        }
        if (d.code != Code::Success) {
            partial |= strobePossible && !cycle.indexSetup;
            parallelLastWordPossible_ = strobePossible && cycle.completesDword;
            if (!read && strobePossible && (!bus.direct() || !cycle.indexSetup))
                d.open.writePossiblyCommitted = true;
            break;
        }
        if (!cycle.indexSetup && plan.count > 1) partial = !cycle.completesDword;
        if (read) {
            if (cycle.dataBytes == 1) sample &= 0xFF;
            auto unit = cycle.swapDataBytes ? swapWord(sample) : sample;
            if (cycle.payloadBytes == 1)
                unit = static_cast<std::uint16_t>((unsigned(unit) >> cycle.readShift) & 0xFFu);
            word |= std::uint32_t{unit} << (8 * cycle.valueByte);
        }
    }
    if (d.code == Code::Success) return true;
    if (partial || d.open.transferNotRetired || d.open.busNotReleased || d.open.parallelResetRequired) {
        d.open.parallelResetRequired = true;
        // previous_ retains the session's original generation. A change
        // during the failed cycle cannot clear the resulting quarantine.
        bus.faultGeneration_ = observed.generation;
        bus.externalReset_ = false;
    }
    return false;
}

#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
SystemReply SpiSystem::wakeParallel() noexcept {
    // Chapter 6, 52 p. 46 and 53/54 p. 55. Only this ignored wake
    // strobe is allowed to target the read-only BYTE_TEST register.
    const auto reg = SystemRegister::ByteTest;
    const auto info = registerInfo(profile_.device, profile_.pdi, reg);
    if (!parallel_ || !info || failed_) return fail(Code::InvalidRequest);
    return exchangeParallel(reg, *info, 0u, 2, 0, nullptr, nullptr, nullptr);
}
#endif

SystemReply SpiSystem::exchangeParallel(SystemRegister reg, const RegisterInfo& info,
                                        std::optional<std::uint32_t> data, std::uint16_t followingReads,
                                        std::uint16_t followingWrites, const FifoBurst* burst,
                                        std::uint8_t* destination, const std::uint8_t* source) noexcept {
    auto& d = progress_;
    parallelFifoWords_ = 0;
    parallelLastWordPossible_ = false;
    auto& bus = *static_cast<ParallelBinding*>(port_.context);
    const auto& p = bus.profile_;
    d.space = info.path;
    d.offset = info.address;

    const bool indexed = p.addressing == ParallelAddressing::Indexed;
    const bool writing = data || source;
    const bool signature = indexed && !writing && reg == SystemRegister::ByteTest;
    const unsigned units = p.dataBits == 16 ? 2 : 4;
    const auto normal = units * (indexed ? 2u : 1u);
    const auto probe = indexed ? units / 2 + 1 : 0;
    const auto words = burst ? burst->words : 1u;
    auto cycles = burst ? words * units : normal + (signature ? probe : 0u);
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    const bool wake = writing && reg == SystemRegister::ByteTest;
    const bool arm = indexed && reg == SystemRegister::PmtCtrl && (data.value_or(0) & 0x10000000u);
    if (arm) cycles += units;
    if (wake) cycles = 1;
#endif
    const auto admission = admitParallel(cycles, unsigned(followingReads) + followingWrites);
    if (admission != Code::Success) return fail(admission);

    const auto admittedUs = previous_.nowUs;
    if (signature) {
        // Index 0 is never written by this binding. Keep discovery repeatable.
        std::uint32_t index{};
        const unsigned bytes = 4 / units;
        for (unsigned offset = 0; offset < 2; offset += bytes) {
            const auto address = static_cast<std::uint16_t>(p.order == ParallelOrder::Big ?
                                 4 - bytes - offset : offset);
            if (!runParallel(parallelPlan({Target::IndexedLocal, ParallelDirection::Read, address}), index))
                return fail(d.code);
        }
        if (index != 0x1234) {
            d.code = Code::ByteOrder;
            SystemReply retry{d};
            retry.indexPoll = true;
            return retry; // No index write, and a later bounded poll is allowed.
        }
        std::uint32_t order{};
        if (!runParallel(parallelPlan({Target::IndexedLocal, ParallelDirection::Read, parallelByteOrder}),
                         order)) return fail(d.code);
        // HBI_CFG shadows each byte. Direct addressing has no FIFO.
        const auto mask = bus.direct() ? 3u : 0x0Bu;
        if ((order & mask) != (p.order == ParallelOrder::Big ? mask : 0u))
            return fail(Code::ByteOrder);
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
        bus.wakePointerOrder_ = (order & 4) ? ParallelOrder::Big : ParallelOrder::Little;
#endif
    }

#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    if (arm) {
        // A sleeping HBI ignores index writes. Preselect BYTE_TEST in
        // pair 2 before committing PM_SLEEP_EN through pair 1.
        auto pointer = p;
        pointer.order = bus.wakePointerOrder_;
        const auto test = registerInfo(p.device, profile_.pdi, SystemRegister::ByteTest);
        if (!test) return fail(Code::InvalidRequest);
        auto setup = parallelPlan({Target::SystemPoll, ParallelDirection::Read, test->address, 0, 2}, &pointer);
        if (setup.count != units + 1) return fail(Code::InvalidRequest);
        --setup.count; // Only the index writes.
        std::uint32_t ignored{};
        if (!runParallel(setup, ignored)) return fail(d.code);
    }
#endif

    ParallelAccess access{burst ? Target::FifoDword : Target::SystemDword,
                          writing ? ParallelDirection::Write : ParallelDirection::Read,
                          burst ? std::uint16_t{} : info.address};
    access.pair = indexed && !burst ? 1 : 0;
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    if (wake && indexed) access.pair = 2;
#endif
    access.unitCount = static_cast<std::uint8_t>(units);
    std::array<std::uint8_t, 64> image{};
    if (source)
        for (std::size_t i = 0; i < burst->imageBytes; ++i)
            image[burst->firstLane + i] = source[burst->imageOffset + i];
    std::uint32_t word{};
    bool highLatched = false;
    for (std::size_t i = 0; i < words; ++i) {
        word = 0;
        access.value = data.value_or(0);
        if (source)
            for (unsigned lane = 0; lane < 4; ++lane)
                access.value |= std::uint32_t{image[4 * i + lane]} << (8 * lane);
        auto plan = parallelPlan(access);
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
        if (wake) {
            // One ignored write, without any preceding index update.
            if (plan.count != normal) return fail(Code::InvalidRequest);
            if (indexed) plan.cycles[0] = plan.cycles[units];
            plan.count = 1;
        }
#endif
        // The next call can read any register. Finish the longest applicable
        // Tables 5-2/5-3 interval before handing the port back to the caller.
        if (plan.count) {
            auto& gap = plan.cycles[plan.count - 1].timing.recoveryNs;
            const auto kind = writing ? AccessKind::Write : AccessKind::Read;
            if (writing && gap < defaultWriteDelayNs) gap = defaultWriteDelayNs;
            for (const auto& rule : readDelays)
                if (rule.after == kind && rule.previous == reg && gap < rule.ns)
                    gap = static_cast<std::uint16_t>(rule.ns);
        }
        if (burst && p.addressing == ParallelAddressing::DualLatch) {
            // ALEHI stays latched across CS. Select the FIFO once, then
            // strobe ALELO for every native unit, including word boundaries.
            for (unsigned unit = 0; unit < plan.count; ++unit) {
                auto& cycle = plan.cycles[unit];
                if (highLatched) {
                    cycle.address[0] = cycle.address[1];
                    cycle.addressCount = 1;
                }
                highLatched = true;
            }
        }
        if (!runParallel(plan, word)) return fail(d.code);
        if (burst) ++parallelFifoWords_;
        if (destination)
            for (unsigned lane = 0; lane < 4; ++lane)
                image[4 * i + lane] = static_cast<std::uint8_t>(word >> (8 * lane));
    }
    if (destination)
        for (std::size_t i = 0; i < burst->imageBytes; ++i)
            destination[burst->imageOffset + i] = image[burst->firstLane + i];
    SystemReply reply{d};
    reply.admittedUs = admittedUs;
    if (!writing && !burst) reply.value = word;
    return reply;
}

} // namespace detail
} // namespace lan925x

#endif
