#include <LAN925x/Controller.h>
#include "support/SpiVectors.h"
#include "support/IrqModel.h"

#include <cstdio>
#include <type_traits>

namespace {
using namespace lan925x;
using namespace fixture;
using C = OperationCode;
using A = AccessState;
using Op = Operation;
using Pass = Controller::EventPass;
using Registers = Controller::EventRegisters;
using Effect = CoreEffect;
constexpr std::int64_t deadline = 100000;
constexpr Word resetMask = 0x00FFFF0F;
constexpr Word replacement = 0x81324567;
static_assert(!std::is_move_constructible_v<Pass> && !std::is_copy_constructible_v<Registers>);

unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok && ++failures <= 15) std::fprintf(stderr, "FAIL: %s\n", message);
}

struct Part {
    Device device;
    Map map;
    RateCase rate{};
    bool first() const { return map.part == 0x9252; }
    unsigned count() const { return first() ? 4u : 8u; }
};

struct Rig {
    IrqModel chip;
    ParitySetup setup;
    Controller owner;
    Registers regs{owner};
    Pass pass{owner};
    explicit Rig(Part p, Word hz = 0) : chip(p.map),
        setup(chip,p.rate,testSpi(p.device,p.map,hz),
              p.first() ? StartupBoard{0x5678,0,1} : StartupBoard{0x5678,0,1,0}),
        owner(setup.port,setup.spi,setup.board) {
        chip.elapsed = 0;
        check(regs.startPoll(deadline,1).detail.code == C::NotReady &&
              regs.startMask(1,deadline,1).detail.code == C::NotReady && chip.log.empty(), "closed");
        check(owner.startup(deadline,{1,1,1}).detail.code == C::Success, "startup");
        chip.log.clear();
        chip.bus.sessions = 0;
        if (p.map.pdi == 0x82) chip.hooks.observing = [this] { chip.bus.advance(1); };
    }

    OperationResult finish(OperationResult d) {
        for (unsigned n = 0; d.code == C::Pending && n < 64; ++n) {
            const auto prior = chip.log.size();
            check(owner.state() == A::Validating && owner.readIrq(deadline).detail.code == C::Busy,
                  "exclusive through Pending");
            d = pass.check();
            check(chip.log.size() <= prior + 3, "bounded step");
        }
        check(d.code != C::Pending, "bounded pass");
        return d;
    }

    EventRegisterResult finish(EventRegisterResult r) {
        for (unsigned n = 0; r.detail.code == C::Pending && n < 16; ++n) {
            check(!r.al && !r.network && !r.readback && owner.state() == A::Validating &&
                  regs.startNetwork(deadline,1).detail.code == C::Busy, "no early sample or overlap");
            const auto prior = r.detail.attempts;
            r = regs.check();
            check(r.detail.attempts - prior <= 3, "bounded register step");
        }
        check(r.detail.code != C::Pending, "bounded register pair");
        return r;
    }

    EventRegisterResult run(Op op, std::uint16_t limit = 1) {
        if (op == Op::EcatEventRead) return finish(regs.startNetwork(deadline,limit));
        if (op == Op::AlEventRead) return finish(regs.startPoll(deadline,limit));
        return finish(regs.startMask(replacement,deadline,limit));
    }
};

bool flags(const OpenConditions& o, bool outstanding = false, bool write = false, bool cs = false) {
    return !o.transferNotRetired && !o.fifoEngineActive && !o.bufferPossiblyOpened &&
           o.csrCommandOutstanding == outstanding && o.writePossiblyCommitted == write &&
           o.busNotReleased == cs;
}

using Frames = std::vector<Bytes>;
Frames wire(Part p, Op op, Word hz, unsigned polls) {
    const auto read = [&](Byte lo) {
        if (hz <= 30000000) return Bytes{3,3,lo,0,0,0,Byte(p.first() ? 0 : 255)};
        return p.first() ? Bytes{11,3,lo,0,0,0,0,0} : Bytes{11,3,lo,4,0,0,0,0,0};
    };
    Frames out;
    const auto field = [&](Byte lo, Byte hi, Byte width, bool write = false) {
        if (p.map.pdi == 0x82) {
            constexpr Byte data[]{0x67,0x45,0x32,0x81};
            out.push_back(directFrame(256u*hi+lo,width,write ? data : nullptr));
            return;
        }
        out.push_back(read(4));
        if (write) out.push_back({2,3,0,0x67,0x45,0x32,0x81});
        out.push_back({2,3,4,lo,hi,width,Byte(write ? 128 : 192)});
        for (unsigned i = 0; i < polls; ++i) out.push_back(read(4));
        if (!write) out.push_back(read(0));
    };
    if (op == Op::EcatEventRead) {
        field(0,2,2);
        field(16,2,2);
    } else if (op == Op::ActivationConsume) {
        for (unsigned i = 0; i < p.count(); ++i) field(Byte(6+8*i),8,1);
    } else {
        field(4,2,4,op == Op::AlEventMaskWrite);
        field(op == Op::AlEventMaskWrite ? 4 : 32,2,4);
    }
    return out;
}

void transcript(const IrqModel& chip, const Frames& expected, const OperationResult& d) {
    check(d.code == C::Success && d.attempts == expected.size() && flags(d.open) &&
          chip.bus.sessions == expected.size() && chip.log.size() == expected.size(), "CS count");
    std::size_t n{}, bytes{};
    for (const auto& frame : expected) {
        if (n >= chip.log.size()) break;
        const auto& s = chip.log[n++];
        bytes += frame.size();
        check(s.requested == frame && s.miso.size() == frame.size() && s.clocked == frame.size() &&
              s.reported.received == frame.size() && s.released && s.deadline == deadline &&
              s.error == Error::None, "exact frame and RX");
    }
    check(d.sent == bytes && d.received == bytes, "aggregate bytes");
}

void registers(Part p, Op op, Word hz) {
    Rig rig(p,hz);
    auto& m = rig.chip;
    m.core[0x200] = 0x55;
    m.core[0x201] = 0xAA;
    m.core[0x210] = 0x81;
    m.core[0x211] = 7;
    m.core[0x220] = m.core[0x221] = 0xFF;
    m.core[0x222] = 0x53;
    m.core[0x223] = 0x81;
    auto expected = m.core;
    m.busyReads = 1;
    const auto r = rig.run(op,2);
    transcript(m,wire(p,op,hz,2),r.detail);
    if (op == Op::AlEventRead)
        check(r.al && r.al->request == 0x8153FFFF && r.al->mask == resetMask && !r.network &&
              r.al->causes == (p.first() ? 0xF7Fu : 0xFF7Fu) &&
              r.al->pending() == (p.first() ? 0xF0Fu : 0xFF0Fu), "raw and implemented");
    if (op == Op::EcatEventRead)
        check(!r.al && r.network && r.network->mask == 0xAA55 && r.network->request == 0x781,
              "separate network pair");
    if (op == Op::AlEventMaskWrite) {
        for (unsigned i = 0; i < 4; ++i) expected[0x204+i] = Byte(replacement >> (8*i));
        check(r.maskWrite == Effect::Completed && r.readback == replacement, "verified replacement");
    }
    check(expected == m.core && rig.regs.check().detail.code == C::InvalidRequest, "only mask changed");
}

void faults(Part p, Op op) {
    const bool direct = p.map.pdi == 0x82;
    const auto frames = wire(p,op,40000000,1);
    for (std::size_t n = 1; n <= frames.size(); ++n) for (unsigned k = 0; k < 7; ++k) {
        Rig rig(p);
        auto& m = rig.chip;
        const bool sweep = op == Op::ActivationConsume;
        if (sweep) {
            for (unsigned i = 0; i < p.count(); ++i)
                check(m.activateManager(i,1), "pending manager");
            check(rig.finish(rig.pass.poll(deadline,1)).code == C::Success, "initial activation");
            m.log.clear();
            m.bus.sessions = 0;
        }
        auto& f = m.fault(n);
        if (!k) f.refuse = true;
        if (k == 1) f.stopAfter = direct && sweep ? 4 : 3;
        if (k == 2) f.loseAfter = 0;
        if (k == 3) f.lateAfter = 1;
        if (k == 4) f.resetAfter = frames[n-1].size();
        if (k >= 5) f.releaseAfter = 1;
        if (k == 6) f.report = SpiTransfer{0,0,-12,-6,ClockActivity::Possible};
        EventRegisterResult r{};
        if (sweep) {
            r.detail = rig.finish(rig.pass.consumeActivations({}));
            const auto& a = rig.pass.activations();
            const auto current = 1u << (direct ? n-1 : (n-1)/4);
            const auto phase = direct ? 0 : (n-1)%4;
            const auto uncertain = direct ? k != 0 : phase == 2 || (phase == 1 && k);
            if (direct && k == 1)
                check(m.log.back().activationCleared == current,"length byte can trigger activation read");
            check(a.captured == current-1 && a.changed == current-1 &&
                  a.consumed == (phase == 3 ? 2*current-1 : current-1) &&
                  a.possible == (uncertain ? current : 0u) &&
                  rig.pass.consumeActivations({}).code == C::InvalidRequest, "partial sweep");
        } else r = rig.run(op);
        const auto& d = r.detail;
        constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                            C::Invalidated,C::CleanupError,C::TransferError};
        const bool mask = op == Op::AlEventMaskWrite;
        const bool writing = mask && n <= 4;
        const auto step = (n-1)%4;
        const bool launch = !direct && step == (writing ? 2u : 1u);
        const bool outstanding = !direct && (step == (writing ? 3u : 2u) || (launch && k));
        const bool possible = direct ? mask && (n > 1 || k) : (mask && (n > 3 || (n >= 2 && k))) || (launch && k);
        check(d.code == codes[k] && d.attempts == n && m.log.size() == n &&
              m.bus.sessions == n - (k ? 0u : 1u) && !r.network && !r.al && !r.readback &&
              flags(d.open,outstanding,possible,k >= 5) && d.cleanupError == (k >= 5 ? -6 : 0) &&
              d.nativeError == (k == 6 ? -12 : k ? 0 : -9), "fault and obligations");
        const auto commit = direct ? 1u : 3u;
        const auto effect = !mask || n < commit || (n == commit && !k) ? Effect::None :
                            n <= (direct ? 1u : 4u) ? Effect::Possible : Effect::Completed;
        check(r.maskWrite == effect && rig.regs.check().detail.code == C::InvalidRequest, "write progress");
        if (n == 1 && !k) {
            check(rig.owner.state() == A::Ready, "first CS refused");
            continue;
        }
        check(rig.owner.state() == (k == 4 ? A::Closed : A::Uncertain) &&
              rig.run(Op::AlEventRead).detail.code == C::NotReady && m.log.size() == n, "no replay");
        if (k >= 5) m.release();
        if (m.busy()) {
            Session completion{};
            m.advanceCsr(completion);
        }
        const auto until = m.bus.nowUs + deadline;
        const auto pending = m.changedManagers;
        check(rig.owner.startup(until,{2,1,1}).detail.code == C::Success, "revalidate");
        const auto sample = rig.finish(rig.regs.startPoll(until,1));
        const bool written = mask && k != 4 && (n > commit || (n == commit && k >= 2));
        check(sample.al && sample.al->mask == (written ? replacement : resetMask), "verify lost write");
        if (sweep) check(m.changedManagers == pending && sample.al &&
                         sample.al->causes == (pending ? 16u : 0u), "recovery observes without consuming");
    }
}

void routing(Part p) {
    Rig rig(p);
    auto& m = rig.chip;
    auto& w = rig.pass;
    m.enabled = 1;
    m.config = 0x02000100;
    m.core[0x220] = 0x70;
    check(!m.asserted() && w.poll(deadline,0).code == C::InvalidRequest &&
          rig.run(Op::AlEventMaskWrite,0).detail.code == C::InvalidRequest &&
          w.recheck().code == C::InvalidRequest && m.log.empty(), "silent refusals");
    check(rig.finish(w.poll(deadline,1)).code == C::Success && w.initial() &&
          w.initial()->causes == 0x70 && !w.initial()->pending(), "periodic poll without an edge");
    check(w.consumeControl().code == C::InvalidRequest && m.log.size() == (p.map.pdi == 0x82 ? 2u : 8u), "unrequested control");
    check(rig.finish(rig.regs.startMask(0x70,deadline,1)).readback == 0x70 && m.asserted(),
          "explicit route");
    check(rig.finish(w.recheck()).code == C::Success && w.residual() &&
          w.residual()->pending() == 0x70 && m.core[0x220] == 0x70, "residual unhandled");
    check(w.recheck().code == C::InvalidRequest && w.poll(deadline,1).code == C::InvalidRequest &&
          m.log.size() == (p.map.pdi == 0x82 ? 6u : 24u), "no recheck loop");
    check(rig.finish(rig.regs.startMask(0,deadline,1)).readback == 0 && !m.asserted() &&
          m.active() && m.core[0x220] == 0x70, "mask falling edge without clear");
    m.fault(m.log.size()+(p.map.pdi == 0x82 ? 2 : 8)).corruptReply = 1;
    const auto mismatch = rig.run(Op::AlEventMaskWrite);
    check(mismatch.detail.code == C::ConfigurationMismatch && mismatch.readback == 1 &&
          mismatch.maskWrite == Effect::Completed && flags(mismatch.detail.open,false,true) &&
          rig.owner.state() == A::Uncertain, "mismatched mask remains unresolved");
}

void lostEdge(Part p) {
    Rig left(p), right(p);
    auto& m = left.chip;
    m.enabled = 1;
    m.config = 256;
    check(!m.asserted() && m.requestAl(4) && m.asserted(), "IRQ assertion");
    // Drop the wakeup. Another controller can run through startup while
    // the first chip holds its pin asserted until the next timer tick.
    right.chip.core[0x220] = 8;
    check(right.finish(right.pass.poll(deadline,1)).code == C::Success &&
          right.pass.initial() && right.pass.initial()->pending() == 8 &&
          m.log.empty() && m.asserted(), "edge missed, no implicit traffic");
    auto d = left.pass.poll(deadline,1);
    check(d.code == C::Pending && right.owner.startup(deadline,{1,1,1}).detail.code == C::Success &&
          right.pass.recheck().code == C::Invalidated, "only restarted pass revoked");
    check(left.finish(d).code == C::Success && left.pass.initial() &&
          left.pass.initial()->pending() == 1 && m.asserted(), "timer found routed request");
    check(left.finish(left.pass.consumeControl()).code == C::Success &&
          left.pass.control().control == 4 && !m.asserted() && right.chip.core[0x220] == 8,
          "isolated consumption");
    check(left.finish(left.pass.recheck()).code == C::Success && left.pass.residual() &&
          !left.pass.residual()->request && m.log.size() == (p.map.pdi == 0x82 ? 5u : 20u), "timer pass finished");
}

void activation(Part p, unsigned fault) {
    Rig rig(p);
    auto& m = rig.chip;
    auto& w = rig.pass;
    const auto last = p.count()-1;
    const auto all = p.first() ? 15u : 255u;
    ActivationBytes baseline{};
    baseline[1] = 0x3C; // Reserved bits cannot establish a change.
    baseline[last] = 1;
    m.core[0x806+last*8] = 1;
    check(m.activateManager(0,0xC1) && m.activateManager(1,1) && m.activateManager(1,0) &&
          m.activateManager(last,3) &&
          rig.finish(w.poll(deadline,1)).code == C::Success && w.initial() &&
          w.initial()->request == 16 && !w.initial()->pending(), "shared cause");
    m.log.clear();
    m.bus.sessions = 0;
    if (fault) m.fault(4*last+fault).loseAfter = 0;
    else m.hooks.selected = [&] {
        if (m.log.size() == (p.map.pdi == 0x82 ? 1u : 4u)*p.count()) check(m.activateManager(0,0x41), "new activation before DATA");
    };
    const auto d = rig.finish(w.consumeActivations(baseline));
    m.hooks.selected = {};
    const auto& a = w.activations();
    check(a.raw[0] == 0xC1 && w.consumeActivations(baseline).code == C::InvalidRequest,
          "preserve captured levels, no duplicate");
    if (fault) {
        const auto missing = 1u << last;
        check(d.code == C::LengthMismatch && a.changed == 1 && a.captured == all-missing &&
              a.consumed == (fault == 4 ? all : all-missing) &&
              a.possible == (fault == 4 ? 0u : missing) && flags(d.open,fault != 4,fault == 2) &&
              w.recheck().code == C::InvalidRequest && m.log.size() == 4*last+fault,
              "separate uncertain, consumed and captured managers");
        return;
    }
    transcript(m,wire(p,Op::ActivationConsume,40000000,1),d);
    check(a.changed == (1u | (1u << last)) && a.consumed == all && a.captured == all &&
          !a.possible && !a.raw[1] && a.raw[last] == 3 && m.changedManagers == 1,
          "activation sweep reports net changes only");
    check(rig.finish(w.recheck()).code == C::Success && w.residual() && w.residual()->causes == 16 &&
          m.changedManagers == 1 && m.core[0x806] == 0x41, "change during clear retained");
}

void race(Part p, unsigned mode) {
    Rig rig(p);
    auto& m = rig.chip;
    auto& w = rig.pass;
    // The active-low IRQ stays asserted across both acknowledgements.
    m.enabled = 1;
    m.config = 256;
    check(rig.finish(rig.regs.startMask(0x441,deadline,1)).readback == 0x441,"enable watchdog");
    // A short port leaves time to withdraw. The long profile reads
    // both length bytes and the complete 128-byte image under one CS.
    const bool single = p.rate.longer;
    const bool direct = p.map.pdi == 0x82;
    const auto length = single ? 128u : direct ? 64u : 16u;
    const ManagerSpan sm{2,SmDirection::PdiRead,SmMode::Buffered,0x1100,length};
    Bytes payload(length,0x42), out(length,0xA7);
    check(m.configureBuffer(2,0x1100,length,false,true) && m.networkAccess(2,true,0,payload) &&
          m.requestAl(8) && m.asserted(), "simultaneous events");
    const auto token = rig.owner.bindMapping(sm);
    const auto before = m.log.size();
    bool wake{};
    const auto isr = [&] { wake = true; };
    isr();
    check(wake && token && m.log.size() == before, "signal only");
    if (!token) return;
    check(rig.finish(w.poll(deadline,1)).code == C::Success && w.initial() &&
          w.initial()->request == 0x401 && w.initial()->pending() == 0x401, "0401");
    check(rig.finish(w.consumeControl()).code == C::Success && w.control().control == 8 &&
          w.control().controlRead == Effect::Completed && m.asserted() &&
          w.consumeControl().code == C::InvalidRequest, "AL Control once");
    const auto status = rig.owner.readManager(2,deadline,1);
    const bool permit = status.manager && status.manager->interruptWrite;
    const RamBuffer storage{out.data(),nullptr,out.size()};
    const auto start = m.log.size();
    check(w.readImage(*token,sm,storage,false).code == C::InvalidRequest &&
          m.log.size() == start, "no buffer permission");
    const auto launch = start + (direct ? 1 : 3);
    m.hooks.selected = [&] {
        if (m.log.size() == launch) {
            check(m.asserted(), "still asserted at launch");
            m.core[0x220] |= 64;
        }
    };
    // A lost header slice would stop a segmented read before the final
    // fetch. Lose the last reply byte to exercise an already closed SM.
    const auto received = (p.rate.held()) ? (single ? 133u : 12u) : 0u;
    if (mode == 2) m.fault(direct && !single ? launch+1 : launch).loseAfter = received;
    if (mode == 3) m.fault(single ? launch : launch+1).releaseAfter = 1;
    auto d = w.readImage(*token,sm,storage,permit);
    m.hooks.selected = {};
    if (single) {
        Bytes frame{11,0x51,0,128,1,0};
        frame.resize(134);
        const auto effect = mode ? Effect::Possible : Effect::Completed;
        check(m.log.size() == launch && m.bus.sessions == launch && m.log.back().requested == frame &&
              m.log.back().clocked == 134 && m.log.back().miso.size() == 134 &&
              d.attempts == 1 && d.sent == 134 && d.received == (mode == 2 ? received : 134u) &&
              w.image().opened == effect && w.image().closed == effect && w.image().possibleBytes == 128 &&
              !w.image().lastCommand && !w.discardImage() && m.asserted() && !m.core[0x221],
              "one long FASTREAD retires before withdrawal");
    } else {
        const auto first = direct ? directFrame(0x1100,59) : Bytes{2,3,12,0,0,0,128};
        check(m.log.size() == launch && m.log.back().requested == first &&
              w.image().handshakePossiblyConsumed && w.image().opened == (direct ? Effect::Completed : Effect::Possible) &&
              !w.image().imageValid() && m.asserted() && !m.start && !m.core[0x221], "prefetch at launch");
        if (direct)
            check(d.code == C::Pending && d.attempts == 1 && d.sent == 64 && d.received == 64 &&
                  w.image().hostBytes == 59 && w.image().closed == Effect::None && !m.buffers[2].reads &&
                  d.open.bufferPossiblyOpened && !d.open.fifoEngineActive, "SM2 open after first FASTREAD");
        if (mode == 1 || mode == 3) check(w.discardImage(), "withdraw destination after launch");
        d = rig.finish(d);
    }
    const auto end = m.log.size();
    if (direct && !single)
        check(end == start+2 && m.bus.sessions == end && m.log.back().requested == directFrame(0x113B,5) &&
              d.attempts == 2 && d.sent == 77 && d.received == (mode == 2 ? 64u+received : 77u) &&
              !w.image().lastCommand && w.image().possibleBytes == 64 &&
              w.image().closed == (mode >= 2 ? Effect::Possible : Effect::Completed),
              "last five bytes after three pads, no indirect command");
    check(w.readImage(*token,sm,storage,true).code == C::InvalidRequest && !w.discardImage() &&
          w.consumeControl().code == C::InvalidRequest && m.log.size() == end &&
          m.buffers[2].reads == 1 && w.control().control == 8, "no duplicate acknowledgement");
    if (mode >= 2) {
        check(d.code == (mode == 2 ? C::LengthMismatch : C::CleanupError) && !w.image().imageValid() &&
              w.image().handshakePossiblyConsumed && d.open.fifoEngineActive == !direct && d.open.bufferPossiblyOpened &&
              d.open.busNotReleased == (mode == 3) && d.open.writePossiblyCommitted == (!direct && mode == 2) &&
              !d.open.transferNotRetired && !d.open.csrCommandOutstanding && !w.residual() &&
              w.recheck().code == C::InvalidRequest && rig.run(Op::AlEventRead).detail.code == C::NotReady &&
              m.log.size() == end, "stop on bus fault");
        if (mode == 3) m.release();
        Controller::FifoAbort abort(rig.owner);
        if (direct)
            check(abort.start(deadline,1).detail.code == C::InvalidRequest && m.log.size() == end &&
                  w.image().hostBytes == (single ? 0u : 59u) && out.back() == 0xA7, "no FIFO abort or failed tail publication");
        else check(abort.start(deadline,1).detail.code == C::Pending &&
                   abort.check().detail.code == C::Success, "recover FIFO");
        check(rig.owner.startup(deadline,{1,1,1}).detail.code == C::Success, "revalidate");
        const auto fresh = rig.run(Op::AlEventRead);
        check(fresh.al && fresh.al->pending() == 64 && m.buffers[2].reads == 1, "fresh poll after recovery");
        return;
    }
    check(d.code == (mode ? C::Invalidated : C::Success) && flags(d.open) &&
          w.image().imageValid() == !mode && bool(w.image().next) == !mode &&
          w.image().handshakePossiblyConsumed && out == payload && end == start+(single ? 1 : direct ? 2 : 6),
          "retire once, discard even a complete image on withdrawal");
    check(rig.finish(w.recheck()).code == C::Success && w.residual() && w.residual()->pending() == 64 &&
          m.log.size() == end+(direct ? 2 : 8) && m.asserted() && m.core[0x220] == 64 && m.buffers[2].reads == 1,
          "bounded held-level recheck");
}

void passBudget(Part p) {
    const bool direct = p.map.pdi == 0x82;
    // Frozen clock at 20 MHz. Every CSR read needs four seven-byte
    // exchanges. The first pair alone consumes 22.4 us of wire time.
    for (unsigned action = 0; action < 4; ++action) {
        Rig rig(p,direct ? 12000000 : 20000000);
        auto& m = rig.chip;
        m.hooks.observing = {};
        auto& w = rig.pass;
        constexpr ManagerSpan sm{2,SmDirection::PdiRead,SmMode::Buffered,0x1100,16};
        Bytes data(16,0x42), out(16,0xA7);
        const auto token = rig.owner.bindMapping(sm);
        check(token && m.configureBuffer(2,0x1100,16,false,true) && m.networkAccess(2,true,0,data) &&
              m.requestAl(4) && m.activateManager(0,1), "all actions pending");
        if (!token) return;
        // On direct SPI the initial two reads alone cost 12 us at 12 MHz.
        // Activation needs 8 + 7*9 reserved bytes before its first read.
        const auto until = m.bus.nowUs + (direct ? (action == 2 ? 48u : 13u) :
                                          (action == 2 ? 12*p.count()+1 : 24));
        check(rig.finish(w.poll(until,1)).code == C::Success, "initial pair fits");
        const auto d = rig.finish(action == 0 ? w.recheck() :
                                  action == 1 ? w.consumeControl() :
                                  action == 2 ? w.consumeActivations({}) :
                                  w.readImage(*token,sm,{out.data(),nullptr,out.size()},true));
        check(d.code == C::Deadline && !d.attempts && flags(d.open) &&
              m.log.size() == (direct ? 2u : 8u) && w.initial() && w.initial()->request == 0x411 &&
              !w.residual() && m.core[0x220] == 17 && m.core[0x221] == 4 &&
              !m.buffers[2].reads && !w.activations().possible && !w.activations().consumed &&
              w.control().controlRead == Effect::None && rig.owner.state() == A::Ready,
              "earlier traffic counts before the next action");
    }
    // Round only once. Two pairs take 112 bytes at 20 MHz on 80h
    // or 36 bytes at 12 MHz on 82h. Require an exclusive deadline.
    const int limit = direct ? 24 : 45;
    for (int us : {limit,limit+1}) {
        Rig rig(p,direct ? 12000000 : 20000000);
        auto& w = rig.pass;
        auto& m = rig.chip;
        m.hooks.observing = {};
        const auto until = m.bus.nowUs + us;
        check(rig.finish(w.poll(until,1)).code == C::Success, "frozen poll");
        const auto d = rig.finish(w.recheck());
        check(d.code == (us == limit ? C::Deadline : C::Success) &&
              d.attempts == (us == limit ? 0u : direct ? 2u : 8u) && bool(w.residual()) == (us > limit) &&
              m.log.back().deadline == until, "one exclusive wire deadline, separate progress");
    }
    if (direct) return; // Remaining cases exercise BUSY polls and FIFO draining.
    // A long pause spends the time before it. Freeze again with room
    // for the minimum four exchanges but not a fifth after a BUSY poll.
    {
        Rig rig(p,20000000);
        auto& m = rig.chip;
        auto& w = rig.pass;
        const auto until = m.bus.nowUs + 1013;
        check(m.requestAl(4) && rig.finish(w.poll(until,2)).code == C::Success, "before pause");
        m.bus.advance(1000);
        m.busyReads = 1;
        const auto d = rig.finish(w.consumeControl());
        check(d.code == C::Deadline && d.attempts == 3 && flags(d.open,true) &&
              w.control().controlRead == Effect::Possible && !w.control().control &&
              rig.owner.state() == A::Uncertain && m.log.size() == 11,
              "extra busy poll cannot spend the pause");
    }
    // Two pairs, Control and a drained 16-byte FIFO read cost
    // 56 + 28 + 54 + 56 = 194 bytes. Advancing the clock partway
    // through must neither restart the budget nor charge elapsed time twice.
    for (int us : {78,79}) {
        Rig rig(p,20000000);
        auto& m = rig.chip;
        auto& w = rig.pass;
        constexpr ManagerSpan sm{2,SmDirection::PdiRead,SmMode::Buffered,0x1100,16};
        Bytes data(16,0x42), out(16);
        check(m.configureBuffer(2,0x1100,16,false,true) && m.networkAccess(2,true,0,data) &&
              m.requestAl(4), "control and image pending");
        const auto token = rig.owner.bindMapping(sm);
        const auto status = rig.owner.readManager(2,deadline,1);
        check(token && status.manager && status.manager->interruptWrite, "image offered");
        if (!token || !status.manager) return;
        const auto until = m.bus.nowUs + us;
        check(rig.finish(w.poll(until,1)).code == C::Success, "initial sample fits");
        m.bus.advance(22);
        check(rig.finish(w.consumeControl()).sent == 28 && w.control().control == 4,
              "consume one word");
        const auto launch = w.readImage(*token,sm,{out.data(),nullptr,out.size()},
                                        status.manager->interruptWrite);
        check(launch.code == C::Pending && w.discardImage() &&
              rig.finish(launch).code == C::Invalidated && w.image().detail.sent == 54 &&
              !w.image().imageValid(), "discarded read still takes wire time");
        const auto d = rig.finish(w.recheck());
        check(d.code == (us == 78 ? C::Deadline : C::Success) &&
              d.attempts == (us == 78 ? 0u : 8u) && bool(w.residual()) == (us == 79) &&
              w.image().handshakePossiblyConsumed && m.buffers[2].reads == 1,
              "recheck after a clean drain uses the remaining budget");
    }
}

void firstAdmission(Part p) {
    // At 20 MHz the initial pair needs at least eight seven-byte frames.
    // One BUSY reply per command raises that to ten frames (28 us).
    // Pause between entry and first admission, then freeze the clock.
    constexpr struct { int us; unsigned frames; } cases[]{
        {23,0}, {24,3}, {26,3}, {27,8}, {28,8}, {29,10}
    };
    for (const auto& [us, frames] : cases) {
        Rig rig(p,20000000);
        auto& m = rig.chip;
        m.busyReads = 1;
        unsigned observations{};
        m.hooks.observing = [&] {
            if (++observations == 2) {
                check(m.log.empty(), "pause precedes the first exchange");
                m.bus.advance(1000);
            }
        };
        const auto until = m.bus.nowUs + 1000 + us;
        const auto d = rig.finish(rig.pass.poll(until,2));
        m.hooks.observing = {};
        const bool fits = frames == 10;
        const bool outstanding = frames && !fits;
        check(d.code == (fits ? C::Success : C::Deadline) && d.attempts == frames &&
              m.bus.sessions == frames && m.log.size() == frames && d.sent == 7*frames &&
              d.received == d.sent && flags(d.open,outstanding) &&
              bool(rig.pass.initial()) == fits && !rig.pass.residual() &&
              rig.owner.state() == (outstanding ? A::Uncertain : A::Ready),
              "time before admission cannot cover the first frame");
    }
}

void pendingPause(Part p) {
    // At 20 MHz the two polls and DATA after launch take 8.4 us.
    // Only the first poll and the reserved DATA fit in 7 us.
    for (int us : {7,9,10}) {
        Rig rig(p,20000000);
        auto& m = rig.chip;
        auto& w = rig.pass;
        const auto until = m.bus.nowUs + 1000 + us;
        check(m.requestAl(4) && rig.finish(w.poll(until,2)).code == C::Success, "initial Control");
        m.busyReads = 1;
        const auto launch = w.consumeControl();
        check(launch.code == C::Pending && launch.attempts == 2, "Control launch before pause");
        m.bus.advance(1000);
        const auto d = rig.finish(launch);
        const bool fits = us == 10;
        check(d.code == (fits ? C::Success : C::Deadline) && d.attempts == (fits ? 5u : 3u) &&
              d.sent == 7*d.attempts && d.received == d.sent && flags(d.open,!fits) &&
              w.control().controlRead == (fits ? Effect::Completed : Effect::Possible) &&
              (fits ? w.control().control == 4 : !w.control().control) &&
              rig.owner.state() == (fits ? A::Ready : A::Uncertain) &&
              w.consumeControl().code == C::InvalidRequest && m.log.size() == 8+d.attempts,
              "BUSY after pause preserves progress and never repeats Control");
    }
    // A standalone mask write must still reserve its entire readback.
    {
        Rig rig(p,20000000);
        auto& m = rig.chip;
        m.busyReads = 1;
        auto r = rig.regs.startMask(replacement,m.bus.nowUs+1015,2);
        check(r.detail.code == C::Pending && r.detail.attempts == 3, "mask launch before pause");
        m.bus.advance(1000);
        r = rig.finish(r);
        check(r.detail.code == C::Deadline && r.detail.attempts == 4 && r.detail.sent == 28 &&
              flags(r.detail.open,true,true) && r.maskWrite == Effect::Possible && !r.readback &&
              rig.owner.state() == A::Uncertain && m.log.size() == 4, "paused mask still unresolved");
    }
    // Only six of the first poll's frames remain after this pause.
    // Together with the recheck that leaves 98 bytes, rounded to 40 us.
    for (int us : {40,41}) {
        Rig rig(p,20000000);
        auto& m = rig.chip;
        auto& w = rig.pass;
        const auto launch = w.poll(m.bus.nowUs+1000+us,1);
        check(launch.code == C::Pending && launch.sent == 14, "initial launch before pause");
        m.bus.advance(1000);
        const auto initial = rig.finish(launch);
        const auto final = rig.finish(w.recheck());
        check(initial.code == C::Success && initial.sent == 56 && w.initial() &&
              final.code == (us == 40 ? C::Deadline : C::Success) &&
              final.sent == (us == 40 ? 0u : 56u) && bool(w.residual()) == (us == 41),
              "carry only post-pause traffic to the next action");
    }
}

void limits(Part p) {
    {
        Rig rig(p);
        check(rig.regs.startMask(0,1,1).detail.code == C::Deadline && rig.chip.log.empty(),
              "reserve whole write and readback");
        {
            Registers abandoned(rig.owner);
            auto d = abandoned.startMask(0,deadline,1);
            d = abandoned.check();
            check(d.detail.code == C::Pending && d.maskWrite == Effect::Completed &&
                  flags(d.detail.open,false,true) && !d.readback, "between mask and verification");
        }
        check(rig.chip.log.size() == 4 && rig.owner.state() == A::Uncertain,
              "abandoned readback closes access without replay");
    }
    for (unsigned mode = 0; mode < 4; ++mode) {
        Rig rig(p);
        auto& m = rig.chip;
        auto& w = rig.pass;
        check(m.requestAl(2), "control available");
        m.hooks.observing = [&] {
            check(w.check().code == C::Busy && w.recheck().code == C::Busy, "callback reentry");
        };
        check(rig.finish(w.poll(deadline,2)).code == C::Success, "initial sample");
        m.hooks.observing = {};
        if (mode == 0) m.fault(12).loseAfter = 0;
        const auto d = rig.finish(w.consumeControl());
        if (!mode) {
            check(d.code == C::LengthMismatch && w.control().controlRead == Effect::Completed &&
                  !w.control().control && !m.core[0x220] && w.recheck().code == C::InvalidRequest &&
                  m.log.size() == 12, "consumed control without reply");
            continue;
        }
        check(d.code == C::Success && m.requestAl(4), "new control arrives");
        if (mode == 1) m.bus.nowUs = deadline;
        if (mode == 2) m.stuck = true;
        if (mode == 3) check(rig.owner.startup(deadline,{1,1,1}).detail.code == C::Success,"restart");
        const auto count = m.log.size();
        const auto re = rig.finish(w.recheck());
        check(re.code == (mode == 1 ? C::Deadline : mode == 2 ? C::NotReady : C::Invalidated) &&
              m.log.size() == count + (mode == 2 ? 4u : 0u) && flags(re.open,mode == 2) &&
              !w.residual() && w.initial() && w.initial()->request == 1 && w.control().control == 2 &&
              m.core[0x220] == 1 && w.consumeControl().code != C::Success, "bounded exhaustion");
    }
}
} // namespace

int main() {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,[](Part q) {
            for (auto op : {Op::AlEventRead,Op::EcatEventRead,Op::AlEventMaskWrite})
                registers(q,op,q.rate.hz);
            activation(q,0);
            for (unsigned mode = 0; mode < 4; ++mode)
                if (mode != 1 || !q.rate.longer) race(q,mode);
        });
        for (auto op : {Op::AlEventRead,Op::EcatEventRead,Op::AlEventMaskWrite})
            for (Word hz : {10000000u,12000000u}) registers(p,op,hz);
        routing(p);
        lostEdge(p);
        activation(p,0);
        passBudget(p);
        for (unsigned mode = 0; mode < 4; ++mode) race(p,mode);
        for (auto op : {Op::AlEventRead,Op::EcatEventRead,Op::AlEventMaskWrite,Op::ActivationConsume})
            faults(p,op);
    }
#endif
    for (auto p : {Part{Device::Lan9252,compat52},Part{Device::Lan9253,compat53},Part{Device::Lan9254,compat54}}) {
        for (auto op : {Op::AlEventRead,Op::EcatEventRead,Op::AlEventMaskWrite}) {
            for (Word hz : {20000000u,30000000u,30000001u,40000000u,80000000u}) registers(p,op,hz);
            faults(p,op);
        }
        routing(p);
        lostEdge(p);
        faults(p,Op::ActivationConsume);
        for (unsigned fault : {0u,2u,3u,4u}) activation(p,fault);
        for (unsigned mode = 0; mode < 4; ++mode) race(p,mode);
        passBudget(p);
        firstAdmission(p);
        pendingPause(p);
        limits(p);
    }
    return failures ? 1 : 0;
}
