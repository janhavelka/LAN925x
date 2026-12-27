#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
#include "LAN925x/Controller.h"

namespace lan925x {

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
