#include <LAN925x/Controller.h>
#include "support/SpiVectors.h"
#include "support/IrqModel.h"

#include <cstdio>
#include <type_traits>

namespace {
using namespace lan925x;
using namespace fixture;
using C = OperationCode;
using State = DiagnosticState;
using Work = Controller::Diagnostics;
constexpr std::int64_t deadline = 100000;
static_assert(!std::is_copy_constructible_v<Work> && !std::is_move_constructible_v<Work>);

unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok && ++failures <= 15) std::fprintf(stderr,"FAIL: %s\n",message);
}

struct Part {
    Device device;
    Map map;
    RateCase rate{};
    bool first() const { return map.part == 0x9252; }
};
constexpr Part parts[]{{Device::Lan9252,compat52},{Device::Lan9253,compat53},{Device::Lan9254,compat54}};

struct Rig {
    IrqModel m;
    ParitySetup setup;
    Controller owner;
    Work work{owner};

    explicit Rig(Part p, Byte mode = 0, Word hz = 0)
        : m(p.map),
        setup(m,p.rate,testSpi(p.device,p.map,hz),
              p.first() ? StartupBoard{0x5678,mode,1} : StartupBoard{0x5678,mode,1,0}),
        owner(setup.port,setup.spi,setup.board) {
        m.elapsed = 0;
        m.setStrapInputs(std::uint16_t((p.first() ? 0 : 0xC0) | mode));
        m.reset();
        check(work.startSnapshot(deadline,1).detail.code == C::NotReady && m.log.empty(),"closed");
        check(owner.startup(deadline,{2,1,1}).detail.code == C::Success,"startup");
        m.log.clear();
        m.bus.sessions = 0;
    }

    DiagnosticResult finish(DiagnosticResult r) {
        for (unsigned i = 0; i < 140 && r.detail.code == C::Pending; ++i) {
            const auto prior = r.detail.attempts;
            check(work.startSnapshot(deadline,1).detail.code == C::Busy &&
                  owner.readField(EscRegister::Type,deadline,1).detail.code == C::Busy,"exclusive");
            r = work.check();
            check(r.detail.attempts-prior <= 2,"step bound");
        }
        check(r.detail.code != C::Pending && work.check().detail.code == C::InvalidRequest,"terminal");
        return r;
    }
    DiagnosticResult run(std::uint16_t polls = 1) {
        const auto start = work.startSnapshot(deadline,polls);
        check(start.detail.attempts <= 1,"start bound");
        return finish(start);
    }
};

bool flags(const OpenConditions& o, bool csr = false, bool write = false, bool cs = false) {
    return !o.transferNotRetired && !o.fifoEngineActive && !o.bufferPossiblyOpened &&
           !o.eepromClaimUnresolved && !o.eepromCommandOutstanding && !o.miiClaimUnresolved &&
           !o.miiCommandOutstanding && o.csrCommandOutstanding == csr &&
           o.writePossiblyCommitted == write && o.busNotReleased == cs;
}

// Independent byte offsets and lengths, including gaps for unimplemented fields.
struct Read { unsigned address; Byte width; };
constexpr Read reads[]{
    {0x50,4},{0x58,4},{0x140,1},{0x110,2},{0,1},{1,1},{2,2},{4,1},{5,1},{6,1},{7,1},{8,2},
    {0xE00,4},{0xE04,4},{0xE08,4},{0x130,2},{0x134,2},{0x200,2},{0x210,2},{0x204,4},{0x220,4},
    {0x30C,1},{0x30D,1},{0x30E,1},{0x300,2},{0x308,1},{0x310,1},{0x302,2},{0x309,1},{0x311,1},
    {0x304,2},{0x30A,1},{0x312,1},{0x110,2}
};
static_assert(std::size(reads) == DiagnosticSnapshot{}.samples.size());

bool absent(Part p, Byte mode, unsigned i) {
    return (p.first() && i == 23) || (mode < 2 && i >= 30 && i <= 32);
}

std::vector<Bytes> wire(Part p, Byte mode, Word hz, unsigned polls) {
    std::vector<Bytes> frames;
    auto read = [&](Byte hi, Byte lo) {
        if (p.rate.configure) frames.push_back(configuredRead(hi,lo));
        else if (hz <= 30000000) frames.push_back({3,hi,lo,0,0,0,Byte(p.first() ? 0 : 255)});
        else if (p.first()) frames.push_back({11,hi,lo,0,0,0,0,0});
        else frames.push_back({11,hi,lo,4,0,0,0,0,0});
    };
    const Byte upper = p.map.pdi == 0x82 ? 0x30 : 0;
    read(upper,0x50);
    read(upper,0x58);
    for (unsigned i = 2; i < std::size(reads); ++i) {
        if (absent(p,mode,i)) continue;
        const auto field = reads[i];
        if (upper) {
            frames.push_back(directFrame(field.address,field.width));
            continue;
        }
        read(3,4);
        frames.push_back({2,3,4,Byte(field.address),Byte(field.address >> 8),field.width,192});
        for (unsigned j = 0; j < polls; ++j) read(3,4);
        read(3,0);
    }
    return frames;
}

void exact(Part p, Byte mode, Word hz) {
    Rig rig(p,mode,hz);
    auto& m = rig.m;
    check(m.requestAl(0x13) && m.activateManager(2,1),"AL and SM changes");
    m.core[0x110] = 0x31;
    m.core[0x130] = 0x14;
    m.core[0x134] = 0xAA;
    m.core[0x135] = 0x55;
    m.core[0x210] |= 0x0C; // DL and AL status events clear only on ECAT reads.
    m.core[0x220] |= 0x4C; // Process watchdog and both SYNC events.
    m.core[0x221] = 5;
    m.core[0x223] = 0xAB; // Keep raw reserved bits for diagnostics.
    m.core[0x98E] = m.core[0x98F] = 1;
    m.core[0x980] = 0x10;
    m.core[0x9A8] = m.core[0x9A9] = 3;
    m.latchLevel(0,true,99);
    m.latchLevel(1,true,100);
    m.phys[1][29] = m.primaryInterrupts[1] = 0x12;
    m.setPhy(0x08000000);
    m.core[0x516] = m.core[0x517] = 1;
    m.core[0x518] = 0x38;
    for (unsigned n = 0; n < 257; ++n) {
        m.pdiError(0x10);
        m.processingError();
        m.portErrors(0,true,true,true,true);
    }
    m.pdiError(0x28);
    m.portErrors(1,true,false,true,false);
    m.portErrors(2,false,true,false,true);
    m.busyReads = 1;
    m.advanceWatchdogs(0);
    m.phys[1][13] = 0x4003;
    m.phys[1][14] = 22;
    m.extended[1].errors = 9;
    m.testWriteRegister = 21; // Synthetic address for both integrated PHYs.
    const auto phys = m.phys;
    const auto pending = m.status();
    auto expected = m.core;
    check((expected[0x210] & 0x0D) == 0x0D && (expected[0x220] & 0x5F) == 0x5F &&
          expected[0x221] == 5 && pending == 0x48000001,"simultaneous pending events");
    expected[0x110] |= 2;
    const auto r = rig.run(2);
    const auto& d = r.detail;
    const auto& s = r.snapshot;
    const auto frames = wire(p,mode,hz,2);
    const bool direct = p.map.pdi == 0x82;
    const auto count = 2 + (direct ? 1u : 5u) * (32u - unsigned(p.first()) - (mode < 2 ? 3u : 0u));
    check(d.code == C::Success && d.operation == Operation::DiagnosticRead && flags(d.open) &&
          r.index == 33 && s.device == p.device && s.generation == m.generation &&
          frames.size() == count && d.attempts == count && m.bus.sessions == count &&
          m.log.size() == count && rig.owner.state() == AccessState::Ready,"pass bound");
    std::size_t total{};
    for (unsigned n = 0; n < frames.size() && n < m.log.size(); ++n) {
        const auto& f = m.log[n];
        total += frames[n].size();
        check(f.requested == frames[n] && f.clocked == frames[n].size() && f.deadline == deadline &&
              f.released && f.error == Error::None && f.reported.received == frames[n].size() &&
              f.miso.size() == frames[n].size() && !f.staged && !f.coreWrite && !f.acknowledged,"wire");
    }
    check(total == d.sent && total == d.received && m.core == expected && m.status() == pending &&
          m.changedManagers == 4 && !m.systemLatches && !m.edgeReads[0] && !m.edgeReads[2] &&
          m.extended[1].errors == 9 && !m.extended[1].consumed &&
          !m.miReads && !m.miWrites && m.phys == phys && m.primaryInterrupts[1] == 0x12,
          "only PDI watchdog reload");
    for (unsigned address : {mode == 3 ? 2u : 0u,1u}) {
        const auto& dcq = m.extended[address].dcq;
        check(!dcq.step && !dcq.captures,"passive snapshot never prepares or captures signal quality");
    }
    for (unsigned i = 0; i < std::size(reads); ++i) {
        const auto& v = s.samples[i];
        if (absent(p,mode,i)) {
            check(v.state == State::Unavailable,"unimplemented slot");
            continue;
        }
        const auto f = reads[i];
        Word raw{};
        if (!i) raw = (Word{p.map.part} << 16) | 0x1234;
        else if (i == 1) raw = pending;
        else for (unsigned j = 0; j < f.width; ++j) raw |= Word{expected[f.address+j]} << (8*j);
        check(v.state == State::Observed && v.raw == raw && v.widthBytes == f.width &&
              v.address == f.address + (direct && i < 2 ? 0x3000u : 0u) &&
              v.path == (i < 2 ? RegisterPath::System : direct ? RegisterPath::EscDirect : RegisterPath::EscCsr),
              "ordered raw values and widths");
    }
    check(s.samples[11].raw == 0x01CC && s.samples[14].raw == 0x04D8,"features and vendor ID");
    const auto code = s.pdiError();
    const auto* spi = code ? std::get_if<MicrochipError>(&code->decoded) : nullptr;
    check(s.samples[22].raw == 255 && (p.first() ? !code : spi && spi->incomplete &&
          spi->termination == ReadTermination::Continued),"saturation and latest code");
}

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
void arbitration(Part p) {
    Rig rig(p,0,12000000);
    auto& m = rig.m;
    m.hooks.observing = [&] { m.bus.advance(1); };
    const auto verify = [&](unsigned count, unsigned code) {
        const auto result = rig.run();
        const auto error = result.snapshot.pdiError();
        const auto* spi = error ? std::get_if<MicrochipError>(&error->decoded) : nullptr;
        check(result.detail.code == C::Success && result.snapshot.samples[22].raw == count &&
              spi && error->raw == code && spi->incomplete == (code == 8) &&
              spi->termination == ReadTermination::None &&
              spi->commandDuringWrite == (code == 4) && spi->readNotReady == (code == 2) &&
              spi->writeOverrun == (code == 1),"latest arbitration error from direct snapshot");
    };
    // These are simulated collisions. A clean transport reply cannot rule one out.
    m.fault(1).busyAtCommand = true;
    (void)rig.owner.readField(SystemRegister::IdRev,deadline,1);
    verify(1,4);
    auto& early = m.fault(m.log.size()+1);
    early.busyAtCommand = true;
    early.busyAtOutput = 1;
    (void)rig.owner.readUserRam(0,1,deadline,1);
    verify(3,2);
    for (unsigned width : {1u,2u,4u}) {
        m.networkClearPdiErrors();
        m.fault(m.log.size()+1).busyAtCommit = 1;
        (void)rig.owner.writeUserRam(0,width,42,deadline,1);
        verify(1,1);
    }
    // Section 9.4 also covers the next fetch, full DWORD and CS-rise commit.
    // Drive the internal busy condition independently of the SPI reply.
    Bytes bytes{1,2,3,4,5,6,7,8};
    for (unsigned width : {5u,8u}) {
        m.networkClearPdiErrors();
        Controller::FifoWrite write(rig.owner);
        m.fault(m.log.size()+1).busyAtCommit = 2;
        const auto tx = write.startScratch({0x1000,8,SmDirection::PdiWrite},
            {0x1000,width,{nullptr,bytes.data(),8}},deadline,1);
        check(tx.detail.code == C::Success && flags(tx.detail.open) && tx.detail.attempts == 1 &&
              tx.detail.sent == width+3 && tx.detail.received == width+3 &&
              m.log.back().requested == directFrame(0x1000,width,bytes.data()) &&
              m.log.back().directUnits == Bytes{4,Byte(width-4)}, "second write collision");
        verify(1,1);
        Controller::FifoRead read(rig.owner);
        Bytes out(width);
        m.fault(m.log.size()+1).busyAtOutput = 2;
        const auto rx = read.startScratch({0x1000,8,SmDirection::PdiRead},
            {0x1000,width,{out.data(),nullptr,width}},deadline,1);
        check(rx.detail.code == C::Success && flags(rx.detail.open) && rx.detail.attempts == 1 &&
              rx.detail.sent == width+5 && rx.detail.received == width+5 &&
              m.log.back().requested == directFrame(0x1000,width) &&
              m.log.back().directUnits == Bytes{4,Byte(width-4)}, "subsequent read not ready");
        verify(2,2);
    }
    // A cut after five whole payload bytes leaves a legal partial DWORD.
    // Only the additional fractional byte causes the incomplete-byte flag.
    for (bool fractional : {false,true}) {
        m.networkClearPdiErrors();
        Controller::FifoWrite write(rig.owner);
        const auto n = m.log.size()+1;
        auto& cut = m.fault(n);
        cut.stopAfter = 8;
        cut.incompleteWriteByte = fractional;
        cut.releaseAfter = 8;
        const auto r = write.startScratch({0x1000,8,SmDirection::PdiWrite},
            {0x1000,8,{nullptr,bytes.data(),8}},deadline,1);
        check(r.detail.code == C::LengthMismatch && flags(r.detail.open,false,true,true) &&
              r.detail.cleanupError == -6 && r.detail.sent == 8 && r.detail.received == 8 &&
              r.possibleBytes == 8 && !r.coreBytes && m.log.size() == n &&
              m.log.back().directUnits == Bytes{4} && !m.core[0x30D], "tail waits for CS repair");
        m.release();
        check(m.log.back().directUnits == Bytes{4,1} && write.check().detail.code == C::InvalidRequest &&
              m.log.size() == n && rig.owner.startup(deadline,{1,1,1}).detail.code == C::Success,
              "resolve tail once and revalidate");
        verify(unsigned(fractional),fractional ? 8u : 0u);
    }
    m.networkClearPdiErrors();
    verify(0,0);
    m.core[0x140] = 0x80;
    const auto wrong = rig.run();
    check(wrong.detail.code == C::ConfigurationMismatch && wrong.index == 2 &&
          !wrong.snapshot.pdiError(),"reject wrong loaded PDI before interpreting counters");
}
#endif

void layouts() {
    check(!decodePdiError(Device{},0x80,1),"unknown device");
    for (auto p : parts) for (unsigned mode = 0; mode < 256; ++mode) {
        for (unsigned raw = 0; raw < 256; ++raw) {
            const auto code = decodePdiError(p.device,Byte(mode),Byte(raw));
            if (p.first()) {
                check(!code,"52 reserved");
                continue;
            }
            check(code && code->raw == raw,"preserve raw");
            if (!code) continue;
            const auto& v = code->decoded;
            if (mode == 5) {
                const auto* b = std::get_if<BeckhoffError>(&v);
                check(b && b->commandBits21 == raw/64 && b->clocksModulo8 == raw%8 &&
                      b->terminationError == bool(raw&32) && b->terminationMissing == bool(raw&16) &&
                      b->readBusy == bool(raw&8),"Beckhoff bit fields");
            } else if (mode == 128 || mode == 130) {
                const auto* s = std::get_if<MicrochipError>(&v);
                constexpr ReadTermination terms[]{ReadTermination::None,ReadTermination::Missing,
                                                   ReadTermination::Continued,ReadTermination::WrongLength};
                const unsigned low = mode == 130 ? raw%8 : 0;
                check(s && s->termination == terms[raw/16%4] && s->incomplete == bool(raw&8) &&
                      s->commandDuringWrite == (low >= 4) && s->readNotReady == (low%4 >= 2) &&
                      s->writeOverrun == (low%2 == 1),"Microchip layout and direct-only bits");
            } else if (mode >= 144 && mode < (p.map.part == 0x9254 ? 152u : 150u)) {
                const auto* h = std::get_if<DirectHbiError>(&v);
                check(h && h->writeAddress == bool(raw&8) && h->readAddress == bool(raw&4) &&
                      h->writeBusy == bool(raw&2) && h->readBusy == bool(raw&1),"direct parallel");
            } else check(std::holds_alternative<std::monostate>(v),"no guessed layout");
        }
    }
}

void race(Part p) {
    Rig rig(p,3);
    auto& m = rig.m;
    m.core[0x110] = 0x71;
    m.pdiError(0x10);
    auto r = rig.work.startSnapshot(deadline,1);
    while (r.detail.code == C::Pending && r.index < 23 && m.log.size() < 130) r = rig.work.check();
    m.core[0x110] &= 0xDF;
    m.portErrors(1,false,false,false,true);
    m.pdiError(0x38);
    r = rig.finish(r);
    const auto cache = r.snapshot;
    const auto& s = cache.samples;
    check(r.detail.code == C::Success && s[3].raw == 0x71 && s[33].raw == 0x51 &&
          s[29].raw == 1 && s[22].raw == 1 && m.core[0x30D] == 2 &&
          (p.first() || s[23].raw == 0x38),"link and code change between observations");

    const auto calls = m.log.size();
    unsigned observations{};
    m.hooks.observing = [&] { ++observations; };
    m.reset();
    char line[80]{};
    const auto code = cache.pdiError();
    const int size = std::snprintf(line,sizeof line,"%u %02X %02X %02X",
                                   unsigned(cache.generation),unsigned(s[3].raw),unsigned(s[33].raw),
                                   code ? unsigned(code->raw) : 0u);
    check(size == 10 && line[2] == '7' && line[5] == '5' && cache.generation != m.generation &&
          !observations && m.log.size() == calls,"format historical copy offline");
}

void faults(Part p) {
    const bool direct = p.map.pdi == 0x82;
    const auto frames = wire(p,3,direct ? 12000000 : 40000000,1);
    using Phase = OperationPhase;
    constexpr Phase csr[]{Phase::CsrIdle,Phase::CsrLaunch,Phase::CsrWait,Phase::CsrData};
    for (unsigned n = 1; n <= frames.size(); ++n) for (unsigned k = 0; k < 7; ++k) {
        Rig rig(p,3);
        auto& m = rig.m;
        m.advanceWatchdogs(0);
        const auto generation = m.generation;
        auto& f = m.fault(n);
        if (!k) f.refuse = true;
        if (k == 1) f.stopAfter = frames[n-1].size()-1;
        if (k == 2) f.loseAfter = 0;
        if (k == 3) f.lateAfter = 1;
        if (k == 4) f.resetAfter = frames[n-1].size();
        if (k >= 5) f.releaseAfter = 1;
        if (k == 6) f.report = SpiTransfer{0,0,-12,-6,ClockActivity::Possible};
        const auto r = rig.run();
        const auto& d = r.detail;
        constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                            C::Invalidated,C::CleanupError,C::TransferError};
        const bool launch = !direct && n > 2 && n%4 == 0 && k;
        const bool poll = !direct && n > 2 && n%4 == 1;
        const unsigned slot = direct || n <= 2 ? n-1 : 2+(n-3)/4;
        const unsigned failed = slot + unsigned(p.first() && slot >= 23);
        const auto phase = n <= 2 ? Phase::SystemRead : direct ? Phase::DirectRead : csr[(n-3)%4];
        const auto& frame = frames[n-1];
        std::size_t prior{};
        for (unsigned i = 0; i < n-1; ++i) prior += frames[i].size();
        const auto sent = !k || k == 6 ? 0u : frame.size() - unsigned(k == 1);
        const auto received = k == 2 ? 0u : sent;
        check(d.operation == Operation::DiagnosticRead && d.phase == phase &&
              d.space == (direct && n > 2 ? RegisterPath::EscDirect : RegisterPath::System) &&
              d.offset == 256u*(frame[1] & 0x3Fu) + frame[2] &&
              d.attempt.requested == frame.size() && d.attempt.sent == sent &&
              d.attempt.received == received && d.sent == prior + sent && d.received == prior + received &&
              d.attempt.deviceEffectPossible == (k != 0) && d.deviceEffectPossible == (n > 1 || k != 0),
              "failed frame and cumulative wire progress");
        check(d.code == codes[k] && d.attempts == n && m.log.size() == n && r.index == failed &&
              r.snapshot.generation == generation && !r.snapshot.pdiError() &&
              m.bus.sessions == n - unsigned(!k) && flags(d.open,launch || poll,launch,k >= 5) &&
              d.cleanupError == (k >= 5 ? -6 : 0) && d.nativeError == (k == 6 ? -12 : k ? 0 : -9) &&
              d.attempt.lateReturn() == (k == 3) && d.attempt.generationChanged == (k == 4),
              "exact fault, progress and recovery flags");
        if (k == 2 && launch) check(!m.log.empty() && m.log.back().launched,"accepted command with lost reply");
        if (k == 2 && n == (direct ? 3u : 5u))
            check(!m.log.empty() && m.log.back().coreRead && (m.core[0x110] & 2) &&
                  r.snapshot.samples[2].state == State::Failed,"lost first poll after watchdog reload");
        for (unsigned i = 0; i < std::size(reads); ++i) {
            const auto state = absent(p,3,i) ? State::Unavailable :
                i < failed ? State::Stale : i == failed ? State::Failed : State::Unread;
            const auto& v = r.snapshot.samples[i];
            check(v.state == state && (state == State::Stale || !v.raw),"partial evidence");
        }
        if (failed) check(r.snapshot.samples[0].raw == ((Word{p.map.part} << 16) | 0x1234),"retain stale ID");
        if (n == 1 && !k) {
            check(rig.owner.state() == AccessState::Ready,"silent refusal");
            continue;
        }
        check(rig.owner.state() == (k == 4 ? AccessState::Closed : AccessState::Uncertain) &&
              rig.run().detail.code == C::NotReady && m.log.size() == n,"no replay");
        if (k >= 5) m.release();
        if (m.busy()) {
            Session completed{};
            m.advanceCsr(completed);
        }
        check(rig.owner.startup(m.bus.nowUs + deadline,{2,1,1}).detail.code == C::Success,
              "revalidate after bus and engine recovery");
    }
}

void boundaries(Part p) {
    Rig rig(p);
    auto& m = rig.m;
    unsigned callbacks{};
    m.hooks.observing = [&] { ++callbacks; };
    check(rig.work.startSnapshot(deadline,0).detail.code == C::InvalidRequest &&
          !callbacks && m.log.empty(),"no callbacks on zero polls");
    unsigned bytes{};
    for (const auto& frame : wire(p,0,40000000,1)) bytes += unsigned(frame.size());
    const auto minimum = (bytes+4)/5;
    check(rig.work.startSnapshot(m.bus.nowUs + minimum,1).detail.code == C::Deadline &&
          m.log.empty() && rig.owner.state() == AccessState::Ready,"reserve full minimum before first CS");
    bool nested{};
    m.hooks.selected = [&] {
        nested = true;
        check(rig.work.check().detail.code == C::Busy &&
              rig.work.startSnapshot(deadline,1).detail.code == C::Busy,"callback reentry");
    };
    check(rig.finish(rig.work.startSnapshot(m.bus.nowUs + minimum+1,1)).detail.code == C::Success &&
          nested,"frozen clock exact wire margin");
    m.hooks.selected = {};

    Rig stalled(p);
    stalled.m.stuck = true;
    const auto busy = stalled.run(3);
    check(busy.detail.code == C::NotReady && busy.detail.attempts == 7 &&
          flags(busy.detail.open,true) && busy.lastCommand == 0xC0010140u,"poll exhaustion");

    Rig changed(p);
    changed.m.fault(7).corruptReply = 0;
    const auto lost = changed.run();
    check(lost.detail.code == C::Invalidated && lost.detail.attempts == 7 &&
          flags(lost.detail.open) && lost.index == 3,"changed idle echo");

    Rig other(p);
    {
        Work interrupted(rig.owner);
        auto r = interrupted.startSnapshot(deadline,1);
        r = interrupted.check();
        r = interrupted.check();
        check(r.detail.code == C::Pending && flags(r.detail.open,true) &&
              other.run().detail.code == C::Success,"second controller independent");
    }
    check(rig.owner.state() == AccessState::Uncertain,"abandoned pass");

    for (unsigned index : {2u,3u,4u,5u,6u,7u,8u,9u,10u,12u,13u}) {
        Rig mismatch(p);
        mismatch.m.core[reads[index].address] ^= 1;
        const auto r = mismatch.run();
        check(r.detail.code == (index == 3 ? C::NotReady : C::ConfigurationMismatch) &&
              r.index == index && r.snapshot.samples[index].state == State::Stale &&
              r.snapshot.samples[index+1].state == State::Unread &&
              mismatch.owner.state() == AccessState::Uncertain,"startup contradiction");
    }
    Rig wrong(p);
    wrong.m.core[0xE02] ^= 1;
    check(wrong.run().detail.code == C::WrongDevice,"Product ID contradicts host");
    Rig revision(p);
    revision.m.revision ^= 1;
    check(revision.run().detail.code == C::WrongRevision && revision.m.log.size() == 1,"host revision");
    const auto last = wire(p,3,40000000,1).size();
    for (bool reset : {false,true}) {
        Rig publication(p,3);
        unsigned after{};
        publication.m.hooks.observing = [&] {
            if (publication.m.log.size() == last && ++after == 2) {
                if (reset) publication.m.reset();
                else publication.m.bus.nowUs = deadline;
            }
        };
        const auto r = publication.run();
        const auto& a = r.detail.attempt;
        check(r.detail.code == (reset ? C::Invalidated : C::Deadline) && r.index == 33 &&
              a.generationChanged == reset && a.deadlineAfterReturn == !reset && !a.lateReturn() &&
              r.snapshot.samples[32].state == State::Stale && !r.snapshot.pdiError() &&
              r.snapshot.samples[33].state == State::Failed && flags(r.detail.open) &&
              publication.owner.state() == (reset ? AccessState::Closed : AccessState::Uncertain),
              "reset or deadline after timely final DATA");
    }
    Rig dropped(p,3);
    dropped.m.fault(last).corruptReply = 0x30;
    const auto r = dropped.run();
    check(r.detail.code == C::NotReady && r.snapshot.samples[33].state == State::Stale &&
          r.snapshot.samples[33].raw == 0x30 && dropped.owner.state() == AccessState::Uncertain,
          "PDI operational lost on final DL sample");
}
} // namespace

int main() {
    layouts();
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,[](Part q) {
            for (Byte mode = 0; mode < 4; ++mode) exact(q,mode,q.rate.hz);
            arbitration(q);
        });
        for (Byte mode = 0; mode < 4; ++mode)
            for (Word hz : {10000000u,12000000u}) exact(p,mode,hz);
        arbitration(p);
        faults(p);
    }
#endif
    for (auto p : parts) {
        for (Byte mode = 0; mode < 4; ++mode) {
            if (p.first() && mode == 1) continue;
            for (Word hz : {20000000u,30000000u,30000001u,40000000u,80000000u}) exact(p,mode,hz);
        }
        race(p);
        faults(p);
        boundaries(p);
    }
    return failures ? 1 : 0;
}
