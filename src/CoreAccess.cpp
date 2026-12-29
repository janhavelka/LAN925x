#include "ControllerSession.h"
#include "FieldAccess.h"

namespace lan925x {
namespace {
using Code = OperationCode;
using Phase = OperationPhase;
using Reg = SystemRegister;
using detail::CoreReply;
using detail::CoreRequest;

constexpr std::uint32_t busy = 0x80000000u;
constexpr std::uint32_t commandFields = 0x4007FFFFu; // Direction, size and address.

CoreReply reject(CoreRequest field, Code code) noexcept {
    CoreReply reply{};
    reply.field = field;
    reply.detail.operation = field.data ? Operation::CoreWrite : Operation::CoreRead;
    reply.detail.code = code;
    return reply;
}

// DS00001909A table 12-14, DS00003421B and DS00003422B table 11-17.
// Only registers, never process RAM. The caller selects the field rights.
bool valid(CoreRequest field, const SpiProfile& profile, std::uint32_t writeMask) noexcept {
    const auto width = field.width;
    if (!detail::csrMask(width) || field.address > 0x1000u - width || field.address % width)
        return false;
    if (!field.data) return !writeMask;
    if (field.address < 0xF80u || (*field.data & ~writeMask)) return false;
    const auto rule = detail::fieldRule(profile.device, profile.pdi, EscRegister::UserRam,
                                        field.address - 0xF80u);
    return rule.permits(detail::FieldOwner::UserRam, detail::Direction::Write,
                        rule.field.path, width, writeMask);
}

std::uint32_t commandWord(CoreRequest field) noexcept {
    return (field.data ? 0x80000000u : 0xC0000000u) | (field.width << 16) | field.address;
}
} // namespace

Controller::Session::Session(Controller& owner, std::int64_t deadlineUs) noexcept
    : owner_(owner), prior_(owner.state_), system_(owner, deadlineUs),
      recipe_(makeRecipe(owner, 1)), standalone_(true) {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    system_.configured(owner.configConfirmed_);
    // Standalone operations also require a Ready binding before I/O.
    system_.pinVerified();
#endif
}

CoreReply Controller::Session::startCore(CoreRequest field, std::uint16_t polls,
                                          std::uint32_t writeMask) noexcept {
    if (step_ != Step::Idle || (standalone_ && owner_.busy_)) return reject(field, Code::Busy);
    const auto& profile = owner_.profile_;
    auto route = RegisterPath::Invalid;
    if (profile.pdi == SpiPdi::Compatibility) route = RegisterPath::EscCsr;
    if (detail::beckhoff(profile.pdi) && recipe_.result().status == StartupStatus::Pending)
        route = RegisterPath::EscDirect;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (system_.parallelDirect() && recipe_.result().status == StartupStatus::Pending) {
        if (standalone_ && !system_.supportsParallelCore(field.address, field.width))
            return reject(field, Code::InvalidRequest);
        route = RegisterPath::EscDirect;
    }
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (profile.pdi == SpiPdi::Direct &&
        recipe_.result().directStatus == DirectStatus::Ready) route = RegisterPath::EscDirect;
#endif
    if (!polls || route == RegisterPath::Invalid || (field.data && !standalone_) ||
        !valid(field, profile, writeMask))
        return reject(field, Code::InvalidRequest);
    if (standalone_) {
        if (owner_.state_ != AccessState::Ready) return reject(field, Code::NotReady);
        owner_.busy_ = active_ = true;
        system_.resume(owner_.last_);
    } else {
        const auto next = recipe_.next();
        if (!active_ || !validating_ || !next || next->path != route ||
            next->address != field.address || next->widthBytes != field.width)
            return reject(field, Code::InvalidRequest);
    }

    step_ = Step::Running;
    field_ = field;
    command_.reset();
    left_ = polls;
#if (defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI) || \
    (defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS) || \
    (defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI)
    if (route == RegisterPath::EscDirect) {
        if (standalone_) system_.sampleInterrupts((owner_.board_.spiConfiguration.value_or(0) & 4) != 0);
        if (field.data) {
            if (writeMask == detail::csrMask(field.width)) return writeDirect();
            // The merged write uses the same validated width and address.
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
            if (detail::beckhoff(profile.pdi)) {
                const auto bytes = detail::beckhoffFrameBytes(field.address, field.width, true);
                system_.reserve(0, 0, 0, static_cast<detail::WireCount>(bytes));
            } else
#endif
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
            if (system_.parallelDirect())
                system_.reserve(0, 0, 0, static_cast<detail::WireCount>(
                    system_.parallelCoreCycles(field.address, field.width)));
            else
#endif
            {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
                const auto frame = planDirect(profile, detail::directRequest(field.address,field.width,true),
                                              owner_.port_.maxBytes);
                system_.reserve(0, 0, detail::directHoldUs, static_cast<std::uint16_t>(frame.wireBytes));
#endif
            }
            mergeMask_ = writeMask;
            mergeValue_ = *field.data;
            field_.data.reset();
        }
        return publishCore(system_.readDirect(field.address, field.width, validating_), Phase::DirectRead, false);
    }
#endif
    if (field.data && writeMask != detail::csrMask(field.width)) {
        // Only ordinary User RAM can enter this read/merge/write path.
        // Reserve a second idle, DATA stage, launch and completion poll.
        system_.reserve(2, 2);
        mergeMask_ = writeMask;
        mergeValue_ = *field.data;
        writePolls_ = polls;
        field_.data.reset();
    }
    return launchCore();
}

void Controller::Session::beginGroup(WireBudget* budget) noexcept {
    system_.resume(owner_.last_);
    budget_ = budget;
    if (budget_) system_.continueWire(budget_->startUs, budget_->sent, budget_->elapsedHoldUs);
    owner_.busy_ = active_ = grouped_ = true;
}

void Controller::Session::reserveGroup(unsigned reads, unsigned writes, unsigned hostWrites,
                                       unsigned hostReads, bool currentWrite, unsigned extraHoldUs) noexcept {
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    if (detail::beckhoff(owner_.profile_.pdi)) {
        const auto bytes = reads * detail::beckhoffFrameBytes(0, 4, false) +
                           writes * detail::beckhoffFrameBytes(0, 4, true);
        system_.reserve(static_cast<std::uint16_t>(hostReads), static_cast<std::uint16_t>(hostWrites),
                        extraHoldUs, static_cast<detail::WireCount>(bytes));
        return;
    }
#endif
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (system_.parallelDirect()) {
        system_.reserve(static_cast<std::uint16_t>(hostReads), static_cast<std::uint16_t>(hostWrites), extraHoldUs,
                        static_cast<detail::WireCount>((reads + writes) * system_.parallelCoreCycles(0, 4)));
        return;
    }
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (owner_.profile_.pdi == SpiPdi::Direct) {
        // Later widths can depend on live values. Allow a full aligned
        // DWORD (including any leading pads) and every posted write wait.
        const auto& profile = owner_.profile_;
        const auto read = planDirect(profile,detail::directRequest(0,4,false),40);
        const auto write = planDirect(profile,detail::directRequest(0,4,true),40);
        auto hold = detail::directHoldUs * (writes + unsigned(currentWrite)) + extraHoldUs;
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        hold += read.waitUs * reads;
#endif
        // A full wake plan can exceed 65535 slots with configured quad gaps.
        const auto bytes = static_cast<detail::WireCount>(read.wireBytes) * reads +
                           static_cast<detail::WireCount>(write.wireBytes) * writes;
        system_.reserve(static_cast<std::uint16_t>(hostReads), static_cast<std::uint16_t>(hostWrites),
                        hold, static_cast<detail::WireCount>(bytes));
        return;
    }
#else
    (void)currentWrite;
#endif
    // Minimum per later command includes idle, launch, one poll and DATA.
    system_.reserve(static_cast<std::uint16_t>(3 * reads + 2 * writes + hostReads),
                    static_cast<std::uint16_t>(reads + 2 * writes + hostWrites), extraHoldUs);
}

CoreReply Controller::Session::advanceGroup(CoreRequest field, std::uint16_t polls,
                                           unsigned laterReads, unsigned laterWrites,
                                           std::optional<std::uint32_t> expectedIdle,
                                           unsigned finalHostWrite, unsigned finalHostReads,
                                           unsigned extraHoldUs) noexcept {
    if (step_ == Step::Pending) return checkCore();
    reserveGroup(laterReads, laterWrites, finalHostWrite, finalHostReads, field.data.has_value(), extraHoldUs);
#if (defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI) || \
    (defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS) || \
    (defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI)
    if (detail::directMapped(owner_.profile_.pdi)) {
        field_ = field;
        if (field.data) return writeDirect();
        return publishCore(system_.readDirect(field.address, field.width), Phase::DirectRead, false);
    }
#endif
    if (field.address != field_.address || field.width != field_.width) command_.reset();
    field_ = field;
    left_ = polls;
    return launchCore(expectedIdle);
}

CoreReply Controller::Session::launchCore(std::optional<std::uint32_t> expectedIdle) noexcept {
    const bool write = field_.data.has_value();
    const std::uint16_t reads = key_ == Key::Final ? 0 : write ? 1 : 2;
    auto idle = system_.read(Reg::CsrCmd, 0, reads, write ? 2 : 1);
    // A masked update has two commands for the same field. Preserve
    // the completed read sample if the second idle check fails.
    if (!idle.value) return publishCore(idle, Phase::CsrIdle, false);
    command_ = idle.value;
    if (*command_ & busy) {
        idle.detail.code = Code::Busy;
        return publishCore(idle, Phase::CsrIdle, true);
    }
    // Only BUSY self-clears. A changed idle echo between halves reveals
    // intervening access even when the foreign command has already ended.
    if (expectedIdle && ((*command_ ^ *expectedIdle) & commandFields)) {
        idle.detail.code = Code::Invalidated;
        return publishCore(idle, Phase::CsrIdle, false);
    }
    if (write) {
        const auto stage = system_.write(Reg::CsrData, *field_.data, 0, reads, 1);
        if (stage.detail.code != Code::Success) return publishCore(stage, Phase::CsrStage, false);
    }
    auto launch = system_.write(Reg::CsrCmd, commandWord(field_), 0, reads);
    if (launch.detail.code == Code::Success) launch.detail.code = Code::Pending;
    return publishCore(launch, Phase::CsrLaunch, launch.detail.attempt.deviceEffectPossible);
}

CoreReply Controller::Session::checkCore() noexcept {
    if (step_ == Step::WriteReady) {
        step_ = Step::Running;
        system_.reserve(0, 0);
#if (defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI) || \
    (defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS) || \
    (defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI)
        if (detail::directMapped(owner_.profile_.pdi)) return writeDirect();
#endif
        return launchCore();
    }
    if (step_ != Step::Pending)
        return reject(field_, step_ == Step::Running ? Code::Busy : Code::InvalidRequest);
    step_ = Step::Running;
    auto poll = system_.read(Reg::CsrCmd, 0, field_.data ? 0 : 1);
    if (!poll.value) return publishCore(poll, Phase::CsrWait, true);
    command_ = poll.value;
    // Only BUSY self-clears. A conflicting direction, size or address on
    // any poll breaks ownership, even if a later sample would match.
    if ((*command_ & commandFields) != (commandWord(field_) & ~busy)) {
        poll.detail.code = Code::Invalidated;
        return publishCore(poll, Phase::CsrWait, true);
    }
    if (*command_ & busy) {
        poll.detail.code = --left_ ? Code::Pending : Code::NotReady;
        return publishCore(poll, Phase::CsrWait, true);
    }
    if (field_.data) return publishCore(poll, Phase::CsrWait, false);
    return publishCore(system_.read(Reg::CsrData), Phase::CsrData, false);
}

CoreReply Controller::Session::publishCore(detail::SystemReply reply, Phase phase,
                                           bool outstanding) noexcept {
    auto& d = reply.detail;
    d.operation = field_.data ? Operation::CoreWrite : Operation::CoreRead;
    d.phase = phase;
    if (d.space == RegisterPath::System || d.space == RegisterPath::EscDirect) system_.publish(d);
    if (phase == Phase::DirectWrite && d.code != Code::Success && d.attempt.deviceEffectPossible)
        d.open.writePossiblyCommitted = true;
    // A clean launch or a failed poll cannot confirm a write. Retain
    // both obligations through Pending and any failed publication.
    if (field_.data && phase == Phase::CsrWait && d.code != Code::Success) outstanding = true;
    d.open.csrCommandOutstanding = outstanding;
    if (field_.data && outstanding && phase != Phase::CsrIdle)
        d.open.writePossiblyCommitted = true;
    CoreReply result{d, field_, std::nullopt, command_};
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    if (d.code == Code::Success) result.beckhoffEvents = reply.beckhoffEvents;
#endif
    if (d.code == Code::Pending) {
        step_ = Step::Pending;
        return result;
    }
    if (key_ != Key::None) {
        // Reset owns release, including a failed key.
        step_ = Step::Idle;
        return result;
    }
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    // Both FASTREAD and WRITE can report AL events during the address.
    if (d.code == Code::Success) {
        result.earlyAlEvents = reply.addressSample;
        result.earlyStatus = reply.dummySample;
    }
#endif
    if (d.code == Code::Success && !field_.data) {
        // All four CSR DATA bytes update even for narrow reads. Ignore the rest.
        const auto value = *reply.value & detail::csrMask(field_.width);
        if (mergeMask_) {
            field_.data = (value & ~mergeMask_) | mergeValue_;
            left_ = writePolls_;
            step_ = Step::WriteReady;
            result.detail.code = Code::Pending;
            return result;
        }
        result.value = value;
        if (validating_) {
            const auto path = phase == Phase::DirectRead ? RegisterPath::EscDirect : RegisterPath::EscCsr;
            (void)recipe_.observe(path, static_cast<std::uint16_t>(field_.address),
                                  static_cast<std::uint8_t>(field_.width), *result.value);
            step_ = Step::Idle;
            return result;
        }
    }

    if (grouped_) {
        step_ = Step::Idle;
        return result;
    }

    // A failed validation cannot continue, even if the host ID matched.
    // On a ready binding only a wholly unstarted refusal preserves access.
    if (validating_) {
        // finish() describes discovery only. Revoke that snapshot too.
        // The core reply carries the failed phase and recovery obligations.
        result_.status = ProbeStatus::Invalidated;
        result_.detail.code = Code::Invalidated;
        result_.value.reset();
    }
    releaseField(d);
    return result;
}

void Controller::Session::releaseField(const OperationResult& d) noexcept {
    // Only successful actions can continue a pass. Include a clean FIFO
    // drain even if the caller subsequently discards its image.
    if (budget_ && d.code == Code::Success) {
        budget_->startUs = system_.startUs();
        budget_->sent = system_.wireBytes();
        budget_->elapsedHoldUs = system_.elapsedHoldUs();
    }
    if ((d.space == RegisterPath::System || d.space == RegisterPath::EscDirect) && !d.attempt.invalidTime)
        owner_.last_ = system_.last();
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (owner_.profile_.pdi == SpiPdi::Direct && d.open.writePossiblyCommitted
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
        && !system_.parallelDirect()
#endif
    )
        owner_.directPending_ = true;
#endif
    if (d.open.busNotReleased
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
        || d.open.parallelResetRequired
#endif
    ) owner_.state_ = AccessState::Uncertain;
    else if (d.attempt.generationChanged || d.attempt.invalidTime) owner_.state_ = AccessState::Closed;
    else if (d.code != Code::Success && d.deviceEffectPossible) owner_.state_ = AccessState::Uncertain;
    else if (validating_) owner_.state_ = AccessState::Closed;
    step_ = Step::Ended;
    owner_.busy_ = active_ = false;
}

bool Controller::Session::contradictsBinding(EscRegister field, std::uint32_t value,
                                              bool straps) const noexcept {
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (const auto check = recipe_.parallelCheck(field)) return (value & check->mask) != check->expected;
#endif
    return detail::contradictsStartup(owner_.profile_.device, owner_.board_, field,
                                      value, straps, owner_.profile_.pdi);
}

} // namespace lan925x
