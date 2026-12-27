#include <LAN925x/Controller.h>
#include "support/SpiVectors.h"

#include <cstdio>
#include <type_traits>

namespace {
using namespace lan925x;
using namespace fixture;
using C = OperationCode;
using A = AccessState;
using E = EscRegister;
using F = CoreEffect;
using Op = Operation;
constexpr std::int64_t deadline = 100000;
static_assert(!std::is_copy_constructible_v<Controller::AlDl> &&
              !std::is_move_constructible_v<Controller::AlDl>);

unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok && ++failures <= 12) std::fprintf(stderr, "FAIL: %s\n", message);
}

struct Part {
    Device device;
    Map map;
    RateCase rate{};
    bool first() const { return map.part == 0x9252; }
    StartupBoard board(Byte mode) const {
        StartupBoard b{0x5678, mode, 1};
        if (!first()) b.spiConfiguration = 0;
        return b;
    }
};

struct Rig {
    ChipModel chip;
    ParitySetup setup;
    Controller owner;
    explicit Rig(Part p, bool mirror = false, Byte mode = 0, Word hz = 0)
        : chip(p.map),
        setup(chip,p.rate,testSpi(p.device,p.map,hz), p.board(mode)),
        owner(setup.port,setup.spi,setup.board) {
        chip.core[0x141] = mirror ? 0x71 : 0x70;
        chip.core[0xE04] |= mode;
        chip.core[7] = mode >= 2 ? 63 : 31;
        check(owner.consumeAlControl(deadline, 1).detail.code == C::NotReady &&
              owner.writeAlStatus(1, 0, deadline, 1).detail.code == C::NotReady &&
              chip.log.empty(), "closed before validation");
        const auto r = owner.startup(deadline,{1,1,1});
        check(r.detail.code == C::Success && r.validation.deviceEmulation == mirror &&
              r.validation.eepromStatus == (p.first() ? 0 : 64), "same external EEPROM status");
        chip.log.clear();
        chip.bus.sessions = 0;
        if (p.map.pdi == 0x82) chip.hooks.observing = [this] { chip.bus.advance(1); };
    }
};

using Frames = std::vector<Bytes>;
Frames wire(Op op, Part p, Word hz, unsigned polls) {
    const auto read = [&](Byte lo) {
        if (hz <= 30'000'000) return Bytes{3,3,lo,0,0,0,Byte(p.first() ? 0 : 255)};
        return p.first() ? Bytes{11,3,lo,0,0,0,0,0} : Bytes{11,3,lo,4,0,0,0,0,0};
    };
    Frames out;
    const auto field = [&](Bytes launch, Bytes stage = {}) {
        if (p.map.pdi == 0x82) {
            out.push_back(directFrame(256u*launch[4]+launch[3],launch[5],
                                      stage.empty() ? nullptr : stage.data()+3));
            return;
        }
        out.push_back(read(4));
        if (!stage.empty()) out.push_back(stage);
        out.push_back(launch);
        for (unsigned i = 0; i < polls; ++i) out.push_back(read(4));
        if (stage.empty()) out.push_back(read(0));
    };
    if (op == Op::LinkRead) {
        field({2,3,4,7,0,1,192});
        field({2,3,4,16,0,2,192});
        field({2,3,4,18,0,2,192});
        field({2,3,4,0,1,4,192});
        field({2,3,4,16,1,2,192});
    } else if (op == Op::AlControlConsume) {
        field({2,3,4,32,1,2,192});
    } else if (op == Op::StationAliasWrite) {
        field({2,3,4,18,0,2,128}, {2,3,0,0x78,0x56,0,0});
    } else {
        field({2,3,4,65,1,1,192});
        field({2,3,4,52,1,2,128}, {2,3,0,0xCD,0xAB,0,0});
        field({2,3,4,48,1,2,128}, {2,3,0,0x13,0,0,0});
    }
    return out;
}

bool flags(const OpenConditions& o, bool outstanding = false, bool write = false, bool cs = false) {
    return !o.transferNotRetired && !o.fifoEngineActive && !o.bufferPossiblyOpened &&
           !o.eepromClaimUnresolved && !o.eepromCommandOutstanding &&
           !o.miiClaimUnresolved && !o.miiCommandOutstanding &&
           o.csrCommandOutstanding == outstanding && o.writePossiblyCommitted == write &&
           o.busNotReleased == cs;
}

AlDlResult run(Controller& c, Op op, std::uint16_t limit = 1, bool stepped = false,
               std::int64_t until = deadline) {
    Controller::AlDl work(c);
    AlDlResult r{};
    if (op == Op::LinkRead)
        r = stepped ? work.startLink(until,limit) : c.readLink(until,limit);
    if (op == Op::AlControlConsume)
        r = stepped ? work.startConsume(until,limit) : c.consumeAlControl(until,limit);
    if (op == Op::StationAliasWrite)
        r = stepped ? work.startAlias(0x5678,until,limit) : c.writeStationAlias(0x5678,until,limit);
    if (op == Op::AlStatusWrite)
        r = stepped ? work.startStatus(0x13,0xABCD,until,limit) : c.writeAlStatus(0x13,0xABCD,until,limit);
    if (stepped) {
        Word previous{};
        for (;;) {
            check(r.detail.attempts - previous <= 3, "bounded dispatch");
            if (r.detail.code != C::Pending) break;
            previous = r.detail.attempts;
            check(!r.control && !r.link && c.state() == A::Validating &&
                  c.readLink(until,1).detail.code == C::Busy, "no early publication or interleaving");
            r = work.check();
        }
        check(work.check().detail.code == C::InvalidRequest, "no restart after terminal result");
    }
    return r;
}

constexpr Op operations[]{Op::LinkRead, Op::AlControlConsume, Op::StationAliasWrite, Op::AlStatusWrite};

void success(Part p, Word hz, bool stepped, Byte mode) {
    for (auto op : operations) {
        Rig rig(p, false, mode, hz);
        auto& m = rig.chip;
        auto& b = m.core;
        b[0x10] = 0x34; b[0x11] = 0x12; b[0x12] = 0xEF; b[0x13] = 0xBE;
        b[0x220] = 0x40; b[0x221] = 4;
        b[0x138] = 0x15;
        for (unsigned i = 0x100; i < 0x104; ++i) b[i] = 255;
        b[0x110] = 0xDF; b[0x111] = 0xE7; // links 0,2, closed 0,1, communication 0,2
        check(m.requestAl(0xA512), "raw request");
        m.busyReads = 1;
        const auto before = b;
        const auto r = run(rig.owner, op, 2, stepped);
        const auto expected = wire(op,p,hz,2);
        const auto& d = r.detail;
        check(d.operation == op && d.code == C::Success && flags(d.open) &&
              d.attempts == expected.size() && m.log.size() == expected.size() &&
              m.bus.sessions == expected.size() && rig.owner.state() == A::Ready, "exact exchanges");
        std::size_t total{};
        for (std::size_t i = 0; i < expected.size() && i < m.log.size(); ++i) {
            const auto& s = m.log[i];
            total += expected[i].size();
            check(s.requested == expected[i] && s.miso.size() == expected[i].size() &&
                  s.reported.received == expected[i].size() && s.deadline == deadline &&
                  s.released && s.acknowledged == (op == Op::AlControlConsume && i == (p.map.pdi == 0x82 ? 0u : 3u) ? 1 : 0),
                  "wire vector, CS release and acknowledgment");
        }
        check(d.sent == total && d.received == total && b[0x221] == 4 &&
              b[0x220] == (op == Op::AlControlConsume ? 64 : 65), "exact progress and events");
        auto after = before;
        if (op == Op::LinkRead) {
            const auto& l = r.link;
            check(l && l->descriptor == b[7] && l->portCount == (mode >= 2 ? 3 : 2) &&
                  l->stationAddress == 0x1234 && l->stationAlias == 0xBEEF && l->aliasEnabled &&
                  l->dlControl == (p.first() ? 0x010F3F03u : 0x01073F03u) && l->dlStatus == 0x2757 &&
                  l->physicalLink == (mode >= 2 ? 5 : 1) && l->loopClosed == 3 &&
                  l->communication == (mode >= 2 ? 5 : 1), "port masks and station identity");
        } else if (op == Op::AlControlConsume) {
            after[0x220] = 64;
            check(r.control == 0xA512 && r.controlRead == F::Completed, "raw control word");
        } else if (op == Op::StationAliasWrite) {
            after[0x12] = 0x78; after[0x13] = 0x56;
            check(r.aliasWrite == F::Completed, "alias only");
        } else {
            after[0x134] = 0xCD; after[0x135] = 0xAB; after[0x130] = 0x13; after[0x138] = 5;
            check(r.codeWrite == F::Completed && r.statusWrite == F::Completed, "code then status");
        }
        check(b == after, "only named effects");
    }
}

enum class Reply { Valid, Lost, Invalidated };

void race(Part p, Reply reply) {
    Rig rig(p);
    auto& m = rig.chip;
    auto& c = rig.owner;
    m.core[0x221] = 4;
    check(m.requestAl(0xA502) && !m.requestAl(8), "pending request gates next write");
    m.hooks.selected = [&] {
        if (m.log.size() == 3) check(!m.requestAl(8), "still pending before poll");
        if (m.log.size() == 4) check(m.requestAl(8), "next request before DATA");
    };
    if (reply == Reply::Lost) m.fault(4).loseAfter = 0;
    unsigned samples{};
    if (reply == Reply::Invalidated) {
        // Opening sample, four pairs of wire samples and two publications.
        // Change generation after a timely DATA return, before publication.
        m.hooks.observing = [&] { if (++samples == 11) ++m.generation; };
    }
    const auto r = c.consumeAlControl(deadline,1);
    m.hooks.observing = {};
    check(r.controlRead == F::Completed && flags(r.detail.open) && m.log.size() == 4 &&
          m.core[0x220] == 1 && m.core[0x221] == 4 && m.core[0x130] == 1, "new event survives");
    if (reply != Reply::Valid) {
        const bool changed = reply == Reply::Invalidated;
        check(r.detail.code == (changed ? C::Invalidated : C::LengthMismatch) &&
              r.detail.attempt.generationChanged == changed && !r.control &&
              c.state() == (changed ? A::Closed : A::Uncertain) &&
              c.consumeAlControl(deadline,1).detail.code == C::NotReady && m.log.size() == 4,
              "lost read cannot be repeated");
        check(c.startup(deadline,{1,1,1}).detail.code == C::Success, "revalidate after loss");
    } else check(r.control == 0xA502, "first sample remains coherent");
    check(c.readField(E::AlEventRequest,deadline,1).value == 0x401 &&
          c.consumeAlControl(deadline,1).control == 8 && m.core[0x220] == 0 &&
          m.core[0x221] == 4 && m.core[0x130] == 1, "explicit second read with no automatic reply");
}

void ownership(Part p) {
    Rig rig(p,true);
    auto& c = rig.owner;
    auto& m = rig.chip;
    check(m.requestAl(2) && m.requestAl(8) && !m.core[0x220] && m.core[0x130] == 8,
          "device emulation mirrors without mailbox");
    unsigned samples{};
    m.hooks.observing = [&] { ++samples; };
    check(c.writeAlStatus(4,1,deadline,1).detail.code == C::ConfigurationMismatch &&
          m.log.empty() && !samples, "startup emulation blocks both writes before CS");
    const auto r = c.readLink(deadline,1);
    check(r.link && !r.link->aliasEnabled && c.consumeAlControl(deadline,1).control == 8 &&
          c.readField(E::AlStatus,deadline,1).value == 8 &&
          c.writeStationAlias(65535,deadline,1).detail.code == C::Success &&
          c.readField(E::StationAlias,deadline,1).value == 65535 && !m.core[0x134],
          "emulation allows reads and alias");
    m.core[0x141] = 0;
    check(c.startup(deadline,{1,1,1}).detail.code == C::Success, "refresh ownership");
    for (Word state : {1u,2u,3u,4u,8u,17u,18u,19u,20u,24u})
        check(c.writeAlStatus(state,0,deadline,1).detail.code == C::Success &&
              m.core[0x130] == state, "all encodings without transition policy");
    m.core[0x141] = 1;
    const auto guard = c.writeAlStatus(1,7,deadline,1);
    check(guard.detail.code == C::ConfigurationMismatch && guard.detail.attempts == 4 &&
          guard.codeWrite == F::None && guard.statusWrite == F::None && !m.core[0x134] &&
          c.state() == A::Uncertain, "live emulation check before staging");
}

void refusals(Part p) {
    Rig rig(p);
    auto& m = rig.chip;
    auto& c = rig.owner;
    unsigned samples{};
    m.hooks.observing = [&] { ++samples; };
    for (Word bad : {0u,5u,6u,7u,9u,15u,16u,25u,32u,0x10001u,0xFFFFFFFFu})
        check(c.writeAlStatus(bad,0,deadline,1).detail.code == C::InvalidRequest, "invalid state");
    for (auto op : operations)
        check(run(c,op,0).detail.code == C::InvalidRequest, "zero polls");
    check(c.writeAlStatus(1,65536,deadline,1).detail.code == C::InvalidRequest &&
          c.writeStationAlias(65536,deadline,1).detail.code == C::InvalidRequest &&
          c.readField(E::AlControl,deadline,1).detail.code == C::InvalidRequest &&
          !samples && m.log.empty(), "no callbacks for bad requests");
    for (auto op : operations) {
        std::size_t bytes{};
        for (const auto& frame : wire(op,p,40'000'000,1)) bytes += frame.size();
        const auto until = m.bus.nowUs + static_cast<std::int64_t>((bytes + 4) / 5);
        check(run(c,op,1,false,until).detail.code == C::Deadline && m.log.empty(),
              "reserve minimum whole operation at 40 MHz");
    }
    m.core[7] = 63;
    const auto r = c.readLink(deadline,1);
    check(!r.link && r.detail.code == C::ConfigurationMismatch && m.log.size() == 4,
          "descriptor conflicts with straps");
    Rig down(p);
    down.chip.core[0x110] = 0;
    const auto bad = down.owner.readLink(deadline,1);
    check(!bad.link && bad.detail.code == C::NotReady && down.owner.state() != A::Ready,
          "lost PDI readiness discards staged snapshot");
}

void faults(Part p, Op op) {
    const bool direct = p.map.pdi == 0x82;
    const auto expected = wire(op,p,direct ? 12000000 : 40000000,1);
    for (std::size_t n = 1; n <= expected.size(); ++n) {
        for (unsigned fault = 0; fault < 7; ++fault) {
            Rig rig(p);
            auto& m = rig.chip;
            check(m.requestAl(4), "arm event");
            auto& f = m.fault(n);
            if (fault == 0) f.refuse = true;
            if (fault == 1) f.stopAfter = 3;
            if (fault == 2) f.loseAfter = 0;
            if (fault == 3) f.lateAfter = 1;
            if (fault == 4) f.resetAfter = expected[n-1].size();
            if (fault >= 5) f.releaseAfter = 1;
            if (fault == 6) f.report = SpiTransfer{0,0,-12,-6,ClockActivity::Possible};
            const auto r = run(rig.owner,op);
            const auto& d = r.detail;
            constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                                C::Invalidated,C::CleanupError,C::TransferError};
            const ServiceFault point(direct,expected,n,fault);
            const bool outstanding = point.outstanding;
            const bool possible = point.uncertainWrite || (!direct && (n-1)%4 == 1 && fault) ||
                (op == Op::AlStatusWrite && point.index > 1);
            check(d.code == codes[fault] && d.attempts == n && m.log.size() == n &&
                  m.bus.sessions == n - (fault == 0 ? 1u : 0u) && !r.control && !r.link &&
                  flags(d.open,outstanding,possible,fault >= 5) &&
                  d.nativeError == (fault == 6 ? -12 : fault == 0 ? -9 : 0) &&
                  d.cleanupError == (fault >= 5 ? -6 : 0), "fault location, flags and progress");
            const auto read = !direct && n == 4 ? F::Completed : point.effect(0);
            if (op == Op::AlStatusWrite)
                check(r.codeWrite == point.effect(1) && r.statusWrite == point.effect(2),
                      "independent commit progress");
            if (op == Op::StationAliasWrite) check(r.aliasWrite == point.effect(0), "alias progress");
            if (op == Op::AlControlConsume) check(r.controlRead == read, "consume progress");
            if (n == 1 && !fault) {
                check(rig.owner.state() == A::Ready, "refusal before first CS");
                continue;
            }
            check(rig.owner.state() == (fault == 4 ? A::Closed : A::Uncertain) &&
                  run(rig.owner,op).detail.code == C::NotReady && m.log.size() == n, "no replay");
            if (fault >= 5) m.release();
            if (m.busy()) {
                Session completion{};
                m.advanceCsr(completion);
            }
            if (op == Op::AlStatusWrite && point.index == 2 && fault != 4)
                check(m.core[0x134] == 0xCD && m.core[0x135] == 0xAB &&
                      m.core[0x130] == (point.committed(2) ? 0x13 : 1),
                      "code survives second write failure");
            check(rig.owner.startup(m.bus.nowUs + deadline,{2,1,1}).detail.code == C::Success,
                  "restart after bus and engine recovery");
        }
    }
}

void lostLaunch(Part p, Op op, unsigned cmd) {
    // Same unknown progress report. Only a complete compatibility DWORD
    // launches. Finish it independently after the caller has stopped.
    for (unsigned bytes = 0; bytes <= 7; ++bytes) {
        Rig rig(p);
        auto& m = rig.chip;
        check(m.requestAl(2), "arm lost launch");
        auto& f = m.fault(cmd);
        f.stopAfter = bytes;
        f.report = SpiTransfer{0,0,-5,0,ClockActivity::Unknown};
        const auto r = run(rig.owner,op);
        const bool accepted = bytes == 7;
        check(r.detail.code == C::TransferError && r.detail.nativeError == -5 &&
              flags(r.detail.open,true,true) && m.log.size() == cmd && m.busy() == accepted &&
              !r.control && rig.owner.state() == A::Uncertain, "unconfirmed launch");
        Session completion{};
        m.advanceCsr(completion);
        check(completion.completed == accepted, "only complete frames execute");
        if (op == Op::AlControlConsume)
            check(r.controlRead == F::Possible && m.core[0x220] == (accepted ? 0 : 1),
                  "possible lost acknowledgment");
        else if (op == Op::StationAliasWrite)
            check(r.aliasWrite == F::Possible && m.core[0x12] == (accepted ? 0x78 : 0),
                  "possible alias change");
        else if (cmd == 7)
            check(r.codeWrite == F::Possible && r.statusWrite == F::None &&
                  m.core[0x134] == (accepted ? 0xCD : 0) && m.core[0x130] == 1, "possible code only");
        else
            check(r.codeWrite == F::Completed && r.statusWrite == F::Possible &&
                  m.core[0x134] == 0xCD && m.core[0x130] == (accepted ? 0x13 : 1), "possible pair");
    }
}

void bounds(Part p) {
    Rig first(p), second(p);
    {
        Controller::AlDl work(first.owner);
        first.chip.hooks.selected = [&] {
            check(work.check().detail.code == C::Busy &&
                  first.owner.consumeAlControl(deadline,1).detail.code == C::Busy, "callback reentry");
        };
        auto r = work.startStatus(2,1,deadline,1);
        while (r.detail.code == C::Pending && r.detail.attempts < 8) r = work.check();
        check(r.codeWrite == F::Completed && r.statusWrite == F::None &&
              r.detail.code == C::Pending && flags(r.detail.open,false,true) &&
              second.owner.readLink(deadline,1).link.has_value(),
              "yield between writes and independent controller");
    }
    check(first.owner.state() == A::Uncertain && first.chip.log.size() == 8 &&
          first.chip.core[0x130] == 1, "abandonment never sends status");
    for (bool reset : {false,true}) {
        Rig rig(p);
        Controller::AlDl work(rig.owner);
        auto r = work.startStatus(4,0xF123,deadline,1);
        while (r.detail.code == C::Pending && r.detail.attempts < 8) r = work.check();
        if (reset) ++rig.chip.generation;
        else rig.chip.bus.nowUs = deadline;
        r = work.check();
        check(r.detail.code == (reset ? C::Invalidated : C::Deadline) &&
              r.codeWrite == F::Completed && r.statusWrite == F::None &&
              flags(r.detail.open,false,true) && r.target == E::AlStatus &&
              !r.lastCommand && rig.chip.log.size() == 8, "admission failed between writes");
    }
    for (auto op : operations) {
        Rig rig(p);
        rig.chip.elapsed = 0;
        rig.chip.busyReads = 3;
        const auto r = run(rig.owner,op,3,true);
        const bool alias = op == Op::StationAliasWrite;
        check(r.detail.code == C::NotReady && r.detail.attempts == (alias ? 6u : 5u) &&
              flags(r.detail.open,true,alias), "frozen clock bounded by poll count");
    }
}
} // namespace

int main() {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,[](Part q) {
            for (Byte mode = 0; mode < 4; ++mode) success(q,q.rate.hz,true,mode);
        });
        for (Word hz : {10000000u,12000000u})
            for (Byte mode = 0; mode < 4; ++mode)
                for (bool stepped : {false,true}) success(p,hz,stepped,mode);
        for (auto op : operations) faults(p,op);
    }
#endif
    for (Part p : {Part{Device::Lan9252,compat52}, Part{Device::Lan9253,compat53},
                   Part{Device::Lan9254,compat54}}) {
        for (Word hz : {20'000'000u,40'000'000u,80'000'000u})
            for (Byte mode = 0; mode < 4; ++mode)
                if (mode != 1 || !p.first())
                    for (bool stepped : {false,true}) success(p,hz,stepped,mode);
        for (auto reply : {Reply::Valid, Reply::Lost, Reply::Invalidated}) race(p,reply);
        ownership(p);
        refusals(p);
        for (auto op : operations) faults(p,op);
        lostLaunch(p,Op::AlControlConsume,2);
        lostLaunch(p,Op::StationAliasWrite,3);
        lostLaunch(p,Op::AlStatusWrite,7);
        lostLaunch(p,Op::AlStatusWrite,11);
        bounds(p);
    }
    return failures ? 1 : 0;
}
