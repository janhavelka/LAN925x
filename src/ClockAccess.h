#pragma once

#include "ControllerSession.h"
#include "FieldAccess.h"

namespace lan925x::detail {

inline ClockWriteResult refuseClock(Operation op, OperationCode code) noexcept {
    ClockWriteResult result{};
    result.detail.operation = op;
    result.detail.code = code;
    return result;
}

// Keep each target effect across guards, later halves and verification.
// A failed write of host DATA or CMD can also set the transport flag alone.
inline void recordClock(ClockWriteResult& result, const CoreReply& reply, bool upper) noexcept {
    const auto op = result.detail.operation;
    result.detail = reply.detail;
    auto& d = result.detail;
    d.operation = op;
    result.lastCommand = reply.lastCommand;
    result.address = static_cast<std::uint16_t>(reply.field.address);
    if (reply.field.data) {
        auto& effect = upper ? result.high : result.low;
        if (d.phase == OperationPhase::CsrLaunch && d.attempt.deviceEffectPossible)
            effect = CoreEffect::Possible;
        if (d.code == OperationCode::Success) effect = CoreEffect::Completed;
    }
}

inline void retainClockWrite(ClockWriteResult& result) noexcept {
    if (result.detail.code != OperationCode::Success && result.discardObservations())
        result.detail.open.writePossiblyCommitted = true;
}

} // namespace lan925x::detail
