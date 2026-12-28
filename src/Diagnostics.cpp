#include "ControllerSession.h"
#include "FieldAccess.h"

#include <iterator>
#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using State = DiagnosticState;
using E = EscRegister;
using S = SystemRegister;
using Owner = detail::FieldOwner;
using Byte = std::uint8_t;

constexpr S host[]{S::IdRev, S::IntSts};

struct Field {
    E reg;
    unsigned width;
    Owner reader{Owner::Passive};
    unsigned port{};
    unsigned offset{};
};

// DS00001909A pp.227-230,238-242,250-257,292 / DS00003421B
// pp.297-300,307-311,321-328,363 / DS00003422B pp.318-321,328-332,
// 343-350,385. Keep both Product words. Skip the reserved Vendor half.
constexpr Field core[]{
    {E::PdiControl,1}, {E::DlStatus,2},
    {E::Type,1}, {E::Revision,1}, {E::Build,2},
    {E::FmmuCount,1}, {E::SyncManagerCount,1}, {E::RamSize,1},
    {E::PortDescriptor,1}, {E::Features,2,Owner::Identity},
    {E::ProductId,4,Owner::Identity}, {E::ProductId,4,Owner::Identity,0,4},
    {E::VendorId,4,Owner::Identity},
    {E::AlStatus,2}, {E::AlStatusCode,2},
    {E::EcatEventMask,2,Owner::Events}, {E::EcatEventRequest,2,Owner::Events},
    {E::AlEventMask,4,Owner::Events}, {E::AlEventRequest,4},
    {E::ProcessingErrorCount,1}, {E::PdiErrorCount,1}, {E::PdiErrorCode,1,Owner::Diagnostics},
    {E::RxErrorCount,2,Owner::Diagnostics,0}, {E::ForwardedRxErrorCount,1,Owner::Diagnostics,0},
    {E::LostLinkCount,1,Owner::Diagnostics,0},
    {E::RxErrorCount,2,Owner::Diagnostics,1}, {E::ForwardedRxErrorCount,1,Owner::Diagnostics,1},
    {E::LostLinkCount,1,Owner::Diagnostics,1},
    {E::RxErrorCount,2,Owner::Diagnostics,2}, {E::ForwardedRxErrorCount,1,Owner::Diagnostics,2},
    {E::LostLinkCount,1,Owner::Diagnostics,2},
    {E::DlStatus,2}
};
constexpr unsigned hosts = std::size(host);
static_assert(hosts + std::size(core) == DiagnosticSnapshot{}.samples.size());

DiagnosticResult refused(Code code) noexcept {
    DiagnosticResult r{};
    r.detail.operation = Operation::DiagnosticRead;
    r.detail.code = code;
    return r;
}

// Resolve and check the whole list before any clock or transport callback.
bool prepare(DiagnosticSnapshot& s, const SpiProfile& p, unsigned ports, unsigned& count) noexcept {
    count = 0;
    for (unsigned i = 0; i < hosts; ++i) {
        const auto rule = detail::fieldRule(p.device,p.pdi,host[i],0);
        const auto& f = rule.field;
        if (rule.reader != (host[i] == S::IdRev ? Owner::Passive : Owner::HostIrq) ||
            f.path != RegisterPath::System || f.widthBytes != 4 || f.readEffect != ReadEffect::Observe)
            return false;
        s.samples[i] = {0,f.address,f.path,4,State::Unread};
        ++count;
    }
    for (unsigned i = 0; i < std::size(core); ++i) {
        const auto item = core[i];
        if (item.reg == E::PdiErrorCode && p.device == Device::Lan9252) continue;
        const auto rule = detail::fieldRule(p.device,p.pdi,item.reg,item.port);
        const auto& f = rule.field;
        const bool wide = item.reg == E::ProductId || item.reg == E::VendorId;
        if (rule.reader != item.reader || !detail::corePath(f.path) ||
            f.readEffect != ReadEffect::Observe || f.widthBytes != (wide ? 8u : item.width) ||
            item.offset > f.widthBytes - item.width || f.address > 0x1000u - f.widthBytes ||
            (f.address + item.offset) % item.width) return false;
        auto& sample = s.samples[hosts+i];
        sample.address = static_cast<std::uint16_t>(f.address + item.offset);
        sample.path = f.path;
        sample.widthBytes = static_cast<Byte>(item.width);
        if (item.port >= ports) continue;
        sample.state = State::Unread;
        ++count;
    }
    return true;
}
} // namespace

std::optional<PdiError> decodePdiError(Device device, Byte loadedPdi, Byte raw) noexcept {
    // DS00001909A p.256 / DS00003421B pp.327-328 / DS00003422B pp.349-350.
    if (device != Device::Lan9253 && device != Device::Lan9254) return std::nullopt;
    const bool direct = loadedPdi == 0x82;
    if (loadedPdi == 0x80 || direct) {
        return PdiError{raw, MicrochipError{static_cast<ReadTermination>((raw >> 4) & 3), bool(raw & 8),
                                            direct && (raw & 4), direct && (raw & 2), direct && (raw & 1)}};
    }
    if (loadedPdi == 5) {
        return PdiError{raw, BeckhoffError{Byte(raw >> 6), Byte(raw & 7), bool(raw & 32),
                                           bool(raw & 16), bool(raw & 8)}};
    }
    if (loadedPdi >= 0x90 && loadedPdi <= (device == Device::Lan9253 ? 0x95 : 0x97)) {
        return PdiError{raw, DirectHbiError{bool(raw & 8), bool(raw & 4), bool(raw & 2), bool(raw & 1)}};
    }
    return PdiError{raw};
}

std::optional<PdiError> DiagnosticSnapshot::pdiError() const noexcept {
    std::optional<Byte> pdi;
    for (unsigned i = 0; i < std::size(core); ++i) {
        const auto& sample = samples[hosts+i];
        if (sample.state != State::Observed) continue;
        if (core[i].reg == E::PdiControl) pdi = Byte(sample.raw);
        if (core[i].reg == E::PdiErrorCode && pdi) return decodePdiError(device,*pdi,Byte(sample.raw));
    }
    return std::nullopt;
}

Controller::Diagnostics::~Diagnostics() {
    if (session_) session_->~Session();
}

DiagnosticResult Controller::Diagnostics::startSnapshot(std::int64_t deadline, std::uint16_t polls) noexcept {
    if (session_ || owner_.busy_) return refused(Code::Busy);
    const auto& p = owner_.profile_;
    const auto mode = owner_.board_.chipMode.value_or(255);
    if (!polls || !p.externalEepromDefaults ||
        mode > 3 || (mode == 1 && p.device == Device::Lan9252)) return refused(Code::InvalidRequest);
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    // The full snapshot includes native byte fields, including PDI Control.
    if (const auto* bus = owner_.parallelBinding(); bus && bus->direct() && !bus->supportsCore(0, 1))
        return refused(Code::InvalidRequest);
#endif
    if (owner_.state_ != AccessState::Ready) return refused(Code::NotReady);
    result_ = {};
    auto& snapshot = result_.snapshot;
    snapshot.device = p.device;
    snapshot.generation = owner_.last_.generation;
    if (!prepare(snapshot,p,mode < 2 ? 2 : 3,remaining_)) return refused(Code::InvalidRequest);
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(Diagnostics));
    session_ = ::new (storage_) Session(owner_,deadline);
    session_->beginGroup();
    polls_ = polls;
    return check();
}

DiagnosticResult Controller::Diagnostics::check() noexcept {
    if (running_) return refused(Code::Busy);
    if (!session_) return refused(Code::InvalidRequest);
    running_ = true;
    auto& r = result_;
    auto& d = r.detail;
    auto& samples = r.snapshot.samples;
    auto& sample = samples[r.index];
    const auto& p = owner_.profile_;
    if (r.index < hosts) {
        const auto reg = host[r.index];
        const unsigned laterHost = hosts - r.index - 1;
        const auto coreReads = remaining_ - laterHost - 1;
        session_->reserveGroup(coreReads,0,0,laterHost);
        const auto reply = session_->readCheckedWord(reg);
        d = reply.detail;
        d.phase = OperationPhase::SystemRead;
        if (d.space == RegisterPath::System) session_->system_.publish(d);
        if (d.code == Code::Success) {
            sample.raw = *reply.value;
            sample.state = State::Observed;
            if (reg == S::IdRev) d.code = detail::checkHostSample(p,reg,sample.raw);
        }
    } else {
        const auto item = core[r.index-hosts];
        const auto reply = session_->advanceGroup({sample.address,sample.widthBytes},polls_,
                                                   remaining_-1,0,r.lastCommand);
        d = reply.detail;
        r.lastCommand = reply.lastCommand;
        if (d.code == Code::Success) {
            sample.raw = *reply.value;
            sample.state = State::Observed;
            // Host and Product IDs share the part number, not the revision.
            if (item.reg == E::ProductId && !item.offset && (sample.raw >> 16) != (samples[0].raw >> 16))
                d.code = Code::WrongDevice;
            else if (session_->contradictsBinding(item.reg,sample.raw,item.offset != 0))
                d.code = item.reg == E::DlStatus ? Code::NotReady : Code::ConfigurationMismatch;
        }
    }
    d.operation = Operation::DiagnosticRead;
    if (d.code == Code::Success && --remaining_) {
        do { ++r.index; } while (samples[r.index].state == State::Unavailable);
        d.code = Code::Pending;
    }
    if (d.code != Code::Pending) {
        if (d.code != Code::Success) {
            if (sample.state == State::Unread) sample.state = State::Failed;
            for (auto& previous : samples)
                if (previous.state == State::Observed) previous.state = State::Stale;
        }
        session_->releaseField(d);
        session_->~Session();
        session_ = nullptr;
    }
    running_ = false;
    return r;
}

} // namespace lan925x
