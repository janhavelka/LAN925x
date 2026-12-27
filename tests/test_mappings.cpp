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
static_assert(!std::is_copy_constructible_v<Controller::Mappings> &&
              !std::is_move_constructible_v<Controller::Mappings>);

unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok && ++failures <= 12) std::fprintf(stderr, "FAIL: %s\n", message);
}

struct Part {
    Device device;
    Map map;
    RateCase rate{};
    bool first() const { return map.part == 0x9252; }
    unsigned lastSm() const { return first() ? 3u : 7u; }
    unsigned lastFmmu() const { return first() ? 2u : 7u; }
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
    explicit Rig(Part p, Word hz = 0) : chip(p.map),
        setup(chip,p.rate,testSpi(p.device,p.map,hz), p.board()),
        owner(setup.port,setup.spi,setup.board) {
        check(owner.readManager(0,deadline,1).detail.code == C::NotReady &&
              owner.controlManager(0,SmAction::Deactivate,deadline,1).detail.code == C::NotReady &&
              chip.log.empty(), "closed before startup");
        check(owner.startup(deadline,{1,1,1}).detail.code == C::Success, "startup");
        chip.log.clear();
        chip.bus.sessions = 0;
        if (p.map.pdi == 0x82) chip.hooks.observing = [this] { chip.bus.advance(1); };
    }
};

constexpr Op operations[]{Op::ManagerRead,Op::ActivationConsume,Op::ManagerControl,Op::FmmuRead};
using Frames = std::vector<Bytes>;

Frames wire(Op op, Part p, Word hz, unsigned polls) {
    const auto read = [&](Byte lo) {
        if (hz <= 30'000'000) return Bytes{3,3,lo,0,0,0,Byte(p.first() ? 0 : 255)};
        return p.first() ? Bytes{11,3,lo,0,0,0,0,0} : Bytes{11,3,lo,4,0,0,0,0,0};
    };
    Frames out;
    const auto field = [&](Byte lo, Byte hi, Byte width, bool write = false) {
        if (p.map.pdi == 0x82) {
            constexpr Byte data[]{3};
            out.push_back(write ? directFrame(256u*hi+lo,1,data) :
                                  directFrame(256u*hi+lo,width));
            return;
        }
        out.push_back(read(4));
        if (write) out.push_back({2,3,0,3,0,0,0});
        out.push_back({2,3,4,lo,hi,width,Byte(write ? 128 : 192)});
        for (unsigned i = 0; i < polls; ++i) out.push_back(read(4));
        if (!write) out.push_back(read(0));
    };
    const unsigned sm = p.first() ? 0x18 : 0x38;
    if (op == Op::ManagerRead) {
        field(Byte(sm),8,2); field(Byte(sm+2),8,2); field(Byte(sm+4),8,1); field(Byte(sm+5),8,1);
    } else if (op == Op::ActivationConsume) {
        field(Byte(sm+6),8,1);
    } else if (op == Op::ManagerControl) {
        field(Byte(sm+7),8,1); field(Byte(sm+7),8,1,true);
    } else {
        const unsigned base = p.first() ? 0x20 : 0x70;
        field(Byte(base),6,4); field(Byte(base+4),6,2); field(Byte(base+6),6,1);
        field(Byte(base+7),6,1); field(Byte(base+8),6,2); field(Byte(base+10),6,1);
        field(Byte(base+11),6,1); field(Byte(base+12),6,1);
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

MappingResult run(Rig& rig, Part p, Op op, std::uint16_t limit = 1, bool stepped = false,
                  std::int64_t until = deadline) {
    auto& c = rig.owner;
    Controller::Mappings work(c);
    MappingResult r{};
    const auto n = p.lastSm();
    const auto action = SmAction::Deactivate;
    if (op == Op::ManagerRead)
        r = stepped ? work.startManager(n,until,limit) : c.readManager(n,until,limit);
    if (op == Op::ActivationConsume)
        r = stepped ? work.startActivation(n,until,limit) : c.consumeActivation(n,until,limit);
    if (op == Op::ManagerControl)
        r = stepped ? work.startControl(n,action,until,limit) : c.controlManager(n,action,until,limit);
    if (op == Op::FmmuRead)
        r = stepped ? work.startFmmu(p.lastFmmu(),until,limit) : c.readFmmu(p.lastFmmu(),until,limit);
    if (stepped) {
        Word previous{};
        for (;;) {
            check(r.detail.attempts - previous <= 3, "bounded dispatch");
            if (r.detail.code != C::Pending) break;
            previous = r.detail.attempts;
            check(!r.activation && !r.manager && !r.fmmu && c.state() == A::Validating &&
                  c.readLink(until,1).detail.code == C::Busy, "no early publication or interleaving");
            r = work.check();
        }
        check(work.check().detail.code == C::InvalidRequest, "no restart after terminal result");
    }
    return r;
}

void setup(Part p, ChipModel& m) {
    const unsigned base = 0x800 + 8 * p.lastSm();
    auto& b = m.core;
    b[base] = 0x34; b[base+1] = 0x12; b[base+2] = 0xCD; b[base+3] = 1;
    b[base+4] = 0xF6; b[base+5] = 0xFF; b[base+7] = 0xFE;
    b[0x220] = 0x41; b[0x221] = 4;
    check(m.activateManager(p.lastSm(),0xC3), "activate last manager");
}

void success(Part p, Word hz, bool stepped) {
    for (auto op : operations) {
        Rig rig(p,hz);
        auto& m = rig.chip;
        setup(p,m);
        m.busyReads = 1;
        auto expectedCore = m.core;
        const auto r = run(rig,p,op,2,stepped);
        const auto expected = wire(op,p,hz,2);
        const auto& d = r.detail;
        check(d.operation == op && d.code == C::Success && flags(d.open) &&
              r.index == (op == Op::FmmuRead ? p.lastFmmu() : p.lastSm()) &&
              d.attempts == expected.size() && m.log.size() == expected.size() &&
              m.bus.sessions == expected.size() && rig.owner.state() == A::Ready, "exact exchanges");
        std::size_t total{};
        for (std::size_t i = 0; i < expected.size() && i < m.log.size(); ++i) {
            const auto& s = m.log[i];
            total += expected[i].size();
            check(s.requested == expected[i] && s.miso.size() == expected[i].size() &&
                  s.reported.received == expected[i].size() && s.deadline == deadline &&
                  s.released && s.acknowledged == (op == Op::ActivationConsume && i == (p.map.pdi == 0x82 ? 0u : 3u) ? 16 : 0),
                  "wire vector, CS release and acknowledgment");
        }
        check(d.sent == total && d.received == total, "wire totals");
        if (op == Op::ManagerRead) {
            const auto& s = r.manager;
            check(s && s->span.manager == p.lastSm() && s->span.start == 0x1234 &&
                  s->span.length == 0x1CD && s->span.direction == SmDirection::PdiRead &&
                  s->span.mode == SmMode::Mailbox && s->control == 0x76 && s->status == 0xFB &&
                  s->watchdog && s->pdiInterrupt && s->ecatInterrupt && s->writeOpen && s->readOpen &&
                  s->interruptRead && s->interruptWrite && s->mailboxFull == true && !s->lastBuffer &&
                  !r.activation && r.activationRead == F::None, "passive mailbox");
        } else if (op == Op::ActivationConsume) {
            check(r.activation && r.activation->raw == 0xC3 && r.activation->repeatRequest &&
                  r.activation->enabled && r.activationRead == F::Completed, "raw activation");
            expectedCore[0x220] = 0x41;
        } else if (op == Op::ManagerControl) {
            check(r.pdiWrite == F::Completed && !r.activation, "one control write");
            expectedCore[0x807 + 8*p.lastSm()] = 3;
        } else check(r.fmmu && !r.fmmu->enabled && !r.fmmu->bits, "inactive empty entry");
        check(m.core == expectedCore, "only named effects");
    }
}

void managerFlags(Part p) {
    Rig rig(p);
    auto& m = rig.chip;
    for (Byte raw : {Byte{1}, Byte{2}}) {
        check(m.activateManager(0,raw), "change activation level");
        const auto r = rig.owner.consumeActivation(0,deadline,1);
        check(r.activation && r.activation->raw == raw && r.activation->enabled == (raw == 1) &&
              r.activation->repeatRequest == (raw == 2) && !m.changedManagers,
              "enable and repeat request are independent");
    }

    // Set just one control or status bit at a time, keeping mode buffered.
    for (unsigned bit : {4u,5u,6u,8u,9u,12u,13u,14u,15u}) {
        m.core[0x804] = Byte(1u << bit);
        m.core[0x805] = Byte((1u << bit) >> 8);
        const auto s = rig.owner.readManager(0,deadline,1).manager;
        check(s && s->ecatInterrupt == (bit == 4) && s->pdiInterrupt == (bit == 5) &&
              s->watchdog == (bit == 6) && s->interruptWrite == (bit == 8) &&
              s->interruptRead == (bit == 9) && s->readOpen == (bit == 14) &&
              s->writeOpen == (bit == 15) && s->lastBuffer == (bit == 12 ? 1 : bit == 13 ? 2 : 0) &&
              !s->mailboxFull, "independent control and status flags");
    }
}

void race(Part p) {
    Rig rig(p);
    auto& m = rig.chip;
    auto& c = rig.owner;
    m.core[0x220] = 0x41;
    m.core[0x221] = 8;
    m.hooks.selected = [&] {
        if (m.log.size() == 5) {
            check(m.activateManager(0,3) && m.activateManager(p.lastSm(),1), "two changes");
            m.core[0x805] = 0x20;
        }
    };
    const auto s = c.readManager(0,deadline,1);
    check(s.manager && s.manager->span.mode == SmMode::Buffered &&
          s.manager->span.direction == SmDirection::PdiWrite && s.manager->lastBuffer == 2 &&
          !s.manager->mailboxFull && !s.activation && m.core[0x220] == 0x51 &&
          m.changedManagers == (1u | (1u << p.lastSm())), "activation between fields stays pending");
    m.hooks.selected = {};
    auto a = c.consumeActivation(0,deadline,1);
    check(a.activation && a.activation->raw == 3 && a.activationRead == F::Completed &&
          m.changedManagers == (1u << p.lastSm()) && m.core[0x220] == 0x51, "one cause remains");
    m.log.clear();
    m.hooks.selected = [&] {
        if (m.log.size() == 4) check(m.activateManager(p.lastSm(),0), "new change before DATA");
    };
    m.fault(4).loseAfter = 0;
    a = c.consumeActivation(p.lastSm(),deadline,1);
    check(a.detail.code == C::LengthMismatch && a.activationRead == F::Completed &&
          !a.activation && flags(a.detail.open) && m.log[2].acknowledged == 16 &&
          m.core[0x220] == 0x51 && m.log.size() == 4, "lost capture and new event");
    m.hooks.selected = {};
    check(c.startup(deadline,{1,1,1}).detail.code == C::Success, "restart after loss");
    a = c.consumeActivation(p.lastSm(),deadline,1);
    check(a.activation && !a.activation->enabled && !a.activation->repeatRequest &&
          !m.changedManagers && m.core[0x220] == 0x41 && m.core[0x221] == 8,
          "only explicit second capture clears new change");
}

void actions(Part p) {
    Rig rig(p);
    auto& m = rig.chip;
    auto& c = rig.owner;
    check(m.activateManager(0,3), "pending request");
    constexpr Byte expected[][4]{{1,1,3,3},{0,0,2,2},{0,1,0,1},{2,3,2,3}};
    for (unsigned i = 0; i < 4; ++i) for (unsigned j = 0; j < 4; ++j) {
        m.core[0x807] = Byte(j | 0xFC);
        const auto r = c.controlManager(0,static_cast<SmAction>(i),deadline,1);
        check(r.detail.code == C::Success && r.pdiWrite == F::Completed &&
              c.readField(E::SmPdiControl,deadline,1).value == expected[i][j] &&
              m.core[0x807] == expected[i][j] && m.changedManagers == 1, "preserve other bit");
    }
    m.core[0x804] = 9;
    const auto s = c.readManager(0,deadline,1);
    check(s.manager && s.manager->span.mode == SmMode::Reserved &&
          s.manager->span.direction == SmDirection::Reserved && !s.manager->lastBuffer &&
          !s.manager->mailboxFull, "reserved settings stay diagnostic");
}

// Hand-counted inclusive endpoints. In row two bit 7 and bit 0
// straddle a byte boundary. Row three maps 13 bits into three bytes.
void ranges(Part p) {
    Rig rig(p);
    auto& b = rig.chip.core;
    const unsigned base = 0x600 + p.lastFmmu() * 16;
    struct Row {
        Word logical, length, first, last, physical, bit, type, enable;
        std::optional<MappingBits> expected;
    };
    const Word end = p.first() ? 0x2000u : 0x3000u;
    const Word finalBit = p.first() ? 65535u : 98303u;
    const Row table[]{
        {0xFFFFFFFF,1,7,7,end-1,7,1,1,MappingBits{34359738367ULL,34359738367ULL,finalBit,finalBit}},
        {0x100,2,7,0,0x805,3,2,1,MappingBits{2055,2056,16427,16428}},
        {0x80000000,3,5,1,0x1000,7,3,1,MappingBits{17179869189ULL,17179869201ULL,32775,32787}},
        {2,1,2,5,0,0,0,0,MappingBits{18,21,0,3}},
        {2,1,5,2,0,0,1,1,{}},
        {0xFFFFFFFF,2,7,0,0x1000,0,1,1,{}},
        {0,2,7,0,end-1,7,1,1,{}},
        {0,1,0,0,end,0,1,1,{}},
        {0,65535,0,7,0,0,1,1,{}},
        {0,0,0,7,0,0,1,1,{}}
    };
    for (const auto& row : table) {
        for (unsigned i = 0; i < 4; ++i) b[base+i] = Byte(row.logical >> (8*i));
        b[base+4] = Byte(row.length); b[base+5] = Byte(row.length >> 8);
        b[base+6] = Byte(row.first | 248); b[base+7] = Byte(row.last | 248);
        b[base+8] = Byte(row.physical); b[base+9] = Byte(row.physical >> 8);
        b[base+10] = Byte(row.bit | 248); b[base+11] = Byte(row.type | 252);
        b[base+12] = Byte(row.enable | 254);
        const auto before = b;
        const auto r = rig.owner.readFmmu(p.lastFmmu(),deadline,1);
        const auto& f = r.fmmu;
        check(b == before && r.detail.code == C::Success && f && f->logicalStart == row.logical &&
              f->length == row.length && f->physicalStart == row.physical &&
              f->logicalStartBit == row.first && f->logicalStopBit == row.last &&
              f->physicalStartBit == row.bit && f->enabled == bool(row.enable) &&
              f->ecatRead == bool(row.type & 1) && f->ecatWrite == bool(row.type & 2) &&
              bool(f->bits) == bool(row.expected), "field decoding and range validity");
        if (row.expected && f && f->bits) {
            const auto& v = *row.expected;
            check(f->bits->logicalFirst == v.logicalFirst && f->bits->logicalLast == v.logicalLast &&
                  f->bits->physicalFirst == v.physicalFirst && f->bits->physicalLast == v.physicalLast,
                  "independent first and last bits");
        }
    }
}

void tokens(Part p) {
    Rig rig(p), other(p);
    auto& c = rig.owner;
    auto& m = rig.chip;
    m.core[0x801] = 0x10;
    m.core[0x802] = 16;
    const auto r = c.readManager(0,deadline,1);
    check(bool(r.manager), "caller can inspect mapping");
    if (!r.manager) return;
    const auto s = r.manager->span;
    auto t = c.bindMapping(s);
    check(t && c.mappingValid(*t,s) && !other.owner.mappingValid(*t,s), "owner and span binding");
    if (!t) return;
    const auto copy = *t;
    m.log.clear();
    unsigned samples{};
    m.hooks.observing = [&] { ++samples; };
    for (unsigned i = 0; i < 5; ++i) {
        auto wrong = s;
        if (i == 0) ++wrong.manager;
        if (i == 1) wrong.mode = SmMode::Mailbox;
        if (i == 2) wrong.direction = SmDirection::PdiRead;
        if (i == 3) ++wrong.start;
        if (i == 4) ++wrong.length;
        check(!c.mappingValid(copy,wrong), "every field bound");
    }
    const auto generation = m.generation;
    m.core[0x802] = 32;
    c.revokeMappings();
    m.core[0x802] = 16;
    check(!c.mappingValid(copy,s) && !c.mappingValid(*t,s) && !samples && m.log.empty() &&
          m.generation == generation, "remap and restore cannot revive copies");
    const auto fresh = c.bindMapping(s);
    check(fresh && c.mappingValid(*fresh,s) && !c.mappingValid(*t,s), "rebind after stack validation");
    const Word end = p.first() ? 0x2000u : 0x3000u;
    ManagerSpan edge{p.lastSm(),SmDirection::PdiRead,SmMode::Buffered,end-6,2};
    check(bool(c.bindMapping(edge)), "three copies fit");
    ++edge.start;
    check(!c.bindMapping(edge), "third copy crosses device end");
    edge.mode = SmMode::Mailbox;
    edge.start = end-2;
    check(bool(c.bindMapping(edge)), "single window fits");
    for (unsigned i = 0; i < 10; ++i) {
        auto bad = edge;
        if (i == 0) ++bad.manager;
        if (i == 1) bad.mode = SmMode::Reserved;
        if (i == 2) bad.direction = SmDirection::Reserved;
        if (i == 3) bad.start = 0xFFF;
        if (i == 4) bad.length = 1;
        if (i == 5) bad.length = 0;
        if (i == 6) bad.length = 0xFFFFFFFF;
        if (i == 7) bad.start = 0xFFFFFFFF;
        if (i == 8) ++bad.length;
        if (i == 9) bad.manager = SIZE_MAX;
        check(!c.bindMapping(bad), "bad span");
    }
    m.hooks.observing = [&] { c.revokeMappings(); };
    check(fresh && !c.mappingValid(*fresh,s) && m.log.empty(),
          "revoked while checking the live generation");
    check(!c.bindMapping(s) && m.log.empty(), "revoked while binding an already checked span");
    m.hooks.observing = {};
    const auto current = c.bindMapping(s);
    ++m.generation;
    check(current && !c.mappingValid(*current,s) && m.log.empty() && other.chip.log.empty(),
          "generation change silent");
    check(c.startup(deadline,{1,1,1}).detail.code == C::Success, "new generation");
    t = c.bindMapping(s);
    check(t && c.invalidate() && c.startup(deadline,{1,1,1}).detail.code == C::Success &&
          !c.mappingValid(*t,s), "same-generation restart cannot revive a stale mapping");
}

void bounds(Part p) {
    Rig rig(p);
    auto& c = rig.owner;
    auto& m = rig.chip;
    unsigned samples{};
    m.hooks.observing = [&] { ++samples; };
    for (std::size_t n : {std::size_t(p.lastSm()+1),SIZE_MAX}) {
        check(c.readManager(n,deadline,1).detail.code == C::InvalidRequest &&
              c.consumeActivation(n,deadline,1).detail.code == C::InvalidRequest &&
              c.controlManager(n,SmAction::Deactivate,deadline,1).detail.code == C::InvalidRequest,
              "manager index");
    }
    for (std::size_t n : {std::size_t(p.lastFmmu()+1),SIZE_MAX})
        check(c.readFmmu(n,deadline,1).detail.code == C::InvalidRequest, "FMMU index");
    for (auto op : operations) check(run(rig,p,op,0).detail.code == C::InvalidRequest, "zero polls");
    check(c.controlManager(0,static_cast<SmAction>(4),deadline,1).detail.code == C::InvalidRequest &&
          c.readField(E::SmActivate,deadline,1).detail.code == C::InvalidRequest &&
          !samples && m.log.empty(), "invalid requests silent");
    m.hooks.observing = {};
    for (auto op : operations) {
        std::size_t bytes{};
        for (const auto& frame : wire(op,p,40'000'000,1)) bytes += frame.size();
        const auto until = m.bus.nowUs + static_cast<std::int64_t>((bytes + 4) / 5);
        check(run(rig,p,op,1,false,until).detail.code == C::Deadline && m.log.empty(),
              "reserve whole minimum wire budget");
        Rig frozen(p);
        frozen.chip.elapsed = 0;
        frozen.chip.busyReads = 3;
        const auto r = run(frozen,p,op,3,true);
        check(r.detail.code == C::NotReady && r.detail.attempts == 5 && flags(r.detail.open,true),
              "frozen poll bound");
    }
    {
        Controller::Mappings work(c);
        m.hooks.selected = [&] {
            check(work.check().detail.code == C::Busy && c.readManager(0,deadline,1).detail.code == C::Busy,
                  "callback reentry");
        };
        auto r = work.startControl(0,SmAction::Deactivate,deadline,1);
        r = work.check();
        check(r.detail.code == C::Pending && flags(r.detail.open) && r.pdiWrite == F::None,
              "yield between read and write");
        m.hooks.selected = {};
    }
    check(c.state() == A::Uncertain && m.log.size() == 4 && !m.core[0x807], "abandonment before write");
}

void publication(Part p, Op op) {
    const auto frames = wire(op,p,40'000'000,1).size();
    for (bool reset : {false,true}) {
        Rig rig(p);
        auto& m = rig.chip;
        setup(p,m);
        unsigned observations{};
        m.hooks.observing = [&] {
            // First sample confirms timely return. The second publishes the result.
            if (m.log.size() == frames && ++observations == 2) {
                if (reset) ++m.generation;
                else m.bus.nowUs = deadline;
            }
        };
        const auto r = run(rig,p,op);
        m.hooks.observing = {};
        const bool write = op == Op::ManagerControl;
        const bool consume = op == Op::ActivationConsume;
        check(r.detail.code == (reset ? C::Invalidated : C::Deadline) &&
              r.detail.attempt.generationChanged == reset && r.detail.attempt.deadlineAfterReturn == !reset &&
              !r.manager && !r.fmmu && !r.activation && flags(r.detail.open,write,write) &&
              r.activationRead == (consume ? F::Completed : F::None) &&
              r.pdiWrite == (write ? F::Possible : F::None), "failed publication retains effects");
        check(m.core[0x220] == (consume ? 0x41 : 0x51) &&
              m.core[0x807 + 8*p.lastSm()] == (write ? 3 : 0xFE) &&
              rig.owner.state() == (reset ? A::Closed : A::Uncertain) &&
              run(rig,p,op).detail.code == C::NotReady && m.log.size() == frames,
              "no replay after final observation");
    }
}

void faults(Part p, Op op) {
    const bool direct = p.map.pdi == 0x82;
    const auto expected = wire(op,p,direct ? 12000000 : 40000000,1);
    for (std::size_t n = 1; n <= expected.size(); ++n) {
        for (unsigned fault = 0; fault < 7; ++fault) {
            Rig rig(p);
            auto& m = rig.chip;
            setup(p,m);
            auto& f = m.fault(n);
            if (fault == 0) f.refuse = true;
            if (fault == 1) f.stopAfter = 3;
            if (fault == 2) f.loseAfter = 0;
            if (fault == 3) f.lateAfter = 1;
            if (fault == 4) f.resetAfter = expected[n-1].size();
            if (fault >= 5) f.releaseAfter = 1;
            if (fault == 6) f.report = SpiTransfer{0,0,-12,-6,ClockActivity::Possible};
            const auto r = run(rig,p,op);
            const auto& d = r.detail;
            constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                                C::Invalidated,C::CleanupError,C::TransferError};
            const ServiceFault point(direct,expected,n,fault);
            const bool outstanding = point.outstanding;
            const bool possible = point.uncertainWrite || (!direct && (n-1)%4 == 1 && fault);
            check(d.code == codes[fault] && d.attempts == n && m.log.size() == n &&
                  m.bus.sessions == n - (fault == 0 ? 1u : 0u) && !r.activation && !r.manager && !r.fmmu &&
                  flags(d.open,outstanding,possible,fault >= 5) &&
                  d.nativeError == (fault == 6 ? -12 : fault == 0 ? -9 : 0) &&
                  d.cleanupError == (fault >= 5 ? -6 : 0), "fault location, flags and progress");
            const auto read = !direct && n == 4 ? F::Completed : point.effect(0);
            if (op == Op::ActivationConsume) check(r.activationRead == read, "consume progress");
            if (op == Op::ManagerControl) check(r.pdiWrite == point.effect(1), "write progress");
            if (op == Op::ManagerControl && !direct && n == 5)
                check(r.lastCommand == 0x40010807u + p.lastSm()*8,
                      "failed second idle retains trustworthy read completion");
            if (n == 1 && !fault) {
                check(rig.owner.state() == A::Ready, "refusal before first CS");
                continue;
            }
            check(rig.owner.state() == (fault == 4 ? A::Closed : A::Uncertain) &&
                  run(rig,p,op).detail.code == C::NotReady && m.log.size() == n, "no replay");
            if (fault >= 5) m.release();
            if (m.busy()) {
                Session completion{};
                m.advanceCsr(completion);
            }
            if (fault != 4) {
                const bool committed = op == Op::ManagerControl && point.committed(1);
                const bool consumed = op == Op::ActivationConsume && point.committed(0);
                check(m.core[0x807 + p.lastSm()*8] == (committed ? 3 : 0xFE) &&
                      m.core[0x220] == (consumed ? 0x41 : 0x51), "model effects after recovery");
            }
            check(rig.owner.startup(m.bus.nowUs + deadline,{2,1,1}).detail.code == C::Success,
                  "restart after bus and engine recovery");
            if (r.pdiWrite == F::Possible) {
                const auto before = m.core;
                const auto v = rig.owner.readField(E::SmPdiControl,m.bus.nowUs + deadline,1,p.lastSm());
                check(v.value == (before[0x807 + p.lastSm()*8] & 3u) && before == m.core,
                      "passive verification after possible commit");
            }
        }
    }
}
} // namespace

int main() {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,[](Part q) {
            success(q,q.rate.hz,true);
            managerFlags(q);
        });
        for (Word hz : {10000000u,12000000u})
            for (bool stepped : {false,true}) success(p,hz,stepped);
        managerFlags(p);
        for (auto op : operations) faults(p,op);
    }
#endif
    for (Part p : {Part{Device::Lan9252,compat52}, Part{Device::Lan9253,compat53},
                   Part{Device::Lan9254,compat54}}) {
        for (Word hz : {20'000'000u,40'000'000u,80'000'000u})
            for (bool stepped : {false,true}) success(p,hz,stepped);
        managerFlags(p);
        race(p);
        actions(p);
        ranges(p);
        tokens(p);
        bounds(p);
        for (auto op : operations) {
            publication(p,op);
            faults(p,op);
        }
    }
    return failures ? 1 : 0;
}
