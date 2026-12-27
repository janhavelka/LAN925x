#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
#include "LAN925x/Controller.h"

namespace lan925x {

SignalQualityState Controller::signalQualityState() const noexcept {
    auto state = signal_;
    if (state_ != AccessState::Ready) state.prepared = false;
    if (!state.prepared) state.captured = 0;
    return state;
}

void Controller::resetSignalQuality(std::uint8_t mask) noexcept {
    signal_.touched &= static_cast<std::uint8_t>(~mask);
    signal_.testMode &= static_cast<std::uint8_t>(~mask);
    signal_.prepared = false;
    signal_.captured = 0;
}

MiiResult Controller::Mii::startSignalQualityPreparation(
    std::optional<std::uint32_t> testWriteRegister, const SignalQualitySettings& settings,
    std::int64_t deadline, std::uint16_t limit, std::uint16_t csr) noexcept {
    MiiResult refusal{};
    refusal.detail.operation = Operation::SignalQualityPrepare;
    refusal.signal = SignalQualityProgress{owner_.signalQualityState()};
    if (session_ || owner_.busy_) {
        refusal.detail.code = OperationCode::Busy;
        return refusal;
    }
    // Table 10-12 omits both test registers. Never alias a listed
    // register or the direct control at 20, even with a declaration.
    const auto reg = testWriteRegister.value_or(0);
    const auto device = owner_.profile_.device;
    const auto enabled = settings.enabledWord();
    if ((device != Device::Lan9253 && device != Device::Lan9254) || !enabled ||
        !((reg >= 9 && reg <= 12) || reg == 15 || reg == 19 || (reg >= 21 && reg <= 23))) {
        refusal.detail.code = OperationCode::InvalidRequest;
        return refusal;
    }
    if (owner_.signal_.touched) {
        refusal.detail.code = OperationCode::NotReady;
        return refusal;
    }
    testWrite_ = static_cast<std::uint8_t>(reg);
    enabled_ = *enabled;
    for (unsigned i = 0; i < thresholds_.size(); ++i)
        thresholds_[i] = static_cast<std::uint16_t>(settings.thresholds[i]);
    return start(Operation::SignalQualityPrepare,MiiPhy::A,20,0,0,deadline,limit,csr);
}

// DS00003421B p.199 and DS00003422B p.220. Direct writes on both
// PHYs precede all device 30 accesses. Field 5 clears enable, 6-12
// program the table, and 13 latches all settings on the rising edge.
void Controller::Mii::selectSignal(unsigned field) noexcept {
    constexpr std::uint16_t direct[]{0x0400,0,0x0400,0x7200,0x4401};
    result_.write = result_.read = CoreEffect::None;
    if (field < 5) {
        result_.registerNumber = field == 3 ? testWrite_ : 20;
        word_ = direct[field];
        return;
    }
    const bool config = field == 5 || field == 13;
    result_.mmd = MmdProgress{{MmdDevice::Vendor1,config ? 22u : 23u + (field-6)}};
    value_ = field == 5 ? 0 : field == 13 ? enabled_ : thresholds_[field-6];
}

void Controller::Mii::signalEffect(CoreEffect progress) noexcept {
    auto& r = result_;
    if (progress == CoreEffect::Completed) ++r.signal->completed;
    const std::uint8_t bit = r.phyAddress == 1 ? 2 : 1;
    // A possible trigger supersedes the previous capture, even on reply loss.
    if (r.detail.operation == Operation::SignalQualityCapture && phase_ == MmdPhase::Transfer)
        owner_.signal_.captured &= static_cast<std::uint8_t>(~bit);
    if (r.mmd) return;
    // Mark at launch, before even a failed return can abandon the workspace.
    owner_.signal_.touched |= bit;
    if (r.signal->completed >= 4 && word_ == 0x0400) owner_.signal_.testMode |= bit;
}

// DS00003421B pp.259-260 and DS00003422B pp.280-281. The enable
// edge latches these fields and the seven separately written thresholds.
std::optional<std::uint16_t> SignalQualitySettings::enabledWord() const noexcept {
    if (mseFilter > 31 || mseScale > 3 || peakFilter > 15 || peakScale > 3) return {};
    for (auto threshold : thresholds)
        if (threshold > 511) return {};
    return static_cast<std::uint16_t>((peakScale << 14) | (peakFilter << 10) |
                                     (mseScale << 8) | 0x60u | mseFilter);
}

namespace {
// DS00003421B pp.256-257 and DS00003422B pp.277-278. MSE bit 9
// indicates invalidity independently for each word. SQI bits 0 and 4 are reserved.
SignalQualityReading decode(std::uint16_t mse, unsigned index, std::uint8_t peak) noexcept {
    const auto status = peak == 255 ? PeakStatus::NotReady :
                        peak >= 64 ? PeakStatus::Invalid : PeakStatus::Valid;
    return {static_cast<std::uint16_t>(mse & 0x1FF), !(mse & 0x200),
            static_cast<std::uint8_t>(index & 7), peak, status};
}
} // namespace

SignalQualityReading SignalQuality::current() const noexcept {
    return decode(mseWord,indexWord >> 1,static_cast<std::uint8_t>(peakWord));
}

SignalQualityReading SignalQuality::worst() const noexcept {
    return decode(worstMseWord,indexWord >> 5,static_cast<std::uint8_t>(peakWord >> 8));
}

} // namespace lan925x
#endif
