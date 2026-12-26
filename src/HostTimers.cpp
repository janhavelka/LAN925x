#include "ControllerSession.h"

namespace lan925x {
namespace {
using Code = OperationCode;
using Reg = SystemRegister;
using Op = Operation;

// DS00001909A pp. 297-300, DS00003421B pp. 372-374, DS00003422B
// pp. 394-396. Only bit 29 and the low half of GPT_CFG are writable.
constexpr std::uint32_t run = 0x20000000u;
constexpr std::uint32_t loadMask = 0xFFFFu;
} // namespace

FreeRunResult Controller::readFreeRun(std::int64_t deadlineUs) noexcept {
    constexpr auto op = Op::FreeRunRead;
    Session s(*this, deadlineUs);
    const auto admission = s.beginHost(op, true);
    if (admission.code != Code::Success) return {admission};

    // The sample immediately before rollover is indistinguishable from all-high MISO.
    const auto counter = s.system_.read(Reg::FreeRun);
    FreeRunResult result{s.finishHost(op, counter.detail, false)};
    if (result.detail.code == Code::Success)
        result.sample = FreeRunSample{*counter.value, last_.generation, this};
    return result;
}

TimerResult Controller::readTimer(std::int64_t deadlineUs) noexcept {
    constexpr auto op = Op::TimerRead;
    Session s(*this, deadlineUs);
    const auto admission = s.beginHost(op, true);
    if (admission.code != Code::Success) return {admission};

    const auto cfg = s.readCheckedWord(Reg::GptCfg, 2);
    if (!cfg.value) return {s.finishHost(op, cfg.detail, false)};
    const auto count = s.readCheckedWord(Reg::GptCnt, 1);
    if (!count.value) return {s.finishHost(op, count.detail, false)};
    const auto status = s.readCheckedWord(Reg::IntSts);
    TimerResult result{s.finishHost(op, status.detail, false)};
    if (result.detail.code == Code::Success)
        result.snapshot = TimerSnapshot{last_.generation, static_cast<std::uint16_t>(*cfg.value),
            static_cast<std::uint16_t>(*count.value), (*cfg.value & run) != 0, (*status.value & irq::timer) != 0};
    return result;
}

OperationResult Controller::loadTimer(std::uint32_t ticks, std::int64_t deadlineUs) noexcept {
    constexpr auto op = Op::TimerLoad;
    Session s(*this, deadlineUs);
    const auto admission = s.beginHost(op, ticks <= loadMask);
    if (admission.code != Code::Success) return admission;
    const auto cfg = s.readCheckedWord(Reg::GptCfg, 0, 1);
    if (!cfg.value) return s.finishHost(op, cfg.detail, false);
    const auto word = (*cfg.value & run) | ticks;
    return s.finishHost(op, s.system_.write(Reg::GptCfg, word).detail, true);
}

OperationResult Controller::enableTimer(std::int64_t deadlineUs) noexcept {
    constexpr auto op = Op::TimerEnable;
    Session s(*this, deadlineUs);
    const auto admission = s.beginHost(op, true);
    if (admission.code != Code::Success) return admission;
    const auto cfg = s.readCheckedWord(Reg::GptCfg, 0, 1);
    if (!cfg.value || (*cfg.value & run)) return s.finishHost(op, cfg.detail, false, true);
    const auto word = (*cfg.value & loadMask) | run;
    return s.finishHost(op, s.system_.write(Reg::GptCfg, word).detail, true);
}

OperationResult Controller::stopTimer(std::int64_t deadlineUs) noexcept {
    constexpr auto op = Op::TimerStop;
    Session s(*this, deadlineUs);
    const auto admission = s.beginHost(op, true);
    if (admission.code != Code::Success) return admission;
    return s.finishHost(op, s.system_.write(Reg::GptCfg, loadMask).detail, true);
}

} // namespace lan925x
