#if defined(LAN925X_ENABLE_IRQ_CLOCK_TEST) && LAN925X_ENABLE_IRQ_CLOCK_TEST
#include "ControllerSession.h"

namespace lan925x {

// 52 section 8.2.7, 53/54 section 7.2.7. Preserve interval, output
// gate and polarity. Force push-pull. Never echo status or restart.
OperationResult Controller::IrqClockTest::start(IrqPin pin, std::int64_t deadlineUs) noexcept {
    constexpr auto op = Operation::IrqClockStart;
    Session s(owner_, deadlineUs);
    const auto admission = s.beginHost(op, pin == IrqPin::IsolatedClock && !previous_);
    if (admission.code != OperationCode::Success) return admission;
    const auto cfg = s.readCheckedWord(SystemRegister::IrqCfg, 0, 1);
    if (!cfg.value || (*cfg.value & 2)) return s.finishHost(op, cfg.detail, false, true);
    previous_ = *cfg.value & 0xFF000111u;
    generation_ = owner_.last_.generation;
    const auto write = s.system_.write(SystemRegister::IrqCfg, *previous_ | 3);
    const auto d = s.finishHost(op, write.detail, true);
    if (d.code != OperationCode::Success && !d.open.writePossiblyCommitted) previous_.reset();
    return d;
}

OperationResult Controller::IrqClockTest::restore(IrqPin pin, std::int64_t deadlineUs) noexcept {
    constexpr auto op = Operation::IrqClockRestore;
    Session s(owner_, deadlineUs);
    const auto admission = s.beginHost(op, pin == IrqPin::IsolatedClock && previous_ &&
                                          generation_ == owner_.last_.generation);
    if (admission.code != OperationCode::Success) return admission;
    const auto write = s.system_.write(SystemRegister::IrqCfg, *previous_);
    const auto d = s.finishHost(op, write.detail, true);
    if (d.code == OperationCode::Success) previous_.reset();
    return d;
}

} // namespace lan925x
#endif
