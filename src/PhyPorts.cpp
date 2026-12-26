#include "ControllerSession.h"
#include "FieldAccess.h"

#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using E = EscRegister;
using Owner = detail::FieldOwner;

// DS00001909A pp.254-257,264,267-268 / DS00003421B pp.325-328,335,338-339
// / DS00003422B pp.347-350,357,360-361. Read 030C only once. Bracket
// the optional scan bytes with MI link detection checks.
struct Field {
    E reg;
    unsigned width;
    Owner reader;
    unsigned port{};
};

Field field(unsigned i, unsigned ports) noexcept {
    if (!i) return {E::PortDescriptor,1,Owner::Passive};
    if (i == 1) return {E::ProcessingErrorCount,1,Owner::Passive};
    i -= 2;
    if (i < 3*ports) {
        constexpr E counters[]{E::RxErrorCount,E::ForwardedRxErrorCount,E::LostLinkCount};
        return {counters[i%3],i%3 ? 1u : 2u,Owner::Diagnostics,i/3};
    }
    i -= 3*ports;
    if (!i || i > ports) return {E::MiiControlStatus,2,Owner::Mii};
    return {E::PhyPortStatus,1,Owner::PhyStatus,i-1};
}

PhyPortResult refused(Code code) noexcept {
    PhyPortResult r{};
    r.detail.operation = Operation::PhyPortsRead;
    r.detail.code = code;
    return r;
}
} // namespace

PhyMode phyMode(std::uint16_t special, std::optional<std::uint16_t> indication) noexcept {
    // Integrated PHYs, pp.167,174 / 228,234 / 249,255. AMDIXSTATE
    // controls manual configuration, never the resolved crossover.
    PhyMode m{};
    m.autoDone = (special & 0x1000) != 0;
    switch ((special >> 2) & 3u) {
    case 1:
        m.speed = PhyMode::Speed::Mbps10;
        if (indication) m.reversedPolarity = (*indication & 16) != 0;
        break;
    case 2: m.speed = PhyMode::Speed::Mbps100; break;
    default: return m;
    }
    m.fullDuplex = (special & 16) != 0;
    return m;
}

Controller::PhyPorts::~PhyPorts() {
    if (session_) session_->~Session();
}

PhyPortResult Controller::PhyPorts::startSnapshot(std::int64_t deadline, std::uint16_t polls) noexcept {
    if (session_ || owner_.busy_) return refused(Code::Busy);
    const auto& p = owner_.profile_;
    const auto mode = owner_.board_.chipMode.value_or(255);
    if (!polls || p.pdi != SpiPdi::Compatibility || !p.externalEepromDefaults ||
        mode > 3 || (mode == 1 && p.device == Device::Lan9252)) return refused(Code::InvalidRequest);
    if (owner_.state_ != AccessState::Ready) return refused(Code::NotReady);
    sample_ = {};
    sample_.portCount = mode >= 2 ? 3 : 2;
    for (unsigned i = 0; i < 4u + 4u*sample_.portCount; ++i) {
        const auto f = field(i,sample_.portCount);
        const auto rule = detail::fieldRule(p.device,p.pdi,f.reg,f.port);
        const auto& info = rule.field;
        if (info.path != RegisterPath::EscCsr || info.widthBytes != f.width ||
            info.address % f.width || info.address > 0x1000u-f.width ||
            rule.reader != f.reader || info.readEffect != ReadEffect::Observe)
            return refused(Code::InvalidRequest);
    }
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(PhyPorts));
    session_ = ::new (storage_) Session(owner_,deadline);
    session_->beginGroup();
    result_ = {};
    result_.generation = owner_.last_.generation;
    index_ = 0;
    polls_ = polls;
    return check();
}

PhyPortResult Controller::PhyPorts::check() noexcept {
    if (running_) return refused(Code::Busy);
    if (!session_) return refused(Code::InvalidRequest);
    running_ = true;
    const auto& p = owner_.profile_;
    const auto f = field(index_,sample_.portCount);
    result_.address = detail::fieldRule(p.device,p.pdi,f.reg,f.port).field.address;
    unsigned later = 3u + 4u*sample_.portCount - index_;
    const auto reply = session_->advanceGroup({result_.address,f.width},polls_,later,0,result_.lastCommand);
    result_.lastCommand = reply.lastCommand;
    auto& d = result_.detail;
    d = reply.detail;
    d.operation = Operation::PhyPortsRead;
    if (d.code == Code::Success) {
        const auto v = *reply.value;
        const auto low = static_cast<std::uint8_t>(v);
        auto& port = sample_.ports[f.port];
        switch (f.reg) {
        case E::PortDescriptor:
            if (detail::contradictsStartup(p.device,owner_.board_,f.reg,v))
                d.code = Code::ConfigurationMismatch;
            break;
        case E::ProcessingErrorCount: sample_.processingErrors = low; break;
        case E::RxErrorCount:
            port.invalidFrames = low;
            port.receive = static_cast<std::uint8_t>(v >> 8);
            break;
        case E::ForwardedRxErrorCount: port.forwarded = low; break;
        case E::LostLinkCount: port.lostLink = low; break;
        case E::MiiControlStatus:
            if (v == 0xFFFF) d.code = Code::FloatingBus;
            else if (!later && !(v & 4)) d.code = Code::Invalidated;
            else if (!(v & 4)) later = 0;
            else sample_.linkDetection = true;
            break;
        case E::PhyPortStatus: port.status = low; break;
        default: d.code = Code::InvalidRequest; break;
        }
        if (d.code == Code::Success) {
            if (!later) result_.snapshot = sample_;
            else {
                ++index_;
                d.code = Code::Pending;
            }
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
} // namespace lan925x
