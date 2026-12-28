#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
#include "ControllerSession.h"
#include "SystemTiming.h"

namespace lan925x {
namespace detail {

// DS00001909A tables 10-1/2, DS00003421B and DS00003422B tables 9-1/2/3.
// Initial dummies and length follow the address width.
LaneInstruction instruction(LaneFormat format) noexcept {
    switch (format) {
    case LaneFormat::DualData: return {0x3B,0x32,1,1,2,1};
    case LaneFormat::DualIo:   return {0xBB,0xB2,1,2,2,2};
    case LaneFormat::QuadData: return {0x6B,0x62,1,1,4,1};
    case LaneFormat::QuadIo:   return {0xEB,0xE2,1,4,4,4};
    case LaneFormat::Sqi:      return {0x0B,0x02,4,4,4,3};
    default: return {};
    }
}

OperationResult SpiSystem::changeMode(bool enable) noexcept {
    const std::uint8_t command = enable ? 0x38 : 0xFF;
    std::uint8_t rx{};
    return runFrame(RegisterPath::System,0,&command,&rx,1,true).detail;
}

} // namespace detail

namespace {
// Cover every possible predecessor, even across operations or after
// a missing reply. No credit for length or dummy clocks.
bool fits(const LanePort& port, LaneFormat format, const SpiProfile& profile) noexcept {
    const auto op = detail::instruction(format);
    if (!op.data || (port.pins != 2 && port.pins != 4) || op.data > port.pins ||
        port.inactiveNs < 50 || !port.observe || !port.exchange) return false;
    const auto clocks = 8u/op.command + 16u/op.address;
    // Figures 10-17 and 9-22. The header samples span clocks-1
    // periods. Between frames allow only CS hold and setup (5 ns
    // each) and one high (mode 0) or low (mode 3) time of at least
    // 5.5 ns. Round down and cap that credit at one SCK period.
    const auto covers = [&](std::uint32_t ns) {
        const auto remaining = ns > port.inactiveNs ? ns - port.inactiveNs : 0u;
        return detail::intervalFits(remaining,0,clocks,profile.clockHz) &&
               detail::intervalFits(remaining,15,clocks-1,profile.clockHz);
    };
    for (const auto& rule : detail::readDelays)
        if (!covers(rule.ns)) return false;
    return covers(detail::defaultWriteDelayNs);
}
} // namespace

Controller::Controller(LanePort port, LaneFormat format, SpiProfile profile, StartupBoard board) noexcept
    : laneContext_(port.context), laneObserve_(port.observe), laneExchange_(port.exchange),
      profile_(spiBindingProfile(profile)), board_(board), spiFormat_(format) {
    if (profile.lanes != LaneFormat::Serial || format == LaneFormat::Sqi ||
        !fits(port,format,profile)) {
        profile_.lanes = LaneFormat::Invalid;
        return;
    }
    profile_.lanes = format;
    profile.lanes = LaneFormat::Sqi;
    const auto size = hostReadBytes(profile);
    sqiAllowed_ = size && size <= port.maxBytes && fits(port,LaneFormat::Sqi,profile);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (profile.pdi == SpiPdi::Direct && sqiAllowed_)
        sqiAllowed_ = planDirect(profile,{DirectCommand::FastRead,0x140,1},port.maxBytes).ready();
#endif
    port_ = {this,port.maxBytes,[](void* context) {
        const auto& owner = *static_cast<Controller*>(context);
        return owner.laneObserve_(owner.laneContext_);
    },exchangeLanes};
}

SpiTransfer Controller::exchangeLanes(void* context, const std::uint8_t* tx, std::uint8_t* rx,
                                      std::size_t bytes, std::int64_t deadlineUs) noexcept {
    const auto& owner = *static_cast<Controller*>(context);
    const auto frame = detail::laneFrame(owner.profile_,tx,bytes);
    return owner.laneExchange_(owner.laneContext_,frame,tx,rx,deadlineUs);
}

LaneFrame detail::laneFrame(const SpiProfile& profile, const std::uint8_t* tx,
                            std::size_t bytes) noexcept {
    const auto op = instruction(profile.lanes);
    LaneFrame frame{};
    frame.command = {1,op.command};
    if (tx[0] == 0x01) {
        frame.data = {39,op.command}; // SETCFG has no address or dummy.
    } else if (bytes != 1) {
        frame.read = tx[0] == op.read;
        frame.address = {2,op.address};
        if (frame.read) {
            if (profile.device != Device::Lan9252)
                frame.length = {1u + unsigned(tx[3] >= 128),op.address};
            std::size_t dummy = op.dummy;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
            if (profile.setConfig) {
                // System reads carry exactly one aligned DWORD with no
                // internal gaps. Use the actual frame during bootstrap,
                // confirmation and reset. Core traffic follows SETCFG.
                const bool system = (tx[1] & 0x30) == 0x30;
                dummy = system ? bytes - 8 : directCounts(profile).fastRead.initial;
            }
#endif
            frame.dummy = {dummy,op.address};
        }
        frame.data = {bytes - frame.wireBytes(),op.data};
    }
    return frame;
}

void Controller::restoreSpi() noexcept {
    profile_.lanes = spiFormat_;
    modeUncertain_ = false;
}

OperationResult Controller::setSqi(bool enable, std::int64_t deadlineUs) noexcept {
    constexpr auto op = Operation::LaneMode;
    Session session(*this,deadlineUs);
    const auto admission = session.beginHost(op,laneExchange_ &&
        (!enable || (sqiAllowed_ && profile_.lanes != LaneFormat::Sqi)));
    if (admission.code != OperationCode::Success) return admission;

    auto result = session.finishHost(op,session.system_.changeMode(enable),true);
    if (result.code == OperationCode::Success && !enable) {
        restoreSpi();
    } else if (result.attempt.deviceEffectPossible) {
        sqiGeneration_ = last_.generation;
        modeUncertain_ = result.code != OperationCode::Success;
        if (!modeUncertain_) profile_.lanes = LaneFormat::Sqi;
    }
    return result;
}

} // namespace lan925x
#endif
