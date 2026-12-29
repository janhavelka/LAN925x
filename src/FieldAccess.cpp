#include "FieldAccess.h"
#include "ControllerSession.h"

#include <new>

namespace lan925x {
namespace detail {
namespace {
using O = FieldOwner;
using S = SystemRegister;
using E = EscRegister;
using P = PhyRegister;

struct Assignment {
    O owner;
    std::uint32_t passiveMask{};
};

// Every selector needs an explicit assignment. A zero mask keeps the
// whole field with its named operation, even for an observing read.
Assignment assign(Device device, S reg) noexcept {
    switch (reg) {
    case S::ByteTest:
    case S::IdRev: return {O::Identity, 0xFFFFFFFFu};
    case S::HwCfg: return {O::HardwareConfig, device == Device::Lan9252 ? 0x08000000u : 0x0F80001Fu};
    case S::ResetCtl: return {O::Reset};
    case S::PmtCtrl: return {O::Power};
    case S::IrqCfg:
    case S::IntSts:
    case S::IntEn: return {O::HostIrq};
    case S::FreeRun:
    case S::GptCfg:
    case S::GptCnt: return {O::Timer};
    case S::CsrCmd:
    case S::CsrData: return {O::Csr};
    case S::PramReadAddrLen:
    case S::PramReadCmd:
    case S::PramWriteAddrLen:
    case S::PramWriteCmd: return {O::PramEngine};
    case S::PramReadData: return {O::FifoRead};
    case S::PramWriteData: return {O::FifoWrite};
    }
    return {O::Unclassified};
}

Assignment assign(Device device, E reg) noexcept {
    switch (reg) {
    case E::PdiControl: return {O::Configuration, 0xFF};
    case E::PdiConfiguration:
    case E::ExtendedPdiConfiguration:
    case E::SyncLatchConfiguration: return {O::Configuration};
    // DS00001909A p. 244, DS00003421B p. 313, DS00003422B p. 334.
    case E::AsicConfiguration: return {O::Configuration, device == Device::Lan9252 ? 0x8080u : 0xC0C0u};
    case E::EscConfiguration: return {O::Configuration, 0x7F};
    case E::Type:
    case E::Revision:
    case E::FmmuCount:
    case E::SyncManagerCount:
    case E::RamSize: return {O::Identity, 0xFF};
    case E::Build: return {O::Identity, 0xFFFF};
    case E::ProductId:
    case E::VendorId:
    case E::Features: return {O::Identity};
    case E::PortDescriptor: return {O::Identity, 0xFF};
    case E::WriteRegisterEnable:
    case E::WriteRegisterProtection:
    case E::EscWriteEnable:
    case E::EscWriteProtection: return {O::Configuration, 1};
    case E::EcatReset: return {O::Reset, 3};
    case E::PdiReset: return {O::Reset};
    case E::PhysicalReadWriteOffset:
    case E::StationAddress:
    case E::StationAlias: return {O::Link, 0xFFFF};
    // DL Control bit 19 is EBUS Low Jitter on 52 and reserved on 53/54.
    case E::DlControl: return {O::Link, device == Device::Lan9252 ? 0x010F3F03u : 0x01073F03u};
    case E::DlStatus: return {O::Link, 0x3F77};
    case E::AlControl: return {O::AlControl};
    case E::AlStatus: return {O::AlStatus, 0x1F};
    case E::AlStatusCode: return {O::AlStatus, 0xFFFF};
    case E::RunLedOverride:
    case E::ErrLedOverride: return {O::Pins};
    case E::DigitalOutputData: return {O::Pins, device == Device::Lan9254 ? 0xFFFFFFFFu : 0xFFFFu};
    case E::GeneralPurposeOutput:
    case E::GeneralPurposeInput: return {O::Pins, 0xFFFF};
    case E::AlEventRequest: return {O::Events, device == Device::Lan9252 ? 0x0F7Fu : 0xFF7Fu};
    case E::AlEventMask:
    case E::EcatEventRequest:
    case E::EcatEventMask: return {O::Events};
    case E::PdiErrorCount:
    case E::ProcessingErrorCount: return {O::Diagnostics, 0xFF};
    case E::PdiErrorCode:
    case E::RxErrorCount:
    case E::ForwardedRxErrorCount:
    case E::LostLinkCount: return {O::Diagnostics};
    case E::WatchdogDivider:
    case E::PdiWatchdogTime:
    case E::PdiWatchdogCount:
    case E::ProcessWatchdogTime:
    case E::ProcessWatchdogCount:
    case E::ProcessWatchdogStatus: return {O::Watchdog};
    case E::EepromConfiguration:
    case E::EepromPdiAccess:
    case E::EepromControlStatus:
    case E::EepromAddress:
    case E::EepromData: return {O::Eeprom};
    case E::MiiControlStatus:
    case E::MiiEcatAccess:
    case E::MiiPdiAccess:
    case E::MiiPhyAddress:
    case E::MiiRegisterAddress:
    case E::MiiData: return {O::Mii};
    case E::PhyPortStatus: return {O::PhyStatus};
    case E::SmStatus: return {O::Mapping, 0xFB};
    case E::SmActivate: return {O::SmActivation};
    case E::SmPdiControl: return {O::SmControl, 3};
    case E::FmmuLogicalStart: return {O::Mapping, 0xFFFFFFFFu};
    case E::SmControl: return {O::Mapping, 0x7F};
    case E::SmPhysicalStart:
    case E::SmLength:
    case E::FmmuLength:
    case E::FmmuPhysicalStart: return {O::Mapping, 0xFFFF};
    case E::FmmuLogicalStartBit:
    case E::FmmuLogicalStopBit:
    case E::FmmuPhysicalStartBit: return {O::Mapping, 7};
    case E::FmmuType: return {O::Mapping, 3};
    case E::FmmuActivate: return {O::Mapping, 1};
    case E::DcSystemTime:
    case E::DcReceiveTime:
    case E::DcProcessingTime:
    case E::DcTimeDifference:
    case E::DcSpeedDifference:
    case E::DcEcatBufferChangeTime:
    case E::DcPdiBufferStartTime:
    case E::DcPdiBufferChangeTime: return {O::ClockSample};
    case E::DcTimeOffset:
    case E::DcTimeDelay:
    case E::DcSpeedStart:
    case E::DcTimeFilter:
    case E::DcSpeedFilter: return {O::ClockControl};
    case E::DcCyclicControl:
    case E::DcActivation:
    case E::DcActivationStatus:
    case E::DcPulseLength:
    case E::DcSyncStatus:
    case E::DcStartTime:
    case E::DcNextSync1:
    case E::DcCycleTime: return {O::Sync};
    case E::DcLatchControl:
    case E::DcLatchStatus:
    case E::DcLatchRisingTime:
    case E::DcLatchFallingTime: return {O::Latch};
    case E::UserRam: return {O::UserRam};
    }
    return {O::Unclassified};
}

Assignment assign(Device, P reg) noexcept {
    switch (reg) {
    case P::BasicControl:
    case P::Advertisement: return {O::PhyConfig};
    case P::BasicStatus:
    case P::IdMsb:
    case P::IdLsb:
    case P::PartnerAbility:
    case P::SymbolErrorCount:
    case P::InterruptSource:
    case P::InterruptMask:
    case P::SpecialStatus: return {O::PhyStatus};
    }
    return {O::Unclassified};
}
} // namespace

FieldRule fieldRule(Device device, SpiPdi pdi, FieldSelector reg, std::size_t index) noexcept {
    return std::visit([&](auto selector) -> FieldRule {
        const auto info = registerInfo(device, pdi, selector, index);
        if (!info) return {};
        const auto a = assign(device, selector);
        FieldRule rule{*info};
        if (info->readEffect != ReadEffect::Unavailable) rule.reader = a.owner;
        if (info->writeEffect != WriteEffect::Unavailable) rule.writer = a.owner;
        // PHY31 only describes a fixed reserved write pattern. The functional
        // fields are RO. The DC time write on 53/54 is a separate operation.
        if (reg == FieldSelector{P::SpecialStatus}) rule.writer = O::Unavailable;
        if (reg == FieldSelector{E::DcSystemTime} && device != Device::Lan9252)
            rule.writer = O::ClockControl;
        bool supported = pdi == SpiPdi::Compatibility;
        supported |= beckhoff(pdi);
#if (defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI) || \
    (defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS)
        supported |= pdi == SpiPdi::Direct;
#elif defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
        // The metadata still describes 82h. Only 05h can use the
        // shared core path in this build.
        if (pdi == SpiPdi::Direct && info->path == RegisterPath::EscDirect)
            rule.field.path = RegisterPath::Invalid;
#endif
        if (a.passiveMask && supported && info->readEffect == ReadEffect::Observe) {
            rule.reader = O::Passive;
            rule.passiveMask = a.passiveMask;
        }
        return rule;
    }, reg);
}

bool FieldRule::permits(FieldOwner operation, Direction direction, RegisterPath route,
                        std::size_t width, std::uint32_t mask) const noexcept {
    if (operation == O::UserRam) {
        const auto full = csrMask(width);
        if (!full || !mask || (mask & ~full) || !corePath(route) ||
            field.path != route || field.widthBytes != 1 || field.index > 128u - width ||
            field.address != 0xF80u + field.index || field.address % width ||
            reader != operation || field.readEffect != ReadEffect::Observe) return false;
        if (direction == Direction::Read) return mask == full;
        return direction == Direction::Write && writer == operation &&
               field.writeEffect == WriteEffect::Fields;
    }
    return direction == Direction::Read && operation == O::Passive && reader == operation &&
           field.readEffect == ReadEffect::Observe && route == field.path &&
           ((route == RegisterPath::System && width == 4) ||
            ((route == RegisterPath::EscCsr || route == RegisterPath::EscDirect) && csrMask(width))) &&
           width == field.widthBytes && mask && mask == passiveMask &&
           (width == 4 || mask < (std::uint32_t{1} << (8 * width)));
}
} // namespace detail

namespace {
using Code = OperationCode;

FieldResult outcome(Code code, Operation op = Operation::FieldRead) noexcept {
    FieldResult result{};
    result.detail.operation = op;
    result.detail.code = code;
    return result;
}

FieldResult coreResult(const detail::CoreReply& reply, RegisterInfo target, std::uint32_t mask) noexcept {
    FieldResult result{reply.detail, target, reply.value, mask, reply.lastCommand};
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    result.beckhoffEvents = reply.beckhoffEvents;
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    result.earlyAlEvents = reply.earlyAlEvents;
    result.earlyStatus = reply.earlyStatus;
#endif
    return result;
}
} // namespace

detail::SystemReply Controller::Session::readSystem(SystemRegister reg) noexcept {
    owner_.busy_ = active_ = true;
    system_.resume(owner_.last_);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (owner_.profile_.pdi == SpiPdi::Direct)
        system_.sampleInterrupts((owner_.board_.spiConfiguration.value_or(0) & 4) != 0);
#endif
    auto reply = system_.read(reg);
    auto& d = reply.detail;
    d.phase = OperationPhase::SystemRead;
    if (d.space == RegisterPath::System) system_.publish(d);
    if (d.code == Code::Success) {
        // Check before masking. All ones on HW_CFG would look ready.
        const auto status = detail::checkHostSample(owner_.profile_, reg, *reply.value);
        if (status == Code::FloatingBus) {
            d.code = status;
            reply.value.reset();
        } else if (status != Code::Success) {
            owner_.state_ = AccessState::Closed;
        }
    }
    releaseField(d);
    return reply;
}

Controller::FieldRead::~FieldRead() {
    if (session_) session_->~Session();
}

FieldResult Controller::FieldRead::start(FieldSelector reg, std::int64_t deadlineUs,
                                        std::uint16_t polls, std::size_t index) noexcept {
    if (running_ || session_ || owner_.busy_) return outcome(Code::Busy);
    const auto& profile = owner_.profile_;
    const auto rule = detail::fieldRule(profile.device, profile.pdi, reg, index);
    const auto* host = std::get_if<SystemRegister>(&reg);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (profile.pdi == SpiPdi::Direct &&
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
        !owner_.parallelBinding() &&
#endif
        StartupRecipe(profile, owner_.board_, 1).result().status != StartupStatus::Pending)
        return outcome(Code::InvalidRequest);
#endif
    const auto route = host ? RegisterPath::System : rule.field.path;
    if (!polls || !rule.permits(detail::FieldOwner::Passive, detail::Direction::Read,
                                route, rule.field.widthBytes, rule.passiveMask))
        return outcome(Code::InvalidRequest);
    if (owner_.state_ != AccessState::Ready) return outcome(Code::NotReady);

    running_ = true;
    target_ = rule.field;
    mask_ = rule.passiveMask;
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(FieldRead));
    session_ = ::new (storage_) Session(owner_, deadlineUs);
    if (host) {
        const auto reply = session_->readSystem(*host);
        FieldResult result{reply.detail, target_, reply.value, mask_};
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
        if (reply.detail.code == Code::Success) result.beckhoffEvents = reply.beckhoffEvents;
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
        if (reply.detail.code == Code::Success) result.earlyAlEvents = reply.addressSample;
#endif
        return finishStep(result);
    }
    core_ = std::get<EscRegister>(reg);
    const auto reply = session_->startCore({target_.address, target_.widthBytes}, polls);
    return finishStep(coreResult(reply, target_, mask_));
}

FieldResult Controller::FieldRead::check() noexcept {
    if (running_) return outcome(Code::Busy);
    if (!session_) return outcome(Code::InvalidRequest);
    running_ = true;
    const auto reply = session_->checkCore();
    return finishStep(coreResult(reply, target_, mask_));
}

FieldResult Controller::FieldRead::finishStep(FieldResult result) noexcept {
    result.detail.operation = Operation::FieldRead;
    if (result.detail.code != Code::Success) result.value.reset();
    else {
        if (target_.path != RegisterPath::System &&
            session_->contradictsBinding(core_, *result.value, false))
            owner_.state_ = AccessState::Closed;
        *result.value &= mask_;
    }
    if (result.detail.code != Code::Pending) {
        session_->~Session();
        session_ = nullptr;
    }
    running_ = false;
    return result;
}

FieldResult Controller::readField(FieldSelector reg, std::int64_t deadlineUs,
                                  std::uint16_t polls, std::size_t index) noexcept {
    FieldRead operation(*this);
    auto result = operation.start(reg, deadlineUs, polls, index);
    while (result.detail.code == Code::Pending) result = operation.check();
    return result;
}

Controller::UserRam::~UserRam() {
    if (session_) session_->~Session();
}

FieldResult Controller::UserRam::startRead(std::size_t index, std::size_t width,
                                          std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    return start(index, width, std::nullopt, deadlineUs, polls, std::nullopt);
}

FieldResult Controller::UserRam::startWrite(std::size_t index, std::size_t width, std::uint32_t value,
                                           std::int64_t deadlineUs, std::uint16_t polls,
                                           std::optional<std::uint32_t> mask) noexcept {
    return start(index, width, value, deadlineUs, polls, mask);
}

FieldResult Controller::UserRam::start(std::size_t index, std::size_t width,
                                      std::optional<std::uint32_t> value, std::int64_t deadlineUs,
                                      std::uint16_t polls, std::optional<std::uint32_t> mask) noexcept {
    const auto op = value ? Operation::UserRamWrite : Operation::UserRamRead;
    if (running_ || session_ || owner_.busy_) return outcome(Code::Busy, op);
    const auto& profile = owner_.profile_;
    const auto rule = detail::fieldRule(profile.device, profile.pdi, EscRegister::UserRam, index);
    const auto direction = value ? detail::Direction::Write : detail::Direction::Read;
    const auto bits = mask.value_or(detail::csrMask(width));
    if (!polls || (value && (*value & ~bits)) ||
        !rule.permits(detail::FieldOwner::UserRam, direction, rule.field.path, width, bits))
        return outcome(Code::InvalidRequest, op);
    if (owner_.state_ != AccessState::Ready) return outcome(Code::NotReady, op);

    running_ = true;
    operation_ = op;
    target_ = rule.field;
    target_.widthBytes = static_cast<std::uint8_t>(width);
    mask_ = bits;
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(UserRam));
    session_ = ::new (storage_) Session(owner_, deadlineUs);
    const auto r = session_->startCore({target_.address, target_.widthBytes, value},
                                        polls, value ? bits : 0);
    return finishStep(coreResult(r, target_, mask_));
}

FieldResult Controller::UserRam::check() noexcept {
    if (running_) return outcome(Code::Busy, operation_);
    if (!session_) return outcome(Code::InvalidRequest, operation_);
    running_ = true;
    const auto r = session_->checkCore();
    return finishStep(coreResult(r, target_, mask_));
}

FieldResult Controller::UserRam::finishStep(FieldResult result) noexcept {
    result.detail.operation = operation_;
    if (result.detail.code != Code::Pending) {
        session_->~Session();
        session_ = nullptr;
    }
    running_ = false;
    return result;
}

FieldResult Controller::readUserRam(std::size_t index, std::size_t width, std::int64_t deadlineUs,
                                    std::uint16_t polls) noexcept {
    UserRam operation(*this);
    auto result = operation.startRead(index, width, deadlineUs, polls);
    while (result.detail.code == Code::Pending) result = operation.check();
    return result;
}

FieldResult Controller::writeUserRam(std::size_t index, std::size_t width, std::uint32_t value,
                                     std::int64_t deadlineUs, std::uint16_t polls,
                                     std::optional<std::uint32_t> mask) noexcept {
    UserRam operation(*this);
    auto result = operation.startWrite(index, width, value, deadlineUs, polls, mask);
    while (result.detail.code == Code::Pending) result = operation.check();
    return result;
}

} // namespace lan925x
