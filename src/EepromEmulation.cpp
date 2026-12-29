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
} // namespace

void Controller::bindEmulation() noexcept {
    emulationBound_ = StartupRecipe(profile_, board_, 1).next().has_value();
    // The verified declaration authorizes the same static serial framing.
    // Public discovery and external EEPROM commands still check the binding.
    if (emulationBound_) profile_.externalEepromDefaults = true;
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

EepromEmulationResult Controller::EepromEmulation::poll(std::int64_t deadlineUs, std::uint16_t csrPolls) noexcept {
    constexpr auto op = Operation::EmulationPoll;
    if (session_ || owner_.busy_) return outcome(op, Code::Busy);
    if (!owner_.emulationBound_ || !csrPolls || deadlineUs < 0) return outcome(op, Code::InvalidRequest);
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    if (owner_.powerHold_ != PowerHold::None) return outcome(op, Code::NotReady);
#endif
    if (!owner_.port_.observe || !owner_.port_.exchange) return outcome(op, Code::InvalidPort);
    if (owner_.port_.maxBytes < hostReadBytes(owner_.profile_)) return outcome(op, Code::FrameTooLarge);
    const bool ready = owner_.state_ == AccessState::Ready;
    owner_.busy_ = true;
    const auto now = owner_.port_.observe(owner_.port_.context);
    owner_.busy_ = false;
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
    mayHaveWritten_ = false;
    return check();
}

EepromEmulationResult Controller::EepromEmulation::supply(const std::uint8_t* bytes, std::size_t count) noexcept {
    constexpr auto op = Operation::EmulationSupply;
    if (running_) return outcome(op, Code::Busy);
    if (!session_ || step_ != Step::AwaitAnswer || !bytes || !count ||
        count > 8u - result_.suppliedBytes || result_.request->command == Cmd::Write)
        return outcome(op, Code::InvalidRequest);
    // Selector 000 keeps compatible SPI during configuration. Other
    // configuration-area validation belongs to the caller's image policy.
    if (!result_.suppliedBytes && result_.request->wordAddress == 0 &&
        (result_.request->command == Cmd::Reload || owner_.state_ != AccessState::Ready) && bytes[0] != 0x80)
        return outcome(op, Code::ConfigurationMismatch);
    data_ = bytes;
    remaining_ = static_cast<std::uint8_t>(count);
    step_ = Step::GuardSupply;
    result_.detail.operation = op;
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

bool Controller::EepromEmulation::hold() noexcept {
    const auto& system = session_->system_;
    if (!system.canWait(dataHoldUs)) {
        result_.detail.code = Code::Deadline;
        release();
        return false;
    }
    result_.checkAfterUs = system.last().nowUs + dataHoldUs;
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
        system.finishHold(dataHoldUs);
        if (step_ == Step::DataGap) {
            step_ = remaining_ ? Step::GuardSupply : Step::AwaitAnswer;
            if (!remaining_) {
                data_ = nullptr;
                d.code = Code::Success;
            }
            return result_;
        }
    }

    if (step_ == Step::Signature) {
        system.reserve(6, 2); // At least the event and status CSR reads follow.
        const auto reply = system.read(Reg::ByteTest);
        d = reply.detail;
        d.operation = op;
        d.phase = OperationPhase::ByteTest;
        if (d.code == Code::Success) {
            system.publish(d);
            if (d.code == Code::Success) d.code = detail::checkHostSample(owner_.profile_, Reg::ByteTest, *reply.value);
        }
        if (d.code == Code::Success) {
            step_ = Step::Event;
            d.code = Code::Pending;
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
    detail::CoreReply reply{};
    if (step_ == Step::Supply || step_ == Step::GuardSupply) {
        const auto frames = dataFrames(result_.suppliedBytes, remaining_);
        const auto later = frames - 1;
        const auto writes = later + unsigned(step_ == Step::GuardSupply);
        const auto holds = frames * 2 - unsigned(step_ == Step::Supply && csrPending);
        // Reserve the subsequent busy guards, data writes and their gaps.
        system.reserve(static_cast<std::uint16_t>(later * 3 + writes * 2),
                       static_cast<std::uint16_t>(later + writes * 2), holds * dataHoldUs);
        if (csrPending) reply = session_->checkCore();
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
            (void)hold();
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
        else if (*reply.value & (busy | loading | errors)) d.code = Code::NotReady;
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
        if (command == Cmd::Reload) owner_.state_ = AccessState::Closed;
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
        data_ += field.width;
        remaining_ = static_cast<std::uint8_t>(remaining_ - field.width);
        result_.suppliedBytes = static_cast<std::uint8_t>(result_.suppliedBytes + field.width);
        // The indirect write may complete after launch. Re-anchor the gap
        // at the confirmed completion before starting any following access.
        step_ = Step::DataGap;
        d.code = Code::Pending;
        (void)hold();
        return result_;
    case Step::Finish:
        d.open.eepromCommandOutstanding = false;
        release();
        return result_;
    default: break;
    }
    if (step_ != Step::AwaitAnswer) d.code = Code::Pending;
    return result_;
}
} // namespace lan925x
#endif
