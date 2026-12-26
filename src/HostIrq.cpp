#include "ControllerSession.h"

namespace lan925x {
namespace {
using Code = OperationCode;
using Reg = SystemRegister;
using Op = Operation;
} // namespace

OperationResult Controller::Session::beginIrq(Op op, bool valid) noexcept {
    OperationResult d{};
    d.operation = op;
    if (owner_.busy_) d.code = Code::Busy;
    else if (!valid) d.code = Code::InvalidRequest;
    else if (owner_.state_ != AccessState::Ready) d.code = Code::NotReady;
    else {
        beginGroup();
        d.code = Code::Success;
    }
    return d;
}

detail::SystemReply Controller::Session::readIrqWord(Reg reg, std::uint16_t laterReads,
                                                     std::uint16_t laterWrites) noexcept {
    auto r = system_.read(reg, 0, laterReads, laterWrites);
    // Never use an undriven all-high reply to enable a source or drive a pad.
    if (r.value == 0xFFFFFFFFu) {
        r.detail.code = Code::FloatingBus;
        r.value.reset();
    }
    return r;
}

OperationResult Controller::Session::finishIrq(Op op, OperationResult d, bool write, bool blocked) noexcept {
    d.operation = op;
    d.phase = write ? OperationPhase::SystemWrite : OperationPhase::SystemRead;
    if (d.space == RegisterPath::System) system_.publish(d);
    if (write && d.code != Code::Success && d.attempt.deviceEffectPossible)
        d.open.writePossiblyCommitted = true;
    // A successful guard read with a live source requires no transport recovery.
    releaseField(d);
    if (blocked && d.code == Code::Success) d.code = Code::Busy;
    return d;
}

IrqResult Controller::readIrq(std::int64_t deadlineUs) noexcept {
    constexpr auto op = Op::IrqRead;
    Session s(*this, deadlineUs);
    const auto admission = s.beginIrq(op, true);
    if (admission.code != Code::Success) return {admission};

    const auto cfg = s.readIrqWord(Reg::IrqCfg, 2);
    if (!cfg.value) return {s.finishIrq(op, cfg.detail, false)};
    const auto en = s.readIrqWord(Reg::IntEn, 1);
    if (!en.value) return {s.finishIrq(op, en.detail, false)};
    // Startup checked PDI 0150[2] on 53/54. 52 has no such declaration.
    s.system_.sampleInterrupts((board_.spiConfiguration.value_or(0) & 4) != 0);
    const auto sts = s.readIrqWord(Reg::IntSts);
    IrqResult r{s.finishIrq(op, sts.detail, false)};
    if (r.detail.code == Code::Success)
        r.snapshot = IrqSnapshot{*cfg.value, *en.value, *sts.value, sts.addressSample, sts.dummySample};
    return r;
}

// DS00001909A pp. 57-58, DS00003421B/3422B pp. 64-65. Never copy
// the clock selection, live status or a self-clearing bit from a read.
OperationResult Controller::configureIrq(IrqPin pin, bool outputEnabled, std::uint8_t interval10Us,
                                          bool restart, std::int64_t deadlineUs) noexcept {
    constexpr auto op = Op::IrqConfigure;
    Session s(*this, deadlineUs);
    const bool wired = pin == IrqPin::OpenDrainLow || pin == IrqPin::PushPullLow ||
                       pin == IrqPin::PushPullHigh;
    const auto admission = s.beginIrq(op, wired);
    if (admission.code != Code::Success) return admission;
    const auto word = (std::uint32_t{interval10Us} << 24) | (restart ? 0x4000u : 0u) |
                      (outputEnabled ? 0x100u : 0u) | (pin == IrqPin::PushPullHigh ? 0x10u : 0u) |
                      (pin == IrqPin::OpenDrainLow ? 0u : 1u);
    return s.finishIrq(op, s.system_.write(Reg::IrqCfg, word).detail, true);
}

OperationResult Controller::setIrqSources(std::uint32_t mask, std::int64_t deadlineUs) noexcept {
    constexpr auto op = Op::IrqSources;
    Session s(*this, deadlineUs);
    const auto admission = s.beginIrq(op, !(mask & ~irq::sources));
    if (admission.code != Code::Success) return admission;
    const auto en = s.readIrqWord(Reg::IntEn, 0, 1);
    if (!en.value) return s.finishIrq(op, en.detail, false);
    const auto word = mask | (*en.value & irq::software);
    return s.finishIrq(op, s.system_.write(Reg::IntEn, word).detail, true);
}

// SW_INT_EN triggers on a rising edge (52 section 8.2.5, 53/54 section 7.2.5).
OperationResult Controller::setSoftwareIrq(bool enable, std::int64_t deadlineUs) noexcept {
    constexpr auto op = Op::SoftwareIrq;
    Session s(*this, deadlineUs);
    const auto admission = s.beginIrq(op, true);
    if (admission.code != Code::Success) return admission;
    const auto en = s.readIrqWord(Reg::IntEn, 0, 1);
    if (!en.value || (enable && (*en.value & irq::software)))
        return s.finishIrq(op, en.detail, false, true);
    const auto word = (*en.value & irq::sources) | (enable ? irq::software : 0u);
    return s.finishIrq(op, s.system_.write(Reg::IntEn, word).detail, true);
}

OperationResult Controller::clearIrq(std::uint32_t mask, std::int64_t deadlineUs) noexcept {
    constexpr auto op = Op::IrqClear;
    Session s(*this, deadlineUs);
    const auto admission = s.beginIrq(op, mask && !(mask & ~irq::clearable));
    if (admission.code != Code::Success) return admission;
    if (mask & irq::power) {
        // PMT_CTRL status B:A at 17:16, enables at 15:14. A new source
        // can still arrive before W1C. Recheck status after the write.
        const auto pm = s.readIrqWord(Reg::PmtCtrl, 0, 1);
        if (!pm.value) return s.finishIrq(op, pm.detail, false);
        // PMT_CTRL[0] mirrors HW_CFG.READY (52 p. 49, 53/54 p. 59).
        // No write is legal while low, even if a source also blocks PME.
        if (!(*pm.value & 1u)) {
            auto d = s.finishIrq(op, pm.detail, false);
            if (d.code == Code::Success) {
                state_ = AccessState::Closed;
                d.code = Code::NotReady;
            }
            return d;
        }
        if (*pm.value & (*pm.value >> 2) & 0xC000u)
            return s.finishIrq(op, pm.detail, false, true);
    }
    return s.finishIrq(op, s.system_.write(Reg::IntSts, mask).detail, true);
}

} // namespace lan925x
