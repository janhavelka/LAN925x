#include "ControllerSession.h"
#include "FieldAccess.h"
#include "PhyMaintenance.h"

#include <iterator>
#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using E = EscRegister;
using W = WriteEffect;
using Owner = detail::FieldOwner;

// DS00001909A pp.264-267, DS00003421B pp.335-338, DS00003422B pp.357-360.
// The master must keep assignment stable. Check ECAT and PDI separately,
// including Force, then confirm control, write enable and idle.
enum Action {
    Initial, Ecat, Free, Claim, Held, Idle, SavePhy, SaveRegister, SaveData,
    SelectPhy, SelectRegister, CheckPhy, CheckRegister, Read, PollRead, Data,
    Stage, CheckStage, Write, PollWrite, RestorePhy, RestoreRegister, RestoreData,
    PriorPhy, PriorRegister, PriorData, Release, Released,
    Configuration, Link, HardwareRead, HardwareWrite,
    Descriptor, Port0, Port1, Port2, Clear, Repoint
};
constexpr Action begin[]{
    Initial, Ecat, Free, Claim,
    Ecat, Held, Idle, SavePhy, SaveRegister, SaveData,
    Ecat, Held, Idle, SelectPhy, SelectRegister, CheckPhy, CheckRegister,
    Ecat, Held, Idle, Read, PollRead,
    Ecat, Held, Idle, Data
};
constexpr Action update[]{
    Ecat, Held, Idle, Repoint, Stage, CheckStage, CheckPhy, CheckRegister,
    Ecat, Held, Idle, Write, PollWrite
};
constexpr Action cleanup[]{
    Ecat, Held, Idle, RestorePhy, RestoreRegister, RestoreData, PriorPhy, PriorRegister, PriorData,
    Ecat, Held, Idle, Release, Released
};
// A single port write can destroy evidence on every port. Read the
// bank under the claim. Only a whole-bank request permits peer latches.
constexpr Action clear[]{
    Descriptor, Initial, Ecat, Free, Claim, Ecat, Held, Idle, Port0, Port1, Port2,
    Ecat, Held, Idle, Clear, Ecat, Held, Idle, Release, Released
};
constexpr unsigned restore = std::size(begin) + std::size(update);

constexpr bool clearingPorts(Operation op) noexcept {
    return op == Operation::PhyPortClear || op == Operation::PhyBankClear;
}

#if (defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE) || \
    (defined(LAN925X_ENABLE_PHY_MMD) && LAN925X_ENABLE_PHY_MMD) || \
    (defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY)
#define LAN925X_MII_INDIRECT 1
#endif

#if defined(LAN925X_MII_INDIRECT) || \
    (defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE)
// Keep one claim. After SelectPhy repeat a guarded register access for
// each phase. Reads skip staging, writes skip the final DATA fetch.
constexpr Action transfer[]{
    Ecat, Held, Idle, SelectRegister, Stage, CheckStage, CheckPhy, CheckRegister,
    Ecat, Held, Idle, Write, PollWrite, Ecat, Held, Idle, Data
};
constexpr unsigned prefix = 14; // through SelectPhy
static_assert(begin[prefix-1] == SelectPhy);
constexpr unsigned stride = std::size(transfer);
static_assert(transfer[stride-1] == Data && transfer[3] == SelectRegister);
#endif
#if defined(LAN925X_MII_INDIRECT)
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
// Each slot uses the guarded transfer path. A change of PHY takes
// just its first four actions (guard and selector). Alternate A/B for
// each direct write, then configure B followed by A under the same claim.
struct Preparation {
    static constexpr unsigned direct = 2 * 10 - 1;
    static constexpr unsigned perPhy = 9 * 7;
    static constexpr unsigned change = direct + perPhy;
    static constexpr unsigned count = change + 1 + perPhy;
    unsigned slot;
    constexpr bool switching() const noexcept {
        return slot < direct ? slot % 2 == 1 : slot == change;
    }
    constexpr unsigned command() const noexcept {
        return slot < change ? slot - direct : slot - change - 1;
    }
    constexpr unsigned field() const noexcept {
        return slot < direct ? slot / 4 : 5 + command() / 7;
    }
};
constexpr bool signalOperation(Operation op) noexcept {
    return op == Operation::SignalQualityPrepare || op == Operation::SignalQualityCapture ||
           op == Operation::SignalQualityRead;
}
#endif
constexpr bool indirect(Operation op) noexcept {
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    if (signalOperation(op)) return true;
#endif
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
    if (op == Operation::WakeRead || op == Operation::WakeWrite) return true;
#endif
    return op == Operation::MmdRead || op == Operation::MmdConsume || op == Operation::EeeAdvertisement;
}
#endif

#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
constexpr bool phyPower(Operation op) noexcept {
    return op == Operation::PhyPower || op == Operation::PhyPowerCheck;
}
#endif

struct Plan {
    Operation op;
    unsigned mode;
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    detail::PhySequence sequence{};
    static constexpr unsigned first = prefix + 2; // Insert configuration and link after Initial.
    constexpr detail::PhyStep step(unsigned i) const noexcept {
        return sequence.steps[(i-first)/stride];
    }
#endif

    constexpr unsigned cleanupStart() const noexcept {
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
        if (phyPower(op)) return restore + 1;
#endif
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
        if (sequence.steps) return first + stride * sequence.count;
#endif
#if defined(LAN925X_MII_INDIRECT)
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
        if (op == Operation::SignalQualityPrepare) return prefix + stride * Preparation::count;
        if (op == Operation::SignalQualityRead) return prefix + stride * 5 * 7;
#endif
        if (indirect(op)) return prefix + stride * (op == Operation::EeeAdvertisement ? 8u : 7u);
#endif
        return restore;
    }

#if defined(LAN925X_MII_INDIRECT)
    constexpr MmdPhase phase(unsigned i) const noexcept {
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
        if (op == Operation::SignalQualityPrepare)
            return static_cast<MmdPhase>(1 + Preparation{(i-prefix)/stride}.command() % 7);
        if (op == Operation::SignalQualityRead)
            return static_cast<MmdPhase>(1 + ((i-prefix)/stride) % 7);
#endif
        return static_cast<MmdPhase>((i-prefix)/stride + (op == Operation::EeeAdvertisement ? 0u : 1u));
    }

    constexpr bool writing(unsigned i) const noexcept {
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
        if (op == Operation::SignalQualityPrepare && (i-prefix)/stride < Preparation::direct) return true;
#endif
        const auto p = phase(i);
        return p == MmdPhase::AddressMode || p == MmdPhase::Index || p == MmdPhase::DataMode ||
               (p == MmdPhase::Transfer &&
                (op == Operation::EeeAdvertisement || op == Operation::SignalQualityPrepare ||
                 op == Operation::WakeWrite ||
                 op == Operation::SignalQualityCapture));
    }
#endif

    constexpr unsigned size() const noexcept {
        if (clearingPorts(op)) return std::size(clear);
        return cleanupStart() + static_cast<unsigned>(std::size(cleanup));
    }

    constexpr Action action(unsigned i) const noexcept {
        if (clearingPorts(op)) return clear[i];
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
        // Check enhanced link detection before the normal masked update.
        if (phyPower(op)) {
            if (!i) return Configuration;
            --i;
        }
#endif
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
        if (sequence.steps) {
            if (i == 0) return Initial;
            if (i == 1) return Configuration;
            if (i == 2) return Link;
            if (i < first) return begin[i-2];
            if (i >= cleanupStart()) return cleanup[i-cleanupStart()];
            const auto a = transfer[(i-first)%stride];
            using S = detail::PhyStep;
            if (a == SelectRegister) {
                if (step(i) == S::Link) return Link;
                if (step(i) == S::Hardware || step(i) == S::VerifyHardware) return HardwareRead;
                if (step(i) == S::UpdateHardware) return HardwareWrite;
            }
            if (!sequence.writing((i-first)/stride) && (a == Write || a == PollWrite))
                return a == Write ? Read : PollRead;
            return a;
        }
#endif
#if defined(LAN925X_MII_INDIRECT)
        if (indirect(op)) {
            if (i < prefix) return begin[i];
            if (i >= cleanupStart()) return cleanup[i-cleanupStart()];
            const auto a = transfer[(i-prefix)%stride];
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
            if (op == Operation::SignalQualityPrepare && a == SelectRegister &&
                Preparation{(i-prefix)/stride}.switching()) return SelectPhy;
#endif
            if (!writing(i) && (a == Write || a == PollWrite)) return a == Write ? Read : PollRead;
            return a;
        }
#endif
        if (i < std::size(begin)) return begin[i];
        if (i < restore) return update[i - std::size(begin)];
        return cleanup[i - restore];
    }

    constexpr unsigned next(unsigned i) const noexcept {
        ++i;
        if (i == size()) return i;
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
        if (sequence.steps) {
            if (i > first && i < cleanupStart()) {
                const auto previous = action(i-1);
                if (previous == Link || previous == HardwareRead || previous == HardwareWrite)
                    return i + stride - 4; // One guarded ESC or host access.
                if (action(i) == Stage && !sequence.writing((i-first)/stride)) return i + 2;
                if (previous == PollWrite) return i + 4;
            }
            return i;
        }
#endif
#if defined(LAN925X_MII_INDIRECT)
        if (indirect(op)) {
            if (i > prefix && i < cleanupStart()) {
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
                if (op == Operation::SignalQualityPrepare && action(i-1) == SelectPhy)
                    return i + stride - 4;
#endif
                if (action(i) == Stage && !writing(i)) return i + 2;
                if (action(i-1) == PollWrite) return i + 4;
            }
            return i;
        }
        if ((op == Operation::EdpdRead || op == Operation::WakeMode) && i == std::size(begin)) return restore;
#endif
        if (clearingPorts(op)) return i + (mode < 2 && clear[i] == Port2 ? 1u : 0u);
#if defined(LAN925X_ENABLE_PHY_ID_WRITE) && LAN925X_ENABLE_PHY_ID_WRITE
        // After selector verification go straight to the guarded DATA stage.
        if (op == Operation::PhyIdentityWrite && i < std::size(begin) && begin[i-1] == CheckRegister)
            return std::size(begin);
#endif
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
        if (op == Operation::PhyPowerCheck && i == std::size(begin)+1) return cleanupStart();
#endif
        if (i == std::size(begin) && (op == Operation::MiiRead || op == Operation::MiiConsume))
            return restore;
        return i + (action(i) == Repoint && op != Operation::PhyInterruptRecheck ? 1u : 0u);
    }
};

constexpr E field(Action a) noexcept {
    switch (a) {
    case Configuration: return E::EscConfiguration;
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    case Link: return E::DlStatus;
#endif
    case Descriptor: return E::PortDescriptor;
    case Port0: case Port1: case Port2: case Clear: return E::PhyPortStatus;
    case Ecat: return E::MiiEcatAccess;
    case Free: case Claim: case Held: case Release: case Released: return E::MiiPdiAccess;
    case SavePhy: case SelectPhy: case CheckPhy: case RestorePhy: case PriorPhy:
        return E::MiiPhyAddress;
    case SaveRegister: case SelectRegister: case Repoint: case CheckRegister: case RestoreRegister: case PriorRegister:
        return E::MiiRegisterAddress;
    case SaveData: case Data: case Stage: case CheckStage: case RestoreData: case PriorData:
        return E::MiiData;
    default: return E::MiiControlStatus;
    }
}

constexpr W effect(Action a) noexcept {
    switch (a) {
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    case HardwareWrite: return W::Fields;
#endif
    case Clear: return W::ClearOnWrite;
    case Repoint: return W::Stage;
    case Claim: case Release: return W::Fields;
    case SelectPhy: case SelectRegister: case Stage:
    case RestorePhy: case RestoreRegister: case RestoreData: return W::Stage;
    case Read: case Write: return W::Command;
    default: return W::Unavailable;
    }
}

unsigned index(Action a, unsigned target) noexcept {
    if (a == Clear) return target;
    return a >= Port0 && a <= Port2 ? unsigned(a-Port0) : 0;
}

bool allowed(const SpiProfile& p, Action a, unsigned target) noexcept {
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    if (a == HardwareRead || a == HardwareWrite) {
        const auto hw = detail::fieldRule(p.device,p.pdi,SystemRegister::HwCfg,0);
        return hw.writer == Owner::HardwareConfig && hw.field.writeEffect == W::Fields &&
               hw.permits(Owner::Passive,detail::Direction::Read,RegisterPath::System,4,0x0F80001F);
    }
#endif
    const auto reg = field(a);
    const auto rule = detail::fieldRule(p.device, p.pdi, reg, index(a,target));
    const auto& info = rule.field;
    const unsigned width = reg == E::MiiControlStatus || reg == E::MiiData || reg == E::DlStatus ? 2u : 1u;
    if (!detail::corePath(info.path) || info.widthBytes != width ||
        info.address % width || info.address > 0x1000u - width) return false;
    if (a == Configuration || a == Link)
        return rule.permits(Owner::Passive,detail::Direction::Read,info.path,width,a == Link ? 0x3F77 : 0x7F);
    if (a == Descriptor)
        return rule.permits(Owner::Passive,detail::Direction::Read,info.path,width,0xFF);
    const auto owner = reg == E::PhyPortStatus ? Owner::PhyStatus : Owner::Mii;
    if (effect(a) == W::Unavailable)
        return rule.reader == owner && info.readEffect == ReadEffect::Observe;
    return rule.writer == owner && info.writeEffect == effect(a);
}

// Tables 11-11 and 10-12. Preserve identity, mode and address (18).
// No MMD or vendor-specific access on an external PHY.
bool permitted(Operation op, bool external, std::uint32_t number,
               std::uint32_t mask, std::uint32_t value) noexcept {
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    if (op == Operation::PhyPowerCheck) return !external && !number && !mask && !value;
    if (op == Operation::PhyPower) return !external && !number && mask == 0x800 && !(value & ~mask);
#endif
#if defined(LAN925X_ENABLE_PHY_ID_WRITE) && LAN925X_ENABLE_PHY_ID_WRITE
    if (op == Operation::PhyIdentityWrite)
        return !external && (number == 2 || number == 3) && value <= 0xFFFFu;
#endif
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
    if (op == Operation::WakeMode) return !external && number == 17 && !mask && !value;
    if (op == Operation::WakeArm)
        return !external && number == 17 && mask == 8192 && !(value & ~mask);
#endif
    if (op == Operation::MiiWrite) {
        // Integrated interrupt enables (pp.172-173,232-233,253-254)
        // or standard external pause advertisement. Never copy commands.
        const auto bits = external ? 0x0C00u : 0x03FEu;
        return number == (external ? 4u : 30u) && mask && !(mask & ~std::uint32_t{bits}) &&
               !(value & ~mask);
    }
    const bool consume = number == 1 || number == 6 || (!external && number == 29);
    if (consume) return op == Operation::MiiConsume;
    return op == Operation::MiiRead && (number <= 8 || (!external &&
           (number == 18 || number == 26 || number == 27 || number == 30 || number == 31)));
}

Code checkBank(const MiiResult& r) noexcept {
    bool pending = false;
    const unsigned ports = r.chipMode < 2 ? 2 : 3;
    for (unsigned i = 0; i < ports; ++i) {
        const auto status = r.beforeClear[i];
        if (!status || (*status & 0xC0)) return Code::ConfigurationMismatch;
        if (*status & 0x28) {
            if (r.port && i != *r.port) return Code::NotReady;
            pending = true;
        }
    }
    return pending ? Code::Success : Code::NotReady;
}

MiiResult refused(Operation op, Code code) noexcept {
    MiiResult r{};
    r.detail.operation = op;
    r.detail.code = code;
    return r;
}
} // namespace

#if defined(LAN925X_MII_INDIRECT)
// DS00001909A pp.157-158,175-176, DS00003421B pp.219-220,235-236,
// DS00003422B pp.240-241,256-257. Read back both address fields before
// switching to data. Never read 14 to verify the switch itself.
void Controller::Mii::selectMmd(MmdPhase phase) noexcept {
    phase_ = phase;
    const auto selector = result_.mmd->selector;
    const auto dev = static_cast<std::uint16_t>(selector.device);
    auto& reg = result_.registerNumber;
    switch (phase) {
    case MmdPhase::CheckEnable: reg = 16; break;
    case MmdPhase::AddressMode: case MmdPhase::CheckAddressMode:
        reg = 13;
        word_ = dev;
        break;
    case MmdPhase::Index: case MmdPhase::CheckIndex:
        reg = 14;
        word_ = static_cast<std::uint16_t>(selector.index);
        break;
    case MmdPhase::DataMode: case MmdPhase::CheckDataMode:
        reg = 13;
        word_ = static_cast<std::uint16_t>(0x4000u | dev);
        break;
    case MmdPhase::Transfer:
        reg = 14;
        word_ = value_;
        break;
    }
}

OperationCode Controller::Mii::observeMmd(std::uint16_t data) noexcept {
    if (phase_ == MmdPhase::Transfer) {
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
        if (result_.detail.operation == Operation::SignalQualityRead) {
            signalWords_[result_.mmd->selector.index - 16u] = data;
            return Code::Success;
        }
#endif
        word_ = data; // All ones is a valid saturated wake error count.
        return Code::Success;
    }
    if (phase_ != MmdPhase::CheckEnable) {
        // PHY 13 bits 13:5 have unspecified read values (all parts
        // pp.5,7). PHY 14 in address mode uses all sixteen bits.
        const auto mask = phase_ == MmdPhase::CheckIndex ? 0xFFFFu : 0xC01Fu;
        return (data & mask) == word_ ? Code::Success : Code::Invalidated;
    }
    if (data == 0xFFFF) return Code::FloatingBus;
    return value_ && !(data & 4) ? Code::NotReady : Code::Success;
}
#endif

Controller::Mii::~Mii() {
    if (session_) session_->~Session();
}

MiiResult Controller::Mii::startRead(MiiPhy phy, std::uint32_t number, std::int64_t deadline,
                                     std::uint16_t limit, std::uint16_t csr) noexcept {
    return start(Operation::MiiRead,phy,number,0,0,deadline,limit,csr);
}

MiiResult Controller::Mii::startConsume(MiiPhy phy, std::uint32_t number, std::int64_t deadline,
                                        std::uint16_t limit, std::uint16_t csr) noexcept {
    return start(Operation::MiiConsume,phy,number,0,0,deadline,limit,csr);
}

MiiResult Controller::Mii::startWrite(MiiPhy phy, std::uint32_t number, std::uint32_t mask,
                                      std::uint32_t value, std::int64_t deadline,
                                      std::uint16_t limit, std::uint16_t csr) noexcept {
    return start(Operation::MiiWrite,phy,number,mask,value,deadline,limit,csr);
}

MiiResult Controller::Mii::startConsumeLink(MiiPhy phy, std::int64_t deadline,
                                            std::uint16_t limit, std::uint16_t csr) noexcept {
    return startConsume(phy,1,deadline,limit,csr);
}

MiiResult Controller::Mii::startConsumeExpansion(MiiPhy phy, std::int64_t deadline,
                                                 std::uint16_t limit, std::uint16_t csr) noexcept {
    return startConsume(phy,6,deadline,limit,csr);
}

MiiResult Controller::Mii::startConsumeInterrupts(MiiPhy phy, std::int64_t deadline,
                                                  std::uint16_t limit, std::uint16_t csr) noexcept {
    return startConsume(phy,29,deadline,limit,csr);
}

MiiResult Controller::Mii::startInterruptMask(MiiPhy phy, std::uint32_t mask, std::uint32_t value,
                                             std::int64_t deadline, std::uint16_t limit,
                                             std::uint16_t csr) noexcept {
    return startWrite(phy,30,mask,value,deadline,limit,csr);
}

MiiResult Controller::Mii::startClearPortErrors(std::uint32_t port, std::int64_t deadline,
                                               std::uint16_t csr) noexcept {
    return start(Operation::PhyPortClear,MiiPhy::A,port,0,0,deadline,0,csr);
}

MiiResult Controller::Mii::startClearPortBank(std::int64_t deadline, std::uint16_t csr) noexcept {
    return start(Operation::PhyBankClear,MiiPhy::A,0,0,0,deadline,0,csr);
}

MiiResult Controller::Mii::start(Operation op, MiiPhy phy, std::uint32_t number, std::uint32_t mask,
                                 std::uint32_t value, std::int64_t deadline,
                                 std::uint16_t limit, std::uint16_t csr,
                                 [[maybe_unused]] MmdSelector selector) noexcept {
    if (session_ || owner_.busy_) return refused(op,Code::Busy);
    const auto& p = owner_.profile_;
    // StartupRecipe checked Product ID bits 33:32 against this immutable
    // declaration. Tables 14-1/13-1 and external routing pp.203/270/291.
    const auto mode = owner_.board_.chipMode.value_or(255);
    const bool external = phy == MiiPhy::External;
    Plan plan{op,mode};
    const bool clearing = clearingPorts(op);
    bool valid = clearing ? number < (mode < 2 ? 2u : 3u) : permitted(op,external,number,mask,value);
#if defined(LAN925X_ENABLE_PHY_ALTINT) && LAN925X_ENABLE_PHY_ALTINT
    if (op == Operation::PhyInterruptMode || op == Operation::PhyInterruptRecheck)
        valid = !external && number == 17;
#endif
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    if (signalOperation(op)) {
        valid = !external && (p.device == Device::Lan9253 || p.device == Device::Lan9254);
        signalReads_ = signalWrites_ = 0;
    }
#endif
#if defined(LAN925X_ENABLE_PHY_MMD) && LAN925X_ENABLE_PHY_MMD
    if (!external && validExtended(op,selector,mask,value)) valid = true;
#endif
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    if (op == Operation::PhyMaintenance && !external) {
        plan.sequence = detail::maintenanceSequence(maintenance_.action);
        valid = true;
    }
#endif
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
    if (op == Operation::WakeRead || op == Operation::WakeWrite) {
        const auto i = selector.index;
        valid = !external && selector.device == MmdDevice::Pcs && number == 14 &&
                (i == 32784 || i == 32785 || (op == Operation::WakeWrite &&
                 (i == 32786 || (i >= 32801 && i <= 32808) || (i >= 32865 && i <= 32867))));
    }
#endif
    if (external_) {
        if (mode < 2 || external_->address != (mode == 3 ? 0u : 2u))
            return refused(op,Code::InvalidRequest);
        // DS00001909A p.205. No auto-negotiation on a fiber port.
        if (external_->medium == ExternalPhy::Medium::Fiber) {
            if (p.device != Device::Lan9252 || external_->pauseAdvertisement ||
                (external && number > 3)) return refused(op,Code::InvalidRequest);
        } else if (external_->medium != ExternalPhy::Medium::Copper)
            return refused(op,Code::InvalidRequest);
    }
    if (!p.externalEepromDefaults ||
        mode > 3 || (p.device == Device::Lan9252 && mode == 1) ||
        (phy != MiiPhy::A && phy != MiiPhy::B && !external) ||
        (external && (!external_ || (op == Operation::MiiWrite && !external_->pauseAdvertisement))) ||
        !valid || (!clearing && limit < 2) || !csr) return refused(op,Code::InvalidRequest);
    std::uint64_t fields = 0;
    for (unsigned i = 0; i < plan.size(); i = plan.next(i)) {
        const auto a = plan.action(i);
        if (!allowed(p,a,number)) return refused(op,Code::InvalidRequest);
        fields += a == PollRead || a == PollWrite ? limit : 1u;
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
        if (signalOperation(op)) {
            if (effect(a) != W::Unavailable) ++signalWrites_;
            else signalReads_ += a == PollRead || a == PollWrite ? 2u : 1u;
        }
#endif
    }
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    // Each additional device poll repeats a single guarded MDIO read.
    const auto task = maintenance_.action;
    if (plan.sequence.steps && (task == PhyAction::TdrTx || task == PhyAction::TdrRx ||
                                task == PhyAction::SoftReset || task == PhyAction::Restart))
        fields += std::uint64_t{phyLimit_-1u} * (std::uint32_t{14} + limit);
#endif
    if (!owner_.supportsCoreBytes() || fields > owner_.maxPollFrames() / (std::uint32_t{csr}+3u))
        return refused(op,Code::InvalidRequest);
    if (owner_.state_ != AccessState::Ready) return refused(op,Code::NotReady);
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    if (op == Operation::SignalQualityCapture || op == Operation::SignalQualityRead) {
        const auto bit = phy == MiiPhy::A ? 1u : 2u;
        if (!owner_.signal_.prepared ||
            (op == Operation::SignalQualityRead && !(owner_.signal_.captured & bit)))
            return refused(op,Code::NotReady);
    }
#endif
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(Mii));
    session_ = ::new (storage_) Session(owner_,deadline);
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    auto* budget = powerBudget_;
#else
    WireBudget* budget = nullptr;
#endif
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
    if (wakeBudget_) budget = wakeBudget_;
    // Signal quality preparation starts on A and selects both PHYs under one claim.
    if (!external) ++owner_.wakeEpoch_[phy == MiiPhy::B ? 1 : 0];
    if (op == Operation::SignalQualityPrepare) ++owner_.wakeEpoch_[1];
#endif
    session_->beginGroup(budget);
    result_ = {};
    result_.detail.operation = op;
    result_.generation = owner_.last_.generation;
    result_.chipMode = mode;
#if defined(LAN925X_MII_INDIRECT)
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    if (signalOperation(op)) result_.signal.emplace();
#endif
    if (indirect(op) && op != Operation::SignalQualityPrepare && op != Operation::SignalQualityRead)
        result_.mmd = MmdProgress{selector};
#endif
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    if (plan.sequence.steps) result_.maintenance = PhyMaintenanceProgress{maintenance_.action};
#endif
    if (op == Operation::PhyPortClear) result_.port = static_cast<std::uint8_t>(number);
    if (!clearing) {
        result_.phyAddress = external ? static_cast<std::uint8_t>(external_->address) :
                             phy == MiiPhy::B ? 1 : mode == 3 ? 2 : 0;
        result_.registerNumber = static_cast<std::uint8_t>(number);
    }
    limit_ = limit;
    csrPolls_ = csr;
    mask_ = static_cast<std::uint16_t>(mask);
    value_ = static_cast<std::uint16_t>(value);
    word_ = value_;
    step_ = 0;
    outcome_ = Code::Success;
    return check();
}

void Controller::Mii::observe(std::uint16_t v) noexcept {
    auto& r = result_;
    auto& d = r.detail;
    auto& code = d.code;
    Plan plan{d.operation,r.chipMode};
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    if (r.maintenance) plan.sequence = detail::maintenanceSequence(r.maintenance->action);
#endif
    const auto a = plan.action(step_);
    switch (a) {
    case Configuration:
        if (v & (2u | (16u << r.phyAddress))) code = Code::ConfigurationMismatch;
        break;
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    case Link:
        if (v == 0xFFFF) code = Code::FloatingBus;
        else if (!(v & 1)) code = Code::NotReady;
        else if (bool(v & (16u << r.phyAddress)) != (maintenance_.link != PhyLink::Down)) {
            if (!d.open.miiClaimUnresolved) code = Code::NotReady;
            else {
                outcome_ = Code::NotReady;
                step_ = plan.cleanupStart();
                code = Code::Pending;
            }
        }
        break;
#endif
    case Descriptor:
        if (detail::contradictsStartup(owner_.profile_.device,owner_.board_,E::PortDescriptor,v))
            code = Code::ConfigurationMismatch;
        break;
    case Port0: case Port1: case Port2: {
        const auto port = index(a,0);
        r.beforeClear[port] = static_cast<std::uint8_t>(v);
        if (port == (r.chipMode < 2 ? 1u : 2u)) outcome_ = checkBank(r);
        break;
    }
    case Ecat:
        r.ecatAccess = static_cast<std::uint8_t>(v);
        if (v) code = d.open.miiClaimUnresolved ? Code::Invalidated : Code::Busy;
        break;
    case Free: case Held: case Released:
        r.pdiAccess = static_cast<std::uint8_t>(v);
        if (a == Free && v) code = Code::Busy;
        if (a == Held && v != 1) code = Code::Invalidated;
        if (a == Released) {
            if (v) code = Code::CleanupError;
            else d.open.miiClaimUnresolved = false;
        }
        break;
    case Initial: case Idle: case PollRead: case PollWrite: {
        r.lastStatus = v;
        if (a == Initial) r.initialStatus = v;
        const bool poll = a == PollRead || a == PollWrite;
        auto& count = a == PollWrite ? r.writePolls : r.readPolls;
        if (poll) {
            ++count;
            (a == PollRead ? r.readStatus : r.writeStatus) = v;
        }
        const bool requireDetectionOff =
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
            phyPower(d.operation) ||
#endif
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
            r.maintenance.has_value() ||
#endif
            (r.registerNumber == 4 && mask_) ||
            (external_ && external_->medium == ExternalPhy::Medium::Fiber);
        if (v == 0xFFFF) code = Code::FloatingBus;
        else if ((v & 0xFA) != 2 || ((v ^ *r.initialStatus) & 4) ||
                 (requireDetectionOff && (v & 4)) || (clearingPorts(d.operation) && !(v & 4)))
            code = Code::ConfigurationMismatch;
        else if (a != Initial && !(v & 1)) code = Code::Invalidated;
        else if (!poll) {
            if ((v & 0x8300) || (a == Initial && (v & 1))) code = Code::Busy;
            else if ((v & 0x6000) && outcome_ == Code::Success) code = Code::NotReady;
        } else if (v & 0x8300) {
            if ((v & 0xE300) != (a == PollRead ? 0x8100 : 0x8200)) code = Code::Invalidated;
            else code = count == limit_ ? Code::NotReady : Code::Pending;
        } else {
            d.open.miiCommandOutstanding = false;
            // Command bits self-clear. Immediate idle alone cannot
            // distinguish a missed launch from a completed command.
            if (count == 1 || (v & 0x6000)) {
                outcome_ = Code::NotReady;
                step_ = plan.cleanupStart();
                code = Code::Pending;
            } else commandEffect(a == PollWrite,CoreEffect::Completed);
        }
        break;
    }
    case SavePhy: case SaveRegister:
        if (v > 31) code = Code::ConfigurationMismatch;
        else (a == SavePhy ? savedPhy_ : savedRegister_) = static_cast<std::uint8_t>(v);
        break;
    case SaveData: savedData_ = v; break;
    case CheckPhy: if (v != r.phyAddress) code = Code::Invalidated; break;
    case CheckRegister: if (v != r.registerNumber) code = Code::Invalidated; break;
    case Data:
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
        if (phyPower(d.operation)) {
            // The internal D3 check uses a zero mask and never writes.
            outcome_ = preparePhyPower(v);
            if (outcome_ != Code::Success || (v & mask_) == value_) {
                step_ = plan.cleanupStart();
                code = Code::Pending;
            }
            break;
        }
#endif
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
        if (r.maintenance) {
            const auto status = observeMaintenance(v);
            if (status == Code::Pending) {
                step_ -= stride - 1; // Data is the final action of a guarded read.
                code = Code::Pending;
            } else if (status != Code::Success) {
                outcome_ = status;
                step_ = plan.cleanupStart();
                code = Code::Pending;
            }
            break;
        }
#endif
#if defined(LAN925X_MII_INDIRECT)
        if (r.mmd) {
            outcome_ = observeMmd(v);
            if (outcome_ == Code::Invalidated) {
                code = outcome_; // Stale selection. Do not write through an uncertain claim.
                break;
            }
            if (outcome_ != Code::Success) {
                step_ = Plan{d.operation,r.chipMode}.cleanupStart();
                code = Code::Pending;
            }
            break;
        }
#endif
#if defined(LAN925X_ENABLE_PHY_MMD) && LAN925X_ENABLE_PHY_MMD
        if (r.registerNumber == 16) {
            outcome_ = observeExtended(v);
            if (outcome_ != Code::Success) {
                step_ = plan.cleanupStart();
                code = Code::Pending;
            }
            break;
        }
#endif
        word_ = v;
        // All ones can be a valid symbol count, but cannot authorize
        // a read-modify-write or a check of the interrupt mode.
        if (v == 0xFFFF && (r.registerNumber == 17 || (r.registerNumber == 30 && mask_))) {
            outcome_ = Code::FloatingBus;
            step_ = restore;
            code = Code::Pending;
            break;
        }
#if defined(LAN925X_ENABLE_PHY_ALTINT) && LAN925X_ENABLE_PHY_ALTINT
        if (d.operation == Operation::PhyInterruptMode || d.operation == Operation::PhyInterruptRecheck) {
            if (!prepareAlternate(v)) {
                outcome_ = Code::ConfigurationMismatch;
                step_ = restore;
                code = Code::Pending;
            }
            break;
        }
#endif
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
        if (d.operation == Operation::WakeArm || d.operation == Operation::WakeMode) {
            if (v & 64) {
                outcome_ = Code::ConfigurationMismatch; // Require primary IRQ semantics.
                step_ = restore;
                code = Code::Pending;
            } else if (mask_) word_ = value_; // 17.13 only, never echo ENERGYON or reserved bits.
            break;
        }
#endif
        if (mask_) {
            if (r.registerNumber == 30) word_ &= 0x03FE; // Reserved bits write zero.
            else if ((v & 0x521F) != 1) {
                // Require a standard IEEE selector and no reserved/extended page bits.
                outcome_ = Code::ConfigurationMismatch;
                step_ = restore;
                code = Code::Pending;
                break;
            }
            word_ = static_cast<std::uint16_t>((word_ & ~mask_) | value_);
        }
        break;
    case CheckStage: if (v != word_) code = Code::Invalidated; break;
    case PriorPhy: if (v != savedPhy_) code = Code::CleanupError; break;
    case PriorRegister: if (v != savedRegister_) code = Code::CleanupError; break;
    case PriorData:
        r.restored = v == savedData_;
        if (!r.restored) code = Code::CleanupError;
        break;
    default: break;
    }
}

void Controller::Mii::commandEffect(bool write, CoreEffect progress) noexcept {
    auto& r = result_;
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER && \
    defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    // Power-up resets the transceiver but retains its registers. Drop
    // both captures at the first possible change, keeping both test masks.
    if (write && r.detail.operation == Operation::PhyPower && progress == CoreEffect::Possible)
        owner_.resetSignalQuality(0);
#endif
#if defined(LAN925X_MII_INDIRECT)
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    if (r.signal) signalEffect(progress);
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
    // Energy detection can take the transceiver down without a further host command.
    if (write && r.detail.operation == Operation::WakeArm && progress == CoreEffect::Possible)
        owner_.resetSignalQuality(0);
#endif
#endif
    if (r.mmd) {
        r.mmd->commands[static_cast<unsigned>(phase_)] = progress;
        if (phase_ != MmdPhase::Transfer) return;
    }
#endif
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    if (write && r.maintenance) maintenanceEffect(progress);
#endif
    (write ? r.write : r.read) = progress;
}

MiiResult Controller::Mii::check() noexcept {
    auto& r = result_;
    auto& d = r.detail;
    const auto op = d.operation;
    if (running_) return refused(op,Code::Busy);
    if (!session_) return refused(op,Code::InvalidRequest);
    running_ = true;
    const auto& p = owner_.profile_;
    Plan plan{op,r.chipMode};
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    if (r.maintenance) {
        plan.sequence = detail::maintenanceSequence(r.maintenance->action);
        r.maintenance->testActive = false;
    }
#endif
    const auto a = plan.action(step_);
    const auto info = detail::fieldRule(p.device,p.pdi,field(a),index(a,r.port.value_or(0))).field;
    r.address = info.address;
#if defined(LAN925X_MII_INDIRECT)
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    if (op == Operation::SignalQualityPrepare && step_ >= prefix && (a == SelectRegister || a == SelectPhy)) {
        const Preparation prep{(step_-prefix)/stride};
        if (a == SelectPhy) {
            r.phyAddress = prep.slot < Preparation::direct && prep.slot % 4 == 1 ? 1 :
                           r.chipMode == 3 ? 2 : 0;
            // Report the upcoming transfer even if the PHY selector fails.
            // Only the cumulative command count and test masks span PHYs.
            r.readPolls = r.writePolls = 0;
            r.readStatus.reset();
            r.writeStatus.reset();
            selectSignal(Preparation{prep.slot+1}.field());
            if (r.mmd) selectMmd(MmdPhase::AddressMode);
        } else if (prep.slot < Preparation::direct || plan.phase(step_) == MmdPhase::AddressMode)
            selectSignal(prep.field());
    }
    if (op == Operation::SignalQualityRead && a == SelectRegister &&
        plan.phase(step_) == MmdPhase::AddressMode)
        selectSignalRead((step_-prefix)/stride/7);
#endif
    if (r.mmd && a == SelectRegister) selectMmd(plan.phase(step_));
#endif
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    if (r.maintenance && a == SelectRegister && step_ >= Plan::first) selectMaintenance(plan.step(step_));
#endif
    detail::CoreRequest request{info.address,info.widthBytes};
    switch (a) {
    case Claim: request.data = 1; break;
    case SelectPhy: request.data = r.phyAddress; break;
    case Clear: request.data = 0; break;
    case SelectRegister: case Repoint: request.data = r.registerNumber; break;
    case Read: request.data = 0x100; break;
    case Stage: request.data = word_; break;
    case Write: request.data = 0x200; break;
    case RestorePhy: request.data = savedPhy_; break;
    case RestoreRegister: request.data = savedRegister_; break;
    case RestoreData: request.data = savedData_; break;
    case Release: request.data = 0; break;
    default: break;
    }

    // Reserve the entire remaining path, including a busy and an idle
    // sample per command, even across a pause before its first poll.
    unsigned reads = (a == PollRead && !r.readPolls) || (a == PollWrite && !r.writePolls) ? 1u : 0u;
    unsigned writes = 0;
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    // Avoid rescanning the signal quality plan on each check. Totals include
    // this field. An early jump to cleanup uses the short ordinary path.
    const bool signalTransfer = r.signal && step_ < plan.cleanupStart();
    const unsigned readCost = effect(a) != W::Unavailable ? 0u :
                              a == PollRead || a == PollWrite ? 2u : 1u;
    if (signalTransfer) {
        reads += signalReads_ - readCost;
        writes = signalWrites_ - unsigned(!readCost);
    } else
#endif
    {
        for (unsigned i = plan.next(step_); i < plan.size(); i = plan.next(i)) {
            const auto later = plan.action(i);
            if (effect(later) != W::Unavailable) ++writes;
            else reads += later == PollRead || later == PollWrite ? 2u : 1u;
        }
    }
    unsigned hostReads = 0;
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    if (op == Operation::PhyPowerCheck) {
        // Reserve the host guards and sleep write, plus the same minimum
        // MDIO read on B (two polls) while checking A.
        hostReads = detail::directMapped(p.pdi) ? 1 : 4;
        if (r.phyAddress != 1) {
            reads += 34;
            writes += 8;
        }
    }
#endif
    detail::CoreReply reply{};
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    if (a == HardwareRead || a == HardwareWrite) {
        r.address = detail::fieldRule(p.device,p.pdi,SystemRegister::HwCfg,0).field.address;
        reply.detail = hardwareDefaults(a == HardwareWrite,reads,writes);
        reply.lastCommand = r.lastCommand;
    } else
#endif
    {
        unsigned hostWrites = hostReads != 0;
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
        reads += laterReads_;
        writes += laterWrites_;
        hostReads += hostReads_;
        hostWrites += hostWrites_;
#endif
        reply = session_->advanceGroup(request,csrPolls_,reads,writes,r.lastCommand,hostWrites,hostReads);
    }
    const auto prior = d.open;
    d = reply.detail;
    d.operation = op;
    d.open.miiClaimUnresolved = prior.miiClaimUnresolved;
    d.open.miiCommandOutstanding = prior.miiCommandOutstanding;
    r.lastCommand = reply.lastCommand;
    if (detail::coreIssued(d)) {
        if (a == Claim) {
            r.claim = CoreEffect::Possible;
            d.open.miiClaimUnresolved = true;
        }
        if (a == Clear) r.portClear = CoreEffect::Possible;
        if (a == Release) r.release = CoreEffect::Possible;
        if (a == Read || a == Write) {
            commandEffect(a == Write,CoreEffect::Possible);
            (a == Read ? r.readPolls : r.writePolls) = 0;
            (a == Read ? r.readStatus : r.writeStatus).reset();
            d.open.miiCommandOutstanding = true;
        }
    }
    if (d.code == Code::Success) {
        if (a == Claim) r.claim = CoreEffect::Completed;
        if (a == Clear) r.portClear = CoreEffect::Completed;
        if (a == Release) r.release = CoreEffect::Completed;
        if (reply.value) observe(static_cast<std::uint16_t>(*reply.value));
    }
    if (d.code == Code::Success) {
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
        if (signalTransfer) {
            signalReads_ -= readCost;
            signalWrites_ -= unsigned(!readCost);
        }
#endif
        step_ = plan.next(step_);
        if (step_ < plan.size() && plan.action(step_) == Clear && outcome_ != Code::Success)
            step_ = plan.next(step_);
        d.code = step_ == plan.size() ? outcome_ : Code::Pending;
        if (d.code == Code::Success && !clearingPorts(op) && op != Operation::SignalQualityRead)
            r.data = word_;
    }
#if defined(LAN925X_MII_INDIRECT)
    if (r.mmd) {
        for (auto phase : {MmdPhase::AddressMode,MmdPhase::Index,MmdPhase::DataMode})
            if (r.mmd->commands[static_cast<unsigned>(phase)] == CoreEffect::Possible)
                d.open.writePossiblyCommitted = true;
    }
#endif
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    if (r.maintenance && d.code == Code::Success) publishMaintenance();
    if (r.maintenance && d.code != Code::Pending && step_ >= plan.cleanupStart() && step_ < plan.size()) {
        // Keep the refusal that started this cleanup as the first failure.
        r.maintenance->releaseFailure = d.code;
        if (outcome_ != Code::Success) d.code = outcome_;
    }
#endif
    if (r.write == CoreEffect::Possible) d.open.writePossiblyCommitted = true;
    if (d.code != Code::Pending) {
        session_->releaseField(d);
        session_->~Session();
        session_ = nullptr;
    }
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    if (r.signal) {
        if (d.code == Code::Success) {
            if (op == Operation::SignalQualityPrepare) owner_.signal_.prepared = true;
            if (op == Operation::SignalQualityCapture)
                owner_.signal_.captured |= r.phyAddress == 1 ? 2u : 1u;
            if (op == Operation::SignalQualityRead) publishSignalRead();
        }
        r.signal->state = owner_.signalQualityState();
    }
#endif
    running_ = false;
    return r;
}

} // namespace lan925x
