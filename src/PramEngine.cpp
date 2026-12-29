#include "PramEngine.h"
#include "FieldAccess.h"

#include <algorithm>
#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using Phase = OperationPhase;
using Reg = SystemRegister;
using detail::PramReply;

// DS00001909A pp. 219-222, DS00003421B pp. 289-292,
// DS00003422B pp. 310-313. Ignore reserved bits on read.
constexpr std::uint32_t busy = 0x80000000u;
constexpr std::uint32_t abortBit = 0x40000000u;

Reg command(bool write) noexcept {
    return write ? Reg::PramWriteCmd : Reg::PramReadCmd;
}

std::uint32_t credits(std::uint32_t sample) noexcept {
    return (sample >> 8) & 31u;
}

bool consistent(std::uint32_t sample) noexcept {
    return credits(sample) <= 16 && bool(sample & 1) == bool(credits(sample));
}

} // namespace

bool detail::fifoIdle(std::uint32_t sample, bool write) noexcept {
    return !(sample & (busy | abortBit)) && consistent(sample) &&
           credits(sample) == (write ? 16u : 0u);
}

namespace {
bool allowed(const SpiProfile& p, bool write) noexcept {
    using Owner = detail::FieldOwner;
    const auto rule = [&](Reg reg) { return detail::fieldRule(p.device, p.pdi, reg, 0); };
    const auto cmd = rule(command(write));
    const auto stage = rule(write ? Reg::PramWriteAddrLen : Reg::PramReadAddrLen);
    const auto fifo = rule(write ? Reg::PramWriteData : Reg::PramReadData);
    return p.pdi == SpiPdi::Compatibility && cmd.reader == Owner::PramEngine &&
           cmd.writer == Owner::PramEngine && stage.writer == Owner::PramEngine &&
           (write ? fifo.writer == Owner::FifoWrite : fifo.reader == Owner::FifoRead);
}

PramReply refused(Code code) noexcept {
    PramReply r{};
    r.detail.code = code;
    return r;
}

std::size_t validBytes(const PramReply& r, std::size_t words) noexcept {
    return words ? (std::min)(r.length, words * 4 - (r.address & 3)) : 0;
}
} // namespace

// Minimum remaining clocks. Each burst needs a grant and a header.
// At most 2048 words fit even the extended window. At one word per
// command that is at most 24576 FIFO bytes, plus the separate polls.
void Controller::PramEngine::reserve(std::size_t remaining, bool includePoll) noexcept {
    const auto bursts = (remaining + burstLimit_ - 1) / burstLimit_;
    const auto reads = bursts + (includePoll ? 1u : 0u);
    const auto header = write_ ? 3 : hostReadBytes(session_.owner_.profile_) - 4;
    const auto dataBytes = 4 * remaining + bursts * header;
    session_.system_.reserve(static_cast<std::uint16_t>(reads), 0, 0,
                             static_cast<std::uint16_t>(dataBytes));
}

PramReply Controller::PramEngine::start(std::variant<ScratchWindow, ImageWindow> window,
                                        RamSpan span, std::uint16_t polls, WireBudget* budget) noexcept {
    auto& owner = session_.owner_;
    if (owner.busy_ || running_ || session_.step_ != Session::Step::Idle) return refused(Code::Busy);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    const bool direct = detail::directMapped(owner.profile_.pdi);
#elif defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    const bool direct = session_.system_.parallelDirect() || detail::beckhoff(owner.profile_.pdi);
#else
    const bool direct = detail::beckhoff(owner.profile_.pdi);
#endif
    if (!polls || (!direct && !allowed(owner.profile_, span.storage.source != nullptr)))
        return refused(Code::InvalidRequest);
    if (owner.state_ != AccessState::Ready) return refused(Code::NotReady);
    if (const auto* image = std::get_if<ImageWindow>(&window)) {
        successor_ = owner.planSpan(*image, span);
        if (!successor_) return refused(Code::InvalidRequest);
        range_ = image->range_;
        // A restart from the first byte can follow an open mailbox span.
        alreadyOpen_ = image->opened() != CoreEffect::None && image->closed() == CoreEffect::None;
        first_ = span.address == image->image_.start;
        last_ = span.address + span.length == image->image_.start + image->image_.length;
    } else {
        const auto scratch = std::get<ScratchWindow>(window);
        if (!owner.planScratch(scratch, span)) return refused(Code::InvalidRequest);
        range_ = scratch.range;
    }

    storage_ = span.storage;
    write_ = storage_.source != nullptr;
    result_.address = span.address;
    result_.length = span.length;
    running_ = true;
    session_.beginGroup(budget);
    auto& system = session_.system_;
    system.watchMapping(owner.mappingEpoch_);
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (system.parallelDirect()) return moveParallel();
#endif
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    if (detail::beckhoff(owner.profile_.pdi)) {
        beckhoffReserved_ = detail::planBeckhoffSpan(owner.port_.maxBytes, span.address, span.length, write_);
        return moveBeckhoff();
    }
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (direct) {
        direct_ = detail::planDirectSpan(owner.profile_, owner.port_.maxBytes, span);
        return moveDirect();
    }
#endif
    // Planning above already proved space for at least one FIFO DWORD.
    const auto header = write_ ? 3 : hostReadBytes(owner.profile_) - 4;
    burstLimit_ = (std::min<std::size_t>)(16, (owner.port_.maxBytes - header) / 4);
    words_ = static_cast<std::uint16_t>(((span.address & 3) + span.length + 3) / 4);
    polls_ = left_ = polls;
    reserve(words_, true);
    auto& d = result_.detail;
    const auto initial = system.read(command(write_), 0, 0, 2);
    d = initial.detail;
    if (!initial.value) return publish(Phase::FifoIdle, false);
    result_.lastCommand = initial.value;
    if (!detail::fifoIdle(*initial.value, write_)) {
        d.code = (*initial.value & (busy | abortBit)) ? Code::Busy : Code::Invalidated;
        return publish(Phase::FifoIdle, true);
    }
    const auto request = (static_cast<std::uint32_t>(span.length) << 16) |
                         static_cast<std::uint32_t>(span.address);
    d = system.write(write_ ? Reg::PramWriteAddrLen : Reg::PramReadAddrLen, request, 0, 0, 1).detail;
    if (d.code != Code::Success) return publish(Phase::FifoStage, false);
    d = system.write(command(write_), busy).detail;
    launched_ = d.attempt.deviceEffectPossible;
    if (d.code == Code::Success) d.code = Code::Pending;
    return publish(Phase::FifoLaunch, launched_);
}

PramReply Controller::PramEngine::check() noexcept {
    if (running_) return refused(Code::Busy);
    if (!session_.active_) return refused(Code::InvalidRequest);
    running_ = true;
    auto& r = result_;
    auto& d = r.detail;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (session_.system_.parallelDirect()) return moveParallel();
#endif
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    if (detail::beckhoff(session_.owner_.profile_.pdi)) return moveBeckhoff();
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (session_.owner_.profile_.pdi == SpiPdi::Direct) return moveDirect();
#endif
    const auto remaining = words_ - r.hostWords;
    reserve(remaining, false);
    const auto poll = session_.system_.read(command(write_));
    d = poll.detail;
    const auto phase = remaining ? Phase::FifoCredits : Phase::FifoComplete;
    if (!poll.value) return publish(phase, true);
    const auto sample = *poll.value;
    r.lastCommand = sample;
    const auto count = credits(sample);
    if (!consistent(sample) || (sample & abortBit) || (remaining && !(sample & busy))) {
        d.code = Code::Invalidated;
        return publish(phase, true);
    }
    const auto queued = static_cast<std::size_t>(write_ ? 16u - count : count);
    if (queued > (write_ ? r.hostWords : remaining)) {
        d.code = Code::Invalidated;
        return publish(phase, true);
    }
    // Reads ahead of the MCU count toward core progress. In the other
    // direction, subtract words still queued for delivery to the core.
    const auto moved = write_ ? r.hostWords - queued : r.hostWords + queued;
    const auto bytes = validBytes(r, moved);
    if (bytes < r.coreBytes || (!(sample & busy) && !detail::fifoIdle(sample, write_))) {
        d.code = Code::Invalidated;
        return publish(phase, true);
    }
    r.coreBytes = bytes;
    if (!(sample & busy)) return publish(phase, false);
    if (!remaining || !count) {
        d.code = --left_ ? Code::Pending : Code::NotReady;
        return publish(phase, true);
    }
    left_ = polls_;
    moveData(remaining, count);
    return publish(Phase::FifoData, true);
}

void Controller::PramEngine::moveData(std::size_t remaining, std::size_t count) noexcept {
    auto& r = result_;
    auto& system = session_.system_;
    const auto& owner = session_.owner_;
    const auto cap = owner.port_.maxBytes;
    const auto direction = write_ ? FifoDirection::Write : FifoDirection::Read;
    const auto burst = range_ == FifoWindow::Lower
        ? planFifoBurst(owner.profile_, direction, r.address, r.length, r.hostWords, count, cap)
        : planWindowBurst(owner.profile_, range_, direction, r.address, r.length, r.hostWords, count, cap);
    if (!burst) {
        r.detail.code = Code::Invalidated;
        return;
    }
    const auto words = burst->words;
    reserve(remaining - words, true);
    r.detail = write_ ? system.writeFifo(*burst, storage_.source)
                      : system.readFifo(*burst, storage_.destination);
    if (r.detail.code == Code::Success) {
        r.hostWords += words;
        r.hostBytes = validBytes(r, r.hostWords);
        r.detail.code = Code::Pending;
    }
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    else if (owner.parallelBinding()) {
        // A separate strobe retires each word. After an error no later
        // word can reach the chip. Read data stays private for the burst.
        const auto known = system.parallelFifoWords();
        r.hostWords += known;
        if (write_ && known) r.hostBytes = validBytes(r, r.hostWords);
        uncertainWords_ = system.parallelLastWordPossible() ? 1u : 0u;
    }
#endif
    else if (r.detail.attempt.deviceEffectPossible) uncertainWords_ = words;
}

#if (defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI) || \
    (defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS) || \
    (defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI)
PramReply Controller::PramEngine::publishDirectUnit(std::size_t bytes) noexcept {
    auto& r = result_;
    if (r.detail.code == Code::Success) {
        r.hostBytes += bytes;
        r.coreBytes = r.possibleBytes = r.hostBytes;
        if (r.hostBytes < r.length) r.detail.code = Code::Pending;
    } else if (r.detail.attempt.deviceEffectPossible) {
        r.possibleBytes += bytes;
    }
    return publish(write_ ? Phase::DirectWrite : Phase::DirectRead, false);
}
#endif

PramReply Controller::PramEngine::publish(Phase phase, bool active) noexcept {
    auto& owner = session_.owner_;
    auto& r = result_;
    auto& d = r.detail;
    d.operation = write_ ? Operation::PramWrite : Operation::PramRead;
    d.phase = phase;
    session_.system_.publish(d);
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    if (d.code != Code::Success && d.code != Code::Pending) r.beckhoffEvents.reset();
#endif
    const bool success = d.code == Code::Success;
    // Even an unreported launch can fill all 16 words. A lost burst
    // can free every requested slot, independent of reported RX.
    if (launched_) {
        r.possibleBytes = validBytes(r, r.hostWords + uncertainWords_ +
                                         (write_ ? 0u : 16u));
    }
    if (r.possibleBytes) {
        const auto effect = [&](std::size_t n) {
            return r.coreBytes >= n ? CoreEffect::Completed :
                   r.possibleBytes >= n ? CoreEffect::Possible : CoreEffect::None;
        };
        if (first_) r.opened = effect(1);
        if (last_) r.closed = effect(r.length);
    }
    if (success) r.next = successor_;
    r.handshakePossiblyConsumed = alreadyOpen_ || r.opened != CoreEffect::None;
    d.open.bufferPossiblyOpened = successor_ && (alreadyOpen_ || r.possibleBytes) && !(success && last_);
    d.open.writePossiblyCommitted |= write_ && r.possibleBytes && !success;
    d.open.fifoEngineActive = active || (launched_ && !success);
    if (d.open.fifoEngineActive) {
        // Also covers abandonment between checks. Require either verified
        // abort or a new reset generation before letting startup run.
        owner.revokedGeneration_ = owner.last_.generation;
        owner.fifoOpen_ = d.open;
        // A non-idle engine at entry is not ours. An unexpected ABORT
        // during our transfer also rules out issuing another abort.
        if (launched_ && !(r.lastCommand.value_or(0) & abortBit))
            owner.abortable_ = write_ ? FifoDirection::Write : FifoDirection::Read;
        else owner.abortable_.reset();
    } else if (success) {
        owner.revokedGeneration_.reset();
        owner.abortable_.reset();
    }
    running_ = false;
    if (d.code == Code::Pending) owner.last_ = session_.system_.last();
    else session_.releaseField(d);
    return r;
}

Controller::FifoTransfer::~FifoTransfer() {
    if (engine_) engine_->~PramEngine();
}

FifoResult Controller::FifoTransfer::startScratch(ScratchWindow window, RamSpan span,
                                              std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    return start(window, span, deadlineUs, polls);
}

FifoResult Controller::FifoTransfer::startSpan(ImageWindow window, RamSpan span,
                                           std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    return start(window, span, deadlineUs, polls);
}

FifoResult Controller::FifoTransfer::startImage(ImageWindow window, RamBuffer storage,
                                            std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    return start(window, {window.image_.start, window.image_.length, storage}, deadlineUs, polls);
}

FifoResult Controller::FifoTransfer::start(std::variant<ScratchWindow, ImageWindow> window, RamSpan span,
                                       std::int64_t deadlineUs, std::uint16_t polls,
                                       WireBudget* budget) noexcept {
    const auto& buffer = span.storage;
    const bool valid = operation_ == Operation::PramWrite ? buffer.source && !buffer.destination
                                                          : buffer.destination && !buffer.source;
    if (engine_ || owner_.busy_ || !valid) {
        auto r = refused(engine_ || owner_.busy_ ? Code::Busy : Code::InvalidRequest);
        r.detail.operation = operation_;
        return r;
    }
    static_assert(sizeof(PramEngine) <= sizeof(storage_) && alignof(PramEngine) <= alignof(FifoTransfer));
    running_ = true;
    engine_ = ::new (storage_) PramEngine(owner_, deadlineUs);
    return publish(engine_->start(window, span, polls, budget));
}

FifoResult Controller::FifoTransfer::check() noexcept {
    if (!engine_ || running_) {
        auto r = refused(running_ ? Code::Busy : Code::InvalidRequest);
        r.detail.operation = operation_;
        return r;
    }
    running_ = true;
    return publish(engine_->check());
}

FifoResult Controller::FifoTransfer::publish(FifoResult r) noexcept {
    r.detail.operation = operation_;
    running_ = false;
    if (r.detail.code != Code::Pending) {
        engine_->~PramEngine();
        engine_ = nullptr;
    }
    return r;
}

FifoResult Controller::BufferTransfer::startMailbox(RamSpan span, bool permitted,
                                                    std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    return start(SmMode::Mailbox, span, permitted, deadlineUs, polls);
}

FifoResult Controller::BufferTransfer::startProcessImage(RamBuffer storage, bool permitted,
                                                         std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    const auto& image = window_.image_;
    return start(SmMode::Buffered, {image.start, image.length, storage}, permitted, deadlineUs, polls);
}

FifoResult Controller::BufferTransfer::start(SmMode mode, RamSpan span, bool permitted,
                                             std::int64_t deadlineUs, std::uint16_t polls,
                                             WireBudget* budget) noexcept {
    if (stopped_) return publish(refused(Code::Invalidated));
    if (!permitted || window_.image_.mode != mode) return publish(refused(Code::InvalidRequest));
    return publish(fifo_.start(window_, span, deadlineUs, polls, budget));
}

FifoResult Controller::BufferTransfer::check() noexcept {
    return publish(fifo_.check());
}

FifoResult Controller::BufferTransfer::publish(FifoResult r) noexcept {
    r.detail.operation = fifo_.operation_;
    if (r.next) {
        window_ = *r.next;
    } else {
        // Even a silent refusal between spans leaves the earlier opening
        // unresolved. Only the original result describes an interrupted FIFO.
        if (window_.opened() != CoreEffect::None && window_.closed() == CoreEffect::None) {
            r.handshakePossiblyConsumed = true;
            r.detail.open.bufferPossiblyOpened = true;
        }
        if (r.detail.attempts && r.detail.code != Code::Pending) stopped_ = true;
    }
    return r;
}

Controller::FifoAbort::~FifoAbort() {
    if (session_) session_->~Session();
}

FifoAbortResult Controller::FifoAbort::start(std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    FifoAbortResult blocked{};
    blocked.detail.operation = Operation::FifoAbort;
    if (owner_.busy_ || session_) {
        blocked.detail.code = Code::Busy;
        return blocked;
    }
    if (!polls || !owner_.abortable_) return blocked;
    const bool write = *owner_.abortable_ == FifoDirection::Write;
    if (!allowed(owner_.profile_, write)) return blocked;
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(FifoAbort));
    session_ = ::new (storage_) Session(owner_, deadlineUs);
    session_->beginGroup();
    running_ = true;
    result_ = {};
    result_.direction = owner_.abortable_;
    owner_.abortable_.reset(); // No second attempt after a failed or abandoned recovery.
    left_ = polls;
    auto& d = result_.detail;
    d = session_->system_.write(command(write), abortBit, 0, 1).detail;
    if (d.code == Code::Success) d.code = Code::Pending;
    return publish();
}

FifoAbortResult Controller::FifoAbort::check() noexcept {
    if (!session_ || running_) {
        FifoAbortResult blocked{};
        blocked.detail.operation = Operation::FifoAbort;
        if (running_) blocked.detail.code = Code::Busy;
        return blocked;
    }
    running_ = true;
    const bool write = *result_.direction == FifoDirection::Write;
    const auto poll = session_->system_.read(command(write));
    auto& d = result_.detail;
    d = poll.detail;
    if (poll.value) {
        result_.lastCommand = poll.value;
        if (!consistent(*poll.value)) d.code = Code::Invalidated;
        else if (!detail::fifoIdle(*poll.value, write)) d.code = --left_ ? Code::Pending : Code::NotReady;
    }
    return publish();
}

FifoAbortResult Controller::FifoAbort::publish() noexcept {
    auto& d = result_.detail;
    d.operation = Operation::FifoAbort;
    d.phase = Phase::FifoAbort;
    session_->system_.publish(d);
    d.open.bufferPossiblyOpened = owner_.fifoOpen_.bufferPossiblyOpened;
    d.open.writePossiblyCommitted |= owner_.fifoOpen_.writePossiblyCommitted;
    d.open.fifoEngineActive = d.code != Code::Success;
    if (d.code == Code::Success) owner_.revokedGeneration_.reset();
    running_ = false;
    if (d.code != Code::Pending) {
        session_->releaseField(d);
        session_->~Session();
        session_ = nullptr;
    }
    return result_;
}

} // namespace lan925x
