#include "ControllerSession.h"
#include "FieldAccess.h"

#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using Source = DcSource;
using E = EscRegister;
using R = ReadEffect;

// DS00001909A pp. 276-280, 291, DS00003421B pp. 347-351, 362,
// DS00003422B pp. 369-373, 384. Only the system and buffer timestamps
// document a PDI latch. Keep all control and edge reads separate.
struct Selection {
    E reg;
    unsigned width;
    R effect;
    unsigned index{};
};

Selection select(Source source) noexcept {
    switch (source) {
    case Source::System:
    case Source::SystemLow: return {E::DcSystemTime, 8, R::Snapshot};
    case Source::Receive0: return {E::DcReceiveTime, 4, R::Observe, 0};
    case Source::Receive1: return {E::DcReceiveTime, 4, R::Observe, 1};
    case Source::Receive2: return {E::DcReceiveTime, 4, R::Observe, 2};
    case Source::Processing: return {E::DcProcessingTime, 8, R::Observe};
    case Source::EcatBufferChange: return {E::DcEcatBufferChangeTime, 4, R::Snapshot};
    case Source::PdiBufferStart: return {E::DcPdiBufferStartTime, 4, R::Snapshot};
    case Source::PdiBufferChange: return {E::DcPdiBufferChangeTime, 4, R::Snapshot};
    case Source::TimeDifference: return {E::DcTimeDifference, 4, R::Observe};
    case Source::SpeedDifference: return {E::DcSpeedDifference, 2, R::Observe};
    }
    return {};
}

DcResult refused(Code code) noexcept {
    DcResult result{};
    result.detail.operation = Operation::DcRead;
    result.detail.code = code;
    return result;
}
} // namespace

Controller::DcRead::~DcRead() {
    if (session_) session_->~Session();
}

DcResult Controller::DcRead::start(Source source, std::int64_t deadlineUs,
                                   std::uint16_t polls) noexcept {
    if (session_ || owner_.busy_) return refused(Code::Busy);
    const auto target = select(source);
    if (!polls || !target.width) return refused(Code::InvalidRequest);
    const auto& p = owner_.profile_;
    const auto rule = detail::fieldRule(p.device, p.pdi, target.reg, target.index);
    const auto& f = rule.field;
    if (p.pdi != SpiPdi::Compatibility || f.path != RegisterPath::EscCsr ||
        rule.reader != detail::FieldOwner::ClockSample || f.readEffect != target.effect ||
        f.widthBytes != target.width || f.address % target.width || f.address > 0x1000u - target.width)
        return refused(Code::InvalidRequest);
    if (owner_.state_ != AccessState::Ready) return refused(Code::NotReady);

    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(DcRead));
    session_ = ::new (storage_) Session(owner_, deadlineUs);
    session_->beginGroup();
    result_ = {};
    field_ = f;
    source_ = source;
    polls_ = polls;
    step_ = 0;
    return check();
}

DcResult Controller::DcRead::check() noexcept {
    if (running_) return refused(Code::Busy);
    if (!session_) return refused(Code::InvalidRequest);
    running_ = true;
    const bool processing = source_ == Source::Processing;
    const unsigned last = processing ? 2 : source_ == Source::System ? 1 : 0;
    const bool upper = processing ? step_ != 1 : step_ == 1;
    result_.address = static_cast<std::uint16_t>(field_.address + (upper ? 4 : 0));
    const auto width = field_.widthBytes == 2 ? 2u : 4u;
    const auto reply = session_->advanceGroup({result_.address, width}, polls_, last - step_, 0,
                                              result_.lastCommand);
    auto& d = result_.detail;
    d = reply.detail;
    d.operation = Operation::DcRead;
    result_.lastCommand = reply.lastCommand;
    if (!upper && field_.readEffect == R::Snapshot) {
        if (d.phase == OperationPhase::CsrLaunch && d.attempt.deviceEffectPossible)
            result_.snapshotRead = CoreEffect::Possible;
        if (d.phase == OperationPhase::CsrData) result_.snapshotRead = CoreEffect::Completed;
    }
    if (d.code == Code::Success) {
        if (step_ < last) {
            if (upper) high_ = *reply.value;
            else low_ = *reply.value;
            ++step_;
            d.code = Code::Pending;
        } else if (processing && high_ != *reply.value) {
            // A new receive capture crossed a DWORD boundary. Never retry.
            d.code = Code::Invalidated;
        } else {
            observe(*reply.value);
        }
    }
    if (d.code != Code::Pending) {
        session_->releaseField(d);
        session_->~Session();
        session_ = nullptr;
    }
    running_ = false;
    return result_;
}

void Controller::DcRead::observe(std::uint32_t word) noexcept {
    DcSample sample{source_, owner_.last_.generation};
    switch (source_) {
    case Source::System:
        sample.value = SystemTime<std::uint64_t>{(std::uint64_t{word} << 32) | low_};
        break;
    case Source::SystemLow:
        sample.value = SystemTime<std::uint32_t>{word};
        break;
    case Source::Processing:
        sample.value = LocalTime<std::uint64_t>{(std::uint64_t{word} << 32) | low_};
        break;
    case Source::Receive0:
    case Source::Receive1:
    case Source::Receive2:
    case Source::EcatBufferChange:
    case Source::PdiBufferStart:
    case Source::PdiBufferChange:
        sample.value = LocalTime<std::uint32_t>{word};
        break;
    case Source::TimeDifference: {
        const bool sign = (word & 0x80000000u) != 0;
        sample.value = SystemTimeDifference{word, owner_.profile_.device == Device::Lan9252 ? sign : !sign};
        break;
    }
    case Source::SpeedDifference:
        sample.value = SpeedDifference{static_cast<std::uint16_t>(word)};
        break;
    }
    result_.sample = sample;
}

} // namespace lan925x
