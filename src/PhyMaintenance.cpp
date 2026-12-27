#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
#include "ControllerSession.h"
#include "PhyMaintenance.h"

#include <iterator>

namespace lan925x {
namespace {
using A = PhyAction;
using S = detail::PhyStep;
using Code = OperationCode;
using Medium = ExternalPhy::Medium;

constexpr bool tdr(A a) noexcept { return a == A::TdrTx || a == A::TdrRx; }
constexpr bool loop(A a) noexcept { return a >= A::Near10 && a <= A::Connector100; }

constexpr std::uint32_t settingMask(A a) noexcept {
    switch (a) {
    case A::Advertisement: return 0xADFF; // No extended page, bit 14 or bit 9.
    case A::NextPage: return 0xB7FF; // Toggle is read-only.
    case A::TdrPattern: return 0xFFFF;
    case A::Crossover: return 0xE800;
    case A::LinkDefaults: return 3;
    default: return 0;
    }
}

bool valid(Device device, PhyMaintenanceRequest r) noexcept {
    const auto a = r.action;
    if ((r.phy != MiiPhy::A && r.phy != MiiPhy::B) || a == A::None || a > A::LinkDefaults ||
        r.link == PhyLink::Unknown || r.link > PhyLink::Up100 || (r.value & ~settingMask(a))) return false;
    if (r.medium == Medium::Fiber) {
        // DS00001909A pp.141-142,162,205. No AN, crossover or cable tests.
        if (device != Device::Lan9252 || r.link == PhyLink::Up10 ||
            (a != A::SoftReset && a != A::Force100Full && a != A::Near100)) return false;
    } else if (r.medium != Medium::Copper) return false;
    if (a == A::MatchedLength) return r.link == PhyLink::Up100;
    if (tdr(a) || loop(a)) return r.link == PhyLink::Down;
    if (a == A::LinkDefaults) return device == Device::Lan9253 || device == Device::Lan9254;
    if (a == A::Advertisement) return (r.value & 31) == 1;
    if (a == A::Crossover) return (r.value & 0x6000) != 0x6000;
    return true;
}

constexpr std::uint16_t control(A a) noexcept {
    switch (a) {
    case A::SoftReset: return 0x8000;
    case A::Restart: return 0x3300;
    case A::Force10Half: return 0;
    case A::Force10Full: case A::Connector10: return 0x100;
    case A::Force100Half: return 0x2000;
    case A::Near10: return 0x4100;
    case A::Near100: return 0x6100;
    default: return 0x2100;
    }
}

constexpr std::uint8_t settingRegister(A a) noexcept {
    return a == A::Advertisement ? 4 : a == A::NextPage ? 7 : a == A::TdrPattern ? 24 : 27;
}
} // namespace

// Both integrated banks, tables 11-11 and 10-12. Verify mode and address
// before changing anything. Never write register 18 or consume register 1.
detail::PhySequence detail::maintenanceSequence(A a) noexcept {
    static constexpr S mode[]{S::Modes,S::Control,S::IdleTdr,S::SetControl,S::VerifyControl};
    static constexpr S loopback[]{S::Modes,S::Control,S::IdleTdr,S::EnergyMode,S::SetControl,S::VerifyControl,
                                S::RestoreControl,S::VerifyOldControl};
    static constexpr S cable[]{S::Modes,S::Control,S::IdleTdr,S::EnergyMode,S::Indication,S::SetPair,S::VerifyPair,
                              S::SetControl,S::VerifyControl,S::Link,S::Trigger,S::PollTdr,
                              S::RestoreControl,S::VerifyOldControl,S::RestorePair,S::VerifyOldPair};
    static constexpr S matched[]{S::Modes,S::Control,S::IdleTdr,S::Speed,S::Length,S::Speed,S::Link};
    static constexpr S setting[]{S::Modes,S::Control,S::IdleTdr,S::Setting,S::SetSetting,S::VerifySetting};
    static constexpr S hw[]{S::Modes,S::Control,S::IdleTdr,S::Hardware,S::UpdateHardware,S::VerifyHardware};
    if (tdr(a)) return {cable,std::size(cable)};
    if (loop(a)) return {loopback,std::size(loopback)};
    if (a == A::MatchedLength) return {matched,std::size(matched)};
    if (a == A::LinkDefaults) return {hw,std::size(hw)};
    if (settingMask(a)) return {setting,std::size(setting)};
    return {mode,std::size(mode)};
}

MiiResult Controller::Mii::startMaintenance(PhyMaintenanceRequest request, std::int64_t deadline,
                                            std::uint16_t polls, std::uint16_t mi,
                                            std::uint16_t csr) noexcept {
    if (session_ || owner_.busy_ || !polls || !valid(owner_.profile_.device,request)) {
        MiiResult r{};
        r.detail.operation = Operation::PhyMaintenance;
        r.detail.code = session_ || owner_.busy_ ? Code::Busy : Code::InvalidRequest;
        return r;
    }
    maintenance_ = request;
    phyLimit_ = polls;
    sample_ = 0;
    return start(Operation::PhyMaintenance,request.phy,18,0,request.value,deadline,mi,csr);
}

void Controller::Mii::selectMaintenance(S step) noexcept {
    auto& p = *result_.maintenance;
    auto& reg = result_.registerNumber;
    phyStep_ = step;
    switch (step) {
    case S::EnergyMode: reg = 17; break;
    case S::Modes: reg = 18; break;
    case S::Control: case S::VerifyControl: case S::VerifyOldControl: reg = 0; break;
    case S::IdleTdr: case S::PollTdr: reg = 25; break;
    case S::Indication: case S::VerifyPair: case S::VerifyOldPair: reg = 27; break;
    case S::Speed: reg = 31; break;
    case S::Length: reg = 28; break;
    case S::Setting: case S::VerifySetting: reg = settingRegister(p.action); break;
    case S::SetSetting:
        reg = settingRegister(p.action);
        word_ = value_;
        if (reg == 27 && owner_.profile_.device == Device::Lan9252)
            word_ |= static_cast<std::uint16_t>(*p.originalSetting & 32);
        break;
    case S::SetPair:
        reg = 27;
        word_ = static_cast<std::uint16_t>((*p.originalIndication & 0x820) |
                                           (p.action == A::TdrRx ? 0xA000 : 0x8000));
        break;
    case S::SetControl: reg = 0; word_ = control(p.action); break;
    case S::Trigger: reg = 25; word_ = 0x8000 | (*p.originalSetting & 0x4000); break;
    case S::RestoreControl: reg = 0; word_ = *p.originalControl; break;
    case S::RestorePair: reg = 27; word_ = *p.originalIndication; break;
    default: break; // ESC or system register, outside MDIO.
    }
}

void Controller::Mii::maintenanceEffect(CoreEffect progress) noexcept {
    auto& p = *result_.maintenance;
    switch (phyStep_) {
    case S::SetPair: p.crossover = progress; p.restoreRequired = true; break;
    case S::SetControl: p.control = progress; p.restoreRequired = loop(p.action) || tdr(p.action); break;
    case S::Trigger: p.trigger = progress; break;
    case S::RestoreControl: p.restoreControl = progress; break;
    case S::RestorePair: p.restoreCrossover = progress; break;
    case S::SetSetting: p.setting = progress; break;
    default: break;
    }
}

OperationCode Controller::Mii::observeMaintenance(std::uint16_t v) noexcept {
    auto& p = *result_.maintenance;
    const auto a = p.action;
    const bool first = owner_.profile_.device == Device::Lan9252;
    const unsigned pairMask = first ? 0xE820 : 0xE800;
    if (v == 0xFFFF && phyStep_ != S::Length &&
        !((phyStep_ == S::Setting || phyStep_ == S::VerifySetting) && a == A::TdrPattern))
        return Code::FloatingBus;
    switch (phyStep_) {
    case S::Modes: {
        // PHY 18 tables 11-12 and 10-13. Check MODE independently of Basic Control.
        const unsigned mode = (v >> 5) & 7;
        if ((v & 31) != result_.phyAddress || mode == 5 ||
            (first && bool(v & 0x400) != (maintenance_.medium == Medium::Fiber)))
            return Code::ConfigurationMismatch;
        if (mode == 6) return Code::NotReady;
        break;
    }
    case S::Control:
        if (v & 0x8200) return Code::Busy;
        if (v & 0x4880) return Code::NotReady; // Loop, power down or collision test.
        p.originalControl = v & 0x3100;
        break;
    case S::EnergyMode:
        // Management still responds when energy detection shuts down TX.
        if (v & 0x2000) return Code::NotReady;
        break;
    case S::IdleTdr:
        if (v & 0x8000) return Code::Busy;
        if (tdr(a)) p.originalSetting = v;
        break;
    case S::Indication:
        if ((v & 0x6000) == 0x6000) return Code::ConfigurationMismatch;
        p.originalIndication = static_cast<std::uint16_t>(v & pairMask);
        break;
    case S::Setting:
        p.originalSetting = static_cast<std::uint16_t>(v & (a == A::Crossover ? pairMask : settingMask(a)));
        break;
    case S::VerifySetting:
        if ((v & (a == A::Crossover ? pairMask : settingMask(a))) != word_) return Code::ConfigurationMismatch;
        sample_ = word_;
        break;
    case S::VerifyPair:
        if ((v & pairMask) != word_) return Code::ConfigurationMismatch;
        break;
    case S::VerifyControl:
        if (a == A::SoftReset || a == A::Restart) {
            ++p.polls;
            if (v & (a == A::SoftReset ? 0x8000 : 0x200))
                return p.polls < phyLimit_ ? Code::Pending : Code::NotReady;
        }
        if (a != A::SoftReset && (v & 0xFB80) != (word_ & 0xF980)) return Code::ConfigurationMismatch;
        sample_ = v;
        p.testActive = loop(a);
        break;
    case S::PollTdr:
        // Figures 11-5 and 10-5. A prior completion is sticky until restart.
        ++p.polls;
        if ((v & 0x8100) != 0x100) return p.polls < phyLimit_ ? Code::Pending : Code::NotReady;
        sample_ = v;
        break;
    case S::VerifyOldControl:
        if ((v & 0xFB80) != word_) return Code::CleanupError;
        if (tdr(a)) break;
        [[fallthrough]];
    case S::VerifyOldPair:
        if (phyStep_ == S::VerifyOldPair && (v & pairMask) != word_) return Code::CleanupError;
        // Check the filter in the completed sample after restoring 0 and 27.
        // Never issue a second write to the trigger register to repair it.
        if (tdr(a) && ((sample_ ^ *p.originalSetting) & 0x4000)) return Code::CleanupError;
        p.settingsRestored = true;
        p.restoreRequired = false;
        // An unchanged sticky completion with no observed restart is ambiguous.
        if (tdr(a) && p.polls == 1 && !((sample_ ^ *p.originalSetting) & 0x7FF)) return Code::NotReady;
        break;
    case S::Speed:
        if (phyMode(v).speed != PhyMode::Speed::Mbps100 || ((*p.originalControl & 0x1000) && !(v & 0x1000)))
            return Code::NotReady;
        break;
    case S::Length: sample_ = v; break;
    default: break;
    }
    return Code::Success;
}

// 53 pp.377-378, 54 pp.399-400. Change only the selected A/B defaults.
// HW_CFG does not replace the explicit MDIX and Basic Control commands.
OperationResult Controller::Mii::hardwareDefaults(bool write, unsigned reads, unsigned writes) noexcept {
    auto& p = *result_.maintenance;
    auto& bus = session_->system_;
    bus.reserve(static_cast<std::uint16_t>(3*reads+2*writes),static_cast<std::uint16_t>(reads+2*writes));
    const unsigned shift = maintenance_.phy == MiiPhy::A ? 23u : 24u;
    const auto bits = ((maintenance_.value & 1) | ((maintenance_.value & 2) << 1)) << shift;
    const auto expected = (p.originalHardware.value_or(0) & 0x0780001Fu & ~(std::uint32_t{5} << shift)) | bits;
    const auto reg = SystemRegister::HwCfg;
    auto reply = write ? bus.write(reg,expected) : session_->readCheckedWord(reg);
    auto& d = reply.detail;
    d.phase = write ? OperationPhase::SystemWrite : OperationPhase::SystemRead;
    if (d.space == RegisterPath::System) bus.publish(d);
    if (write && d.attempt.deviceEffectPossible) {
        p.setting = d.code == Code::Success ? CoreEffect::Completed : CoreEffect::Possible;
        if (p.setting == CoreEffect::Possible) d.open.writePossiblyCommitted = true;
    }
    if (!write && d.code == Code::Success) {
        const auto v = *reply.value;
        if (!(v & 0x08000000)) d.code = Code::NotReady;
        else if (!p.originalHardware) p.originalHardware = v;
        else if ((v & 0x0780001F) != expected) d.code = Code::ConfigurationMismatch;
        else sample_ = value_;
    }
    return d;
}

void Controller::Mii::publishMaintenance() noexcept {
    auto& p = *result_.maintenance;
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    if (p.action == A::SoftReset) owner_.resetSignalQuality(result_.phyAddress == 1 ? 2 : 1);
#endif
    result_.data = sample_;
    if (tdr(p.action)) {
        p.faultType = static_cast<std::uint8_t>((sample_ >> 9) & 3);
        if (*p.faultType == 1 || *p.faultType == 2) p.distance = static_cast<std::uint8_t>(sample_);
    } else if (p.action == A::MatchedLength) p.matchedLength = static_cast<std::uint8_t>(sample_ >> 12);
}
} // namespace lan925x
#endif
