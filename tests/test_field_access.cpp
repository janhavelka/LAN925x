#include <LAN925x/Controller.h>
#include "support/SpiVectors.h"

#include <cstdio>
#include <type_traits>

namespace {
using namespace lan925x;
using namespace fixture;
using S = SystemRegister;
using E = EscRegister;
using P = PhyRegister;
using C = OperationCode;
using A = AccessState;
using R = RegisterPath;
constexpr std::int64_t deadline = 100000;
static_assert(!std::is_copy_constructible_v<Controller::FieldRead> &&
              !std::is_move_constructible_v<Controller::FieldRead>);

unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok) {
        if (failures < 10) std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}

struct Part {
    Device device;
    Map map;
    RateCase rate{};
    LaneCase lanes{};
    bool first() const { return map.part == 0x9252; }
    bool direct() const { return map.pdi == 0x82; }
    Word testClock() const {
        if (!direct()) return 40'000'000;
        return lanes.active() ? 10'000'000 : 12'000'000;
    }
    StartupBoard board() const {
        StartupBoard b{0x5678, 0, 1};
        if (!first()) b.spiConfiguration = 0;
        return b;
    }
};

struct Rig {
    ChipModel chip;
    ParitySetup setup;
    Controller owner;
    explicit Rig(Part p, Word hz = 40'000'000) : chip(p.map),
        setup(chip,p.rate,testSpi(p.device,p.map,hz),
              p.board()),
        owner(setup.bind(chip,p.lanes)) {
        check(owner.readField(E::Type, deadline, 1).detail.code == C::NotReady &&
              chip.log.empty(), "closed before startup");
        check(owner.startup(deadline, {1,1,1}).detail.code == C::Success, "startup");
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
        if (p.lanes.sqi()) check(owner.setSqi(true,deadline).code == C::Success,"enter SQI");
#endif
        chip.log.clear();
        chip.bus.sessions = 0;
    }
};

struct Vector {
    FieldSelector reg;
    unsigned address;
    Byte width;
    Word mask;
    unsigned count = 1, stride = 0;
};

// Independent list of admitted requests. Every other numeric cast must be silent.
std::vector<Vector> vectors(Part p) {
    const bool wide = p.map.part == 0x9254;
    return {
        {S::ByteTest,0x64,4,0xFFFFFFFF}, {S::IdRev,0x50,4,0xFFFFFFFF},
        {S::HwCfg,0x74,4,p.first() ? 0x08000000u : 0x0F80001Fu},
        {E::Type,0,1,255}, {E::Revision,1,1,255}, {E::Build,2,2,65535},
        {E::FmmuCount,4,1,255}, {E::SyncManagerCount,5,1,255}, {E::RamSize,6,1,255},
        {E::PortDescriptor,7,1,255}, {E::StationAlias,0x12,2,65535},
        {E::DlControl,0x100,4,p.first() ? 0x010F3F03u : 0x01073F03u},
        {E::AlStatus,0x130,2,31}, {E::AlStatusCode,0x134,2,65535},
        {E::EscConfiguration,0x141,1,127},
        {E::AsicConfiguration,0x142,2,p.first() ? 0x8080u : 0xC0C0u},
        {E::StationAddress,0x10,2,65535}, {E::WriteRegisterEnable,0x20,1,1},
        {E::WriteRegisterProtection,0x21,1,1}, {E::EscWriteEnable,0x30,1,1},
        {E::EscWriteProtection,0x31,1,1}, {E::EcatReset,0x40,1,3},
        {E::PhysicalReadWriteOffset,0x108,2,65535}, {E::DlStatus,0x110,2,0x3F77},
        {E::PdiControl,0x140,1,255}, {E::AlEventRequest,0x220,4,p.first() ? 0xF7Fu : 0xFF7Fu},
        {E::ProcessingErrorCount,0x30C,1,255}, {E::PdiErrorCount,0x30D,1,255},
        {E::FmmuLogicalStart,0x600,4,0xFFFFFFFF,p.first() ? 3u : 8u,16},
        {E::FmmuLength,0x604,2,65535,p.first() ? 3u : 8u,16},
        {E::FmmuLogicalStartBit,0x606,1,7,p.first() ? 3u : 8u,16},
        {E::FmmuLogicalStopBit,0x607,1,7,p.first() ? 3u : 8u,16},
        {E::FmmuPhysicalStart,0x608,2,65535,p.first() ? 3u : 8u,16},
        {E::FmmuPhysicalStartBit,0x60A,1,7,p.first() ? 3u : 8u,16},
        {E::FmmuType,0x60B,1,3,p.first() ? 3u : 8u,16},
        {E::FmmuActivate,0x60C,1,1,p.first() ? 3u : 8u,16},
        {E::SmPhysicalStart,0x800,2,65535,p.first() ? 4u : 8u,8},
        {E::SmLength,0x802,2,65535,p.first() ? 4u : 8u,8},
        {E::SmControl,0x804,1,127,p.first() ? 4u : 8u,8},
        {E::SmStatus,0x805,1,0xFB,p.first() ? 4u : 8u,8},
        {E::SmPdiControl,0x807,1,3,p.first() ? 4u : 8u,8},
        {E::DigitalOutputData,0xF00,Byte(wide ? 4 : 2),wide ? 0xFFFFFFFFu : 0xFFFFu},
        {E::GeneralPurposeOutput,0xF10,2,65535}, {E::GeneralPurposeInput,0xF18,2,65535}
    };
}

bool flags(const OpenConditions& o, bool outstanding = false, bool write = false, bool cs = false) {
    return !o.transferNotRetired && !o.fifoEngineActive && !o.bufferPossiblyOpened &&
           !o.eepromClaimUnresolved && !o.eepromCommandOutstanding &&
           !o.miiClaimUnresolved && !o.miiCommandOutstanding &&
           o.csrCommandOutstanding == outstanding && o.writePossiblyCommitted == write &&
           o.busNotReleased == cs;
}

void success(Part part, Word hz, bool stepped) {
    const bool direct = part.direct();
    Rig rig(part, hz);
    auto& chip = rig.chip;
    Controller::FieldRead read(rig.owner);
    const auto frame = [&](Byte hi, Byte lo) {
        if (part.lanes.active()) {
            Bytes tx{part.lanes.read,hi,lo};
            if (!part.first()) tx.push_back(4);
            tx.resize(tx.size()+part.lanes.dummy+4);
            return tx;
        }
        if (part.rate.configure) return configuredRead(hi,lo);
        if (direct || hz == 20'000'000) return Bytes{3,hi,lo,0,0,0,Byte(part.first() ? 0 : 255)};
        return part.first() ? Bytes{11,hi,lo,0,0,0,0,0} : Bytes{11,hi,lo,4,0,0,0,0,0};
    };
    chip.busyReads = 1;
    chip.changedManagers = part.first() ? 15 : 255;
    chip.core[0x220] = 0x7F;
    for (auto v : vectors(part)) {
        const bool host = std::holds_alternative<S>(v.reg);
        for (unsigned index = 0; index < v.count; ++index) {
            chip.log.clear();
            chip.bus.sessions = 0;
            const auto address = v.address + v.stride * index;
            Word raw = 0x87654321;
            if (host) {
                if (address == 0x50) raw = (Word{part.map.part} << 16) | 0x1234;
                if (address == 0x74) raw = 0x08000004;
            } else {
                // Preserve startup identity and the loaded PDI on a healthy binding.
                if (address <= 7 || address == 0x140) {
                    raw = chip.core[address];
                    if (v.width == 2) raw |= Word{chip.core[address + 1]} << 8;
                } else if (address == 0x142) raw = 0xE2FF;
                else raw = 0xEDCBA9FF;
                for (unsigned i = 0; i < v.width; ++i)
                    chip.core[address + i] = Byte(raw >> (8 * i));
            }
            const auto before = chip.core;
            auto r = stepped ? read.start(v.reg, deadline, 2, index)
                             : rig.owner.readField(v.reg, deadline, 2, index);
            if (stepped && !host && !direct) {
                for (unsigned attempts : {2u,3u}) {
                    check(r.detail.code == C::Pending && !r.value && r.detail.attempts == attempts &&
                          flags(r.detail.open, true) && chip.log.size() == attempts, "bounded step");
                    r = read.check();
                }
            }
            const auto& d = r.detail;
            const auto cmd = frame(3,4);
            const Bytes launch{part.lanes.write,3,4,Byte(address),Byte(address >> 8),v.width,0xC0};
            std::vector<Bytes> expected;
            if (host) expected = {frame(direct ? 0x30 : 0,Byte(address))};
            else if (direct) {
                expected = {directFrame(address,v.width,nullptr,part.lanes)};
            } else expected = {cmd,launch,cmd,cmd,frame(3,0)};
            const auto bytes = expected.size() == 1 ? expected.front().size() : 4 * cmd.size() + 7;
            check(d.operation == Operation::FieldRead && d.code == C::Success &&
                  r.target && r.target->path == (host ? R::System : direct ? R::EscDirect : R::EscCsr) &&
                  r.target->address == address + (host && direct ? 0x3000u : 0u) && r.target->index == index &&
                  r.target->widthBytes == v.width && r.mask == v.mask && r.value == (raw & v.mask) &&
                  d.sent == bytes && d.received == bytes && d.attempts == expected.size() &&
                  flags(d.open) && chip.core == before && chip.changedManagers == (part.first() ? 15 : 255),
                  "exact target and masked value without acknowledgement");
            check(chip.log.size() == expected.size() && chip.bus.sessions == expected.size() &&
                  rig.owner.state() == A::Ready, "exact exchanges");
            for (std::size_t i = 0; i < expected.size() && i < chip.log.size(); ++i) {
                const auto& s = chip.log[i];
                check(s.requested == expected[i] && s.miso.size() == expected[i].size() &&
                      s.reported.received == expected[i].size() && s.deadline == deadline &&
                      s.released && !s.acknowledged && !s.coreWrite && !s.staged &&
                      s.launched == (i == 1) && s.coreRead == (direct ? !host : i == 3), "wire and effects");
            }
        }
    }
}

void lostBinding(Part p, bool stepped) {
    // No reset notification from the caller. A completed sample can itself
    // contradict the binding. Keep the evidence but close before another CS.
    struct Change { FieldSelector reg; Word sample; };
    const Change changes[]{
        {S::HwCfg,0}, {S::HwCfg,0xFFFFFFFF}, {S::IdRev,0xFFFFFFFF}, {S::ByteTest,0x21436587},
        {S::IdRev,0x92511234}, {S::IdRev,(Word{p.map.part} << 16) | 0x1235},
        {E::PdiControl,p.direct() ? 0x80u : 0x82u}, {E::DlStatus,0x3F76}, {E::Type,0xC1},
        {E::Revision,0}, {E::Build,0x100}, {E::FmmuCount,0},
        {E::SyncManagerCount,0}, {E::RamSize,0},
        {E::PortDescriptor,0x3F}, {E::PortDescriptor,0xFF}
    };
    for (auto change : changes) {
        Rig rig(p,p.testClock());
        auto& chip = rig.chip;
        const unsigned calls = p.direct() || std::holds_alternative<S>(change.reg) ? 1 : 4;
        if (!change.sample && change.reg == FieldSelector{S::HwCfg}) chip.readyLowReads = 2;
        else chip.fault(calls).corruptReply = change.sample;
        Controller::FieldRead read(rig.owner);
        auto r = stepped ? read.start(change.reg, deadline, 1)
                         : rig.owner.readField(change.reg, deadline, 1);
        if (stepped && calls == 4) {
            check(r.detail.code == C::Pending && flags(r.detail.open,true), "launch before change");
            r = read.check();
        }
        const bool floating = change.sample == 0xFFFFFFFF;
        check(r.detail.code == (floating ? C::FloatingBus : C::Success) &&
              (floating ? !r.value : r.value == (change.sample & r.mask)) &&
              r.detail.attempts == calls && flags(r.detail.open) && chip.bus.sessions == calls &&
              rig.owner.state() == (floating ? A::Uncertain : A::Closed),
              "contradictory observation closes binding");
        unsigned samples{};
        chip.hooks.observing = [&] { ++samples; };
        const auto host = rig.owner.readField(S::IdRev, deadline, 1);
        const auto core = read.start(E::Type, deadline, 1);
        check(host.detail.code == C::NotReady && core.detail.code == C::NotReady &&
              rig.owner.writeStationAlias(123,deadline,1).detail.code ==
                  C::NotReady &&
              !samples && chip.log.size() == calls, "no traffic after lost binding");
        chip.hooks.observing = {};
        check(rig.owner.startup(deadline,{2,1,1}).detail.code == C::Success &&
              rig.owner.readField(E::Type, deadline, 1).value == 0xC0, "fresh startup required");
    }
}

void probeAfterStartup(Part p, Word hz) {
    for (bool wake : {false,true}) {
        for (bool low : {false,true}) {
            Rig rig(p,hz);
            auto& chip = rig.chip;
            chip.asleep = wake;
            chip.readyLowReads = low ? 1 : 0;
            const auto probe = rig.owner.probeHost(deadline,2);
            const unsigned calls = 3u + unsigned(wake) + unsigned(low);
            const auto frame = p.lanes.active() ? 7u + unsigned(!p.first()) + p.lanes.dummy :
                               hz <= 30'000'000 ? 7u : p.first() ? 8u : 9u;
            const auto bytes = calls * frame;
            check(probe.matched() && probe.detail.code == C::Success &&
                  probe.value == ((Word{p.map.part} << 16) | 0x1234) &&
                  probe.attempts == calls && probe.detail.sent == bytes &&
                  probe.detail.received == bytes && flags(probe.detail.open) &&
                  chip.log.size() == calls && chip.bus.sessions == calls &&
                  chip.log.front().wake == wake, "host probe still reports the final match");
            if (!wake && !low) {
                check(rig.owner.state() == A::Ready &&
                      rig.owner.readField(E::Type,deadline,1).value == 0xC0,
                      "uninterrupted host match preserves access");
                continue;
            }
            unsigned samples{};
            chip.hooks.observing = [&] { ++samples; };
            const auto core = rig.owner.readField(E::Type,deadline,1);
            Controller::FieldRead read(rig.owner);
            const auto host = read.start(S::IdRev,deadline,1);
            check(core.detail.code == C::NotReady && host.detail.code == C::NotReady &&
                  rig.owner.state() == A::Closed && !samples && chip.log.size() == calls,
                  "recovered host probe cannot preserve the old startup");
            chip.hooks.observing = {};
            check(rig.owner.probeHost(deadline,1).matched() && rig.owner.state() == A::Closed,
                  "later host match alone cannot restore access");
            chip.readyLowReads = 1;
            check(rig.owner.startup(deadline,{2,1,1}).detail.code == C::Success &&
                  rig.owner.readField(E::Type,deadline,1).value == 0xC0,
                  "full validation after polling restores access");
        }
    }
}

void refusals(Part p) {
    Rig rig(p,p.testClock());
    auto& chip = rig.chip;
    unsigned samples{}, pops{};
    chip.hooks.observing = [&] { ++samples; };
    chip.hooks.system = [&](std::uint16_t, std::size_t, bool, Word&) { ++pops; return true; };
    chip.core[0x220] = 0x7F;
    chip.changedManagers = 1;
    chip.core[0x9AE] = 3;
    const auto before = chip.core;
    const auto allowed = vectors(p);
    const auto reject = [&](FieldSelector reg, std::size_t index) {
        for (auto v : allowed) if (v.reg == reg && index < v.count) return;
        const auto r = rig.owner.readField(reg, deadline, 1, index);
        check(r.detail.code == C::InvalidRequest && !r.value && !r.mask && !r.detail.attempts &&
              flags(r.detail.open), "reserved, out of bank or unknown");
    };
    for (unsigned v = 0; v <= 255; ++v) {
        for (std::size_t i = 0; i <= 8; ++i) {
            reject(static_cast<S>(v), i);
            reject(static_cast<E>(v), i);
            reject(static_cast<P>(v), i);
        }
    }
    for (std::size_t i = 9; i <= 128; ++i) reject(E::UserRam, i);
    reject(E::SmStatus, SIZE_MAX);
    Controller direct(chip.port(), {p.device, SpiPdi::Direct, 0x1234, 3, 40'000'000, 80'000'000, true},
                      p.board());
    for (auto v : allowed)
        check(direct.readField(v.reg, deadline, 1).detail.code == C::InvalidRequest,
              "no compatibility reads on direct map");
    check(rig.owner.readField(S::ByteTest, deadline, 0).detail.code == C::InvalidRequest &&
          rig.owner.readField(E::Type, deadline, 0).detail.code == C::InvalidRequest &&
          !samples && !pops && chip.log.empty() && !chip.bus.sessions &&
          chip.core == before && chip.changedManagers == 1, "no time sample, FIFO, AL, SM, latch or MII");
}

void faults(Part p, bool host) {
    const FieldSelector reg = host ? FieldSelector{S::IdRev} : FieldSelector{E::SmStatus};
    const bool direct = p.direct();
    const unsigned n = host || direct ? 1 : 4;
    const auto path = host ? R::System : direct ? R::EscDirect : R::EscCsr;
    const auto target = host ? (direct ? 0x3050u : 0x50u) : 0x805u;
    for (unsigned call = 1; call <= n; ++call) {
        for (unsigned fault = 0; fault <= 7; ++fault) {
            Rig rig(p,p.testClock());
            auto& chip = rig.chip;
            auto& f = chip.fault(call);
            constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                                C::LengthMismatch,C::CleanupError,C::TransferError,C::Invalidated};
            switch (fault) {
            case 0: f.refuse = true; break;
            case 1: f.stopAfter = 2; break;
            case 2: f.loseAfter = 0; break;
            case 3: f.lateAfter = 1; break;
            case 4: f.resetAfter = 1; break;
            case 5: f.releaseAfter = 1; break;
            case 6:
                f.report = SpiTransfer{0,0,-12,-6,ClockActivity::Possible};
                f.releaseAfter = f.lateAfter = 1;
                break;
            case 7:
                if (direct && !host) f.resetAfter = 6u+p.lanes.dummy;
                else if (call == 2 || (direct && !p.lanes.active())) f.resetAfter = 7;
                else f.resetAfter = (p.first() ? 7u : 8u)+p.lanes.dummy;
                break;
            }
            const auto r = rig.owner.readField(reg, deadline, 1);
            const auto& d = r.detail;
            const bool launch = call == 2 && fault != 0;
            const bool cs = fault == 5 || fault == 6;
            const bool reset = fault == 4 || fault == 7;
            const auto state = reset ? A::Closed :
                (call == 1 && !fault ? A::Ready : A::Uncertain);
            using Phase = OperationPhase;
            constexpr Phase steps[]{Phase::CsrIdle,Phase::CsrLaunch,Phase::CsrWait,Phase::CsrData};
            // Idle sees the last completed startup read. Only a successful
            // completion poll can replace it with the SM status command.
            check(d.phase == (host ? Phase::SystemRead : direct ? Phase::DirectRead : steps[call - 1]) &&
                  d.space == (direct ? path : R::System) &&
                  d.offset == (direct || host ? target : call == 4 ? 0x300 : 0x304) &&
                  r.target && r.target->path == path && r.target->address == target &&
                  (call == 1 ? !r.lastCommand :
                      r.lastCommand == (call == 4 ? 0x40010805u : 0x40020E04u)),
                  "physical failure, logical target and last reliable CMD");
            check(!r.value && d.code == codes[fault] && d.attempts == call &&
                  d.attempt.generationChanged == reset &&
                  d.attempt.lateReturn() == (fault == 3 || fault == 6) &&
                  d.cleanupError == (cs ? -6 : 0) && d.nativeError == (fault == 6 ? -12 : fault ? 0 : -9) &&
                  flags(d.open, launch || call == 3, launch, cs) && chip.log.size() == call &&
                  chip.bus.sessions == call - (fault == 0) && rig.owner.state() == state,
                  "fault disposition, no retry and all obligations");
            if (call == 2 && fault == 2)
                check(chip.log.back().launched && chip.busy(), "lost accepted launch");
        }
    }
}

void pendingCsr(Part p) {
    Rig one(p), two(p);
    auto& c = one.owner;
    auto& chip = one.chip;
    {
        Controller::FieldRead read(c);
        chip.hooks.selected = [&] {
            check(read.check().detail.code == C::Busy &&
                  c.readField(S::ByteTest, deadline, 1).detail.code == C::Busy &&
                  !c.invalidate(), "no reentry");
        };
        check(read.start(E::Type, deadline, 1).detail.code == C::Pending &&
              read.start(S::IdRev, deadline, 1).detail.code == C::Busy &&
              c.startup(deadline, {1,1,1}).detail.code == C::Busy && chip.log.size() == 2 &&
              two.owner.readField(E::Type, deadline, 1).value == 0xC0, "exclusive pending controller");
        chip.hooks.selected = {};
    }
    check(c.state() == A::Uncertain && chip.busy(), "abandonment");
    two.chip.busyReads = 2;
    const auto r = two.owner.readField(E::Type, deadline, 2);
    check(r.detail.code == C::NotReady && flags(r.detail.open,true) && !r.value &&
          r.detail.attempts == 4 && two.owner.state() == A::Uncertain, "poll limit");
}

void lifetime(Part p) {
    if (!p.direct()) pendingCsr(p);
    for (bool host : {false,true}) {
        const auto reg = host ? FieldSelector{S::IdRev} : FieldSelector{E::Type};
        Rig entry(p,p.testClock());
        const auto expired = entry.owner.readField(reg, entry.chip.bus.nowUs, 1);
        check(expired.detail.code == C::Deadline && !expired.value && entry.chip.log.empty() &&
              entry.owner.state() == A::Ready, "unstarted expiry preserves readiness");
        ++entry.chip.generation;
        const auto stale = entry.owner.readField(reg, deadline, 1);
        check(stale.detail.code == C::Invalidated && !stale.value && entry.chip.log.empty() &&
              entry.owner.state() == A::Closed, "stale generation before CS");
        Rig final(p,p.testClock());
        unsigned samples{};
        final.chip.hooks.observing = [&] {
            if (++samples == (host || p.direct() ? 4u : 11u)) ++final.chip.generation;
        };
        const auto end = final.owner.readField(reg, deadline, 1);
        check(!end.value && end.detail.code == C::Invalidated && flags(end.detail.open) &&
              final.owner.state() == A::Closed, "generation at final publication");
    }
}
} // namespace

int main() {
    const auto laneAccess = [](Part q) {
        for (bool stepped : {false,true}) {
            success(q,q.testClock(),stepped);
            lostBinding(q,stepped);
        }
        probeAfterStartup(q,q.testClock());
        refusals(q);
        faults(q,true);
        faults(q,false);
        lifetime(q);
    };
    for (Part p : {Part{Device::Lan9252,compat52}, Part{Device::Lan9253,compat53},
                   Part{Device::Lan9254,compat54}}) {
        for (bool stepped : {false,true}) {
            success(p, 20'000'000, stepped);
            success(p, 40'000'000, stepped);
            lostBinding(p, stepped);
        }
        eachLane(p,laneAccess);
        probeAfterStartup(p, 20'000'000);
        probeAfterStartup(p, 40'000'000);
        refusals(p);
        faults(p, true);
        faults(p, false);
        lifetime(p);
    }
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (Part p : {Part{Device::Lan9253,direct53}, Part{Device::Lan9254,direct54}}) {
        eachLane(p,laneAccess);
        eachRate(p,[](Part q) {
            for (bool stepped : {false,true}) success(q,q.rate.hz,stepped);
        });
        for (bool stepped : {false,true}) {
            success(p, 10'000'000, stepped);
            success(p, 12'000'000, stepped);
            lostBinding(p, stepped);
        }
        probeAfterStartup(p, 12'000'000);
        faults(p, true);
        faults(p, false);
        refusals(p);
    }
#endif
    return failures ? 1 : 0;
}
