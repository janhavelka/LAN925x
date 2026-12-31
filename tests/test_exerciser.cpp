#include "Exerciser.h"
#include "Campaign.h"
#include "OptionCampaign.h"
#include "IrqModel.h"
#include "SpiVectors.h"

#include <cstdio>
#include <string>
#include <vector>

namespace {
using namespace lan925x;
using namespace lan925x::examples;
using namespace bringup;
using fixture::Byte;
using fixture::Bytes;

unsigned failures{};
void check(bool good, const char* what) {
    if (!good && ++failures < 20) std::fprintf(stderr, "FAIL: %s\n", what);
}

struct Part {
    Device device;
    fixture::Map map;
    bool direct() const { return map.pdi == 0x82; }
};
constexpr Part parts[]{{Device::Lan9252,fixture::compat52}, {Device::Lan9253,fixture::compat53},
                       {Device::Lan9254,fixture::compat54}};

Fixture declaration(Part p, bool fast) {
    return {{{p.device,SpiPdi(p.map.pdi),0x1234,0,
              p.direct() ? 10'000'000u : fast ? 40'000'000u : 20'000'000u,
              40'000'000,true},12,11,13,10},
            p.device == Device::Lan9252 ? StartupBoard{0x5678,0,1} : StartupBoard{0x5678,0,1,0},
            17,64,{8,false},{9,true},true,true,true,false,false,true,IrqPin::OpenDrainLow,3};
}

struct Backend {
    fixture::IrqModel model;
    int khz{};
    unsigned selects{}, releases{}, acquisitions{}, deny{};
    std::int64_t first{-1}, until{100000};
    SpiTransfer transfer{};
    bool timeWire{};

    explicit Backend(Part p) : model(p.map) {}
    int begin(const Board& b) { khz = static_cast<int>(b.profile.clockHz / 1000); return 0; }
    int frequencyKHz(int& actual) const { actual = khz; return 0; }
    SpiObservation observe() const { return {model.bus.nowUs,model.generation}; }
    int acquire() {
        model.bus.advance(1);
        return ++acquisitions == deny ? -71 : 0;
    }
    int select(bool low) {
        if (low && !selects++) first = model.bus.nowUs;
        if (!low) ++releases;
        return 0;
    }
    void delayUs(unsigned us) { model.bus.advance(us); }
    int start(const Byte* tx, Byte* rx, std::size_t n) {
        if (timeWire) model.elapsed = static_cast<std::int64_t>((n + 4) / 5); // 40 MHz
        const auto spi = model.port();
        transfer = spi.exchange(spi.context,tx,rx,n,until);
        return 0;
    }
    SpiTransfer finish() const { return transfer; }
    int release() const { return 0; }
};

struct Rig {
    Fixture config;
    Backend sdk;
    Port<Backend> owner{sdk};
    Monitor<Backend> monitor;
    fixture::IrqModel& m{sdk.model};
    Rig(Part part, bool fast, bool start = true, bool fresh = false)
        : config(declaration(part,fast)), sdk(part), monitor(owner,config) {
        if (fresh) m.generation = 0;
        check(admitted(&config) && !owner.open(config.board), "declared");
        if (start) {
            check(monitor.startup().code == OperationCode::Success, "startup");
            sdk.selects = sdk.releases = sdk.acquisitions = 0;
            m.log.clear();
        }
    }
    Dispatch poll(Edges batch = {}) {
        sdk.until = m.bus.nowUs + 4000;
        return monitor.service(batch, m.bus.nowUs, [&](bool& irq, bool& sync) {
            irq = m.asserted();
            sync = false;
        });
    }
    void raise() {
        m.enabled = irq::timer;
        m.config = 256;
        m.latched |= irq::timer;
    }
};

void admission() {
    check(selectMode(nullptr,"console") == Mode::Offline, "no board");
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    auto probeOnly = declaration(parts[1],false);
    probeOnly.board.profile.pdi = SpiPdi::Beckhoff;
    probeOnly.board.beckhoff = BeckhoffPortSettings{0,false,false,1000};
    check(valid(probeOnly.board), "Beckhoff probe declaration");
    for (auto line : {"console","monitor","monitor ARM","bench CONFIRM"})
        check(selectMode(&probeOnly,line) == Mode::Offline, "Beckhoff is probe-only on this example");
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    auto scaled = declaration({Device::Lan9254,fixture::direct54},false);
    scaled.board.profile.setConfig = true;
    check(!admitted(&scaled),"static exerciser cannot issue SETCFG");
    fixture::ChipModel chip(fixture::direct54);
    scaled.board.profile.setConfig = false;
    scaled.board.profile.directWait = DirectWait::Pause;
    scaled.board.profile.segments = chip.segments(WaitPin::None);
    check(!admitted(&scaled),"static exerciser excludes segmented commands");
#endif
    for (unsigned i = 0; i < 11; ++i) {
        auto f = declaration(parts[1],true);
        switch (i) {
        case 0: f.board.sck = f.board.mosi; break;
        case 1: f.sync.pin = f.board.miso; break;
        case 2: f.irq.pin = 22; break;
        case 3: f.irq.pin = f.sync.pin; break;
        case 4: f.sync.pin = -1; break;
        case 5: f.board.profile.clockHz = 30'000'000; break;
        case 6: f.board.profile.externalEepromDefaults = false; break;
        case 7: f.startup.siliconRevision.reset(); break;
        case 8: f.verified = false; break;
        case 9: f.words = 0; break;
        case 10: f.board.profile.pdi = SpiPdi::Direct; break;
        }
        for (auto line : {"console","monitor","bench CONFIRM"})
            check(selectMode(&f,line) == Mode::Offline, "reject before open");
    }
    auto f = declaration(parts[2],true);
    check(selectMode(&f,"monitor ARM") == Mode::Arm, "explicit arm");
    f.irq.activeHigh = true;
    check(selectMode(&f,"monitor ARM") == Mode::Offline, "inconsistent polarity");
    f.drive = IrqPin::Disabled;
    check(selectMode(&f,"monitor ARM") == Mode::Offline, "unverified drive");
    for (auto line : {"","1 validate","bench","bench confirm","console ","monitor!"})
        check(selectMode(&f,line) == Mode::Offline, "exact request required");
    check(selectMode(&f,"monitor") == Mode::Monitor && selectMode(&f,"console") == Mode::Console &&
          selectMode(&f,"bench CONFIRM") == Mode::Bench, "explicit modes");
}

void arming(Part part, bool fast) {
    Rig r(part,fast);
    auto& m = r.m;
    m.latched |= irq::timer;
    check(!r.poll().timerCleared && !m.config && !m.enabled && !m.asserted(),
          "monitor alone leaves the gate and masked timer untouched");
    m.log.clear();
    const auto result = r.monitor.arm();
    check(result.sources.code == OperationCode::Success && result.gate.code == OperationCode::Success &&
          m.asserted() && m.log.size() == 3 &&
          m.log[1].requested == Bytes{2,Byte(part.direct() ? 0x30 : 0),92,1,0,8,0} &&
          m.log[2].requested == Bytes{2,Byte(part.direct() ? 0x30 : 0),84,0,1,0,3} && r.poll().timerCleared,
          "arm from cold configuration then service");
    for (unsigned index : {2u,3u}) {
        Rig lost(part,fast);
        lost.m.fault(index).loseAfter = 0;
        const auto setup = lost.monitor.arm();
        const auto& d = index == 2 ? setup.sources : setup.gate;
        check(d.code != OperationCode::Success && d.open.writePossiblyCommitted &&
              lost.m.log.size() == index && bool(lost.m.config) == (index == 3) &&
              (index == 2 ? setup.gate.operation == Operation::None :
                            setup.sources.code == OperationCode::Success),
              "lost setup reply stops at the uncertain write");
    }
    Rig denied(part,fast);
    denied.sdk.deny = 3;
    const auto partial = denied.monitor.arm();
    check(partial.sources.code == OperationCode::Success && partial.sources.attempts == 2 &&
          partial.sources.sent == (fast ? (part.device == Device::Lan9252 ? 15u : 16u) : 14u) &&
          partial.gate.code == OperationCode::TransferError && partial.gate.nativeError == -71 &&
          !partial.gate.deviceEffectPossible && !partial.gate.sent && denied.m.enabled == 0x80001 &&
          !denied.m.config && denied.m.log.size() == 2, "source update retained on gate refusal");
}

void continuous() {
    WakeBurst burst;
    Edges pending;
    unsigned pauses{};
    for (int i = 1; i <= 12; ++i) {
        pending.signal(true,i*10);
        const bool pause = burst.pause(true);
        if (pause) {
            ++pauses;
            pending.signal(false,i*10+1);
        }
        const auto batch = pending.take();
        check(pause == (i%4 == 0) && batch.syncUs == i*10 &&
              batch.irqUs == (pause ? i*10+1 : -1) && batch.count == (pause ? 2u : 1u),
              "bound wake burst without losing pending inputs");
    }
    check(pauses == 3 && !burst.pause(true) && !burst.pause(true) && !burst.pause(false) &&
          !burst.pause(true) && !burst.pause(true), "timeout breaks burst");
}

void inputFaults(Part part, bool fast) {
    Rig expired(part,fast);
    const auto ownerTime = expired.m.bus.nowUs;
    expired.m.bus.advance(4000);
    const auto stale = expired.monitor.service({},ownerTime,[](bool&,bool&) {
        check(false, "expired dispatch must not sample inputs");
    });
    check(!stale.complete() && stale.inputs.deadlineReached && !stale.calls &&
          stale.firstCsUs == -1 && expired.m.log.empty(), "dispatch expired before first CS");
    for (int fault : {0,1,2,3}) {
        Rig r(part,fast);
        r.raise();
        const auto now = r.m.bus.nowUs;
        const auto d = r.monitor.service({},now,[&](bool& irq, bool&) {
            irq = true;
            if (fault == 0 || fault == 3) r.m.bus.nowUs = now+4000;
            if (fault == 1 || fault == 3) ++r.m.generation;
            if (fault == 2) --r.m.bus.nowUs;
        });
        check(!d.complete() && d.last.code == OperationCode::Success && d.timerCleared &&
              d.inputs.deadlineReached == (fault == 0 || fault == 3) &&
              d.inputs.generationChanged == (fault == 1 || fault == 3) &&
              d.inputs.invalidTime == (fault == 2) && d.passes == 1 && d.calls == (part.direct() ? 11u : 23u) &&
              r.m.log.size() == d.calls, "failed input sample retains clear and stops before next pass");
    }
}

void notifications(Part part, bool fast) {
    Rig r(part,fast);
    auto& m = r.m;
    r.raise();
    check(m.asserted(), "already asserted");
    const auto d = r.poll();
    check(d.complete() && d.passes == 1 && d.timerCleared &&
          !d.edges.count && d.calls == (part.direct() ? 11u : 23u) && d.initialIrq == 0x40080000 &&
          d.residualIrq == 0x40000000 && !m.asserted(), "initial level serviced without edge");
    check(d.firstCsUs == r.sdk.first && d.firstCsUs > d.ownerUs && !d.exhausted, "first CS sample");
    const bool first = part.device == Device::Lan9252;
    const auto read = [&](Byte hi, Byte lo) -> Bytes {
        if (part.direct()) return {3,0x30,lo,0,0,0,255};
        if (!fast) return {3,hi,lo,0,0,0,Byte(first ? 0 : 255)};
        if (first) return {11,hi,lo,0,0,0,0,0};
        return {11,hi,lo,4,0,0,0,0,0};
    };
    std::vector<Bytes> frames{read(0,84), read(0,92), read(0,88),
                              {2,Byte(part.direct() ? 0x30 : 0),88,0,0,8,0}};
    for (Byte low : {Byte{4},Byte{32},Byte{4},Byte{32}}) {
        if (part.direct()) frames.push_back(fixture::directFrame(0x200u+low,4));
        else frames.insert(frames.end(), {read(3,4), {2,3,4,low,2,4,192}, read(3,4), read(3,0)});
    }
    frames.insert(frames.end(), {read(0,84), read(0,92), read(0,88)});
    check(m.log.size() == frames.size() && r.sdk.selects == frames.size() &&
          r.sdk.selects == r.sdk.releases, "CS per frame");
    for (std::size_t i = 0; i < m.log.size() && i < frames.size(); ++i)
        check(m.log[i].requested == frames[i] && m.log[i].miso.size() == frames[i].size() &&
              m.log[i].released && !m.log[i].coreWrite, "exact service frames");

    Edges pending;
    const auto time = m.bus.nowUs;
    pending.signal(false,time);
    pending.signal(true,time+1);
    pending.signal(false,time+2);
    m.bus.advance(5);
    const auto batch = pending.take();
    m.hooks.selected = [&] { if (!pending.count) pending.signal(true,m.bus.nowUs); };
    const auto wake = r.poll(batch);
    check(wake.edges.count == 3 && wake.edges.irqUs == time && wake.edges.syncUs == time+1 &&
          wake.ownerUs == time+5 && wake.firstCsUs == time+6 && wake.calls == frames.size()-1 &&
          pending.take().count == 1 && !pending.count, "coalescing and edge during service");
    m.hooks.selected = {};
    r.raise();
    m.config = 0; // No physical edge. Fallback must poll the chip anyway.
    m.bus.advance(50000);
    check(r.poll().timerCleared && m.latched == irq::ready, "lost edge");
    // A second wrap between acknowledgement and recheck must be
    // observed even with a disconnected pin and a single wakeup.
    r.raise();
    m.log.clear();
    m.hooks.selected = [&] { if (m.log.size() == 5) m.latched |= irq::timer; };
    const auto again = r.poll();
    check(again.passes == 2 && !again.exhausted && again.calls == 2*frames.size() &&
          m.log.size() == again.calls && m.log[3].requested == frames[3] && m.log[frames.size()+3].requested == frames[3] &&
          m.latched == irq::ready, "repeat only on newly observed timer cause");
    m.hooks.selected = {};
    m.core[0x220] = 4;
    m.core[0x204] = 0;
    const auto residual = r.poll();
    check(residual.passes == 2 && residual.calls == 2*(frames.size()-1) && residual.exhausted &&
          residual.initialAl == 4 && residual.residualAl == 4 && m.core[0x220] == 4,
          "masked SYNC retained through pass exhaustion");
    m.core[0x220] = 0;
    check(!r.poll().exhausted, "later poll after residual work");
}

void interrupted(Part part, bool fast) {
    for (int fault = 0; fault < 6; ++fault) {
        Rig r(part,fast);
        r.raise();
        auto& f = r.m.fault(4);
        switch (fault) {
        case 0: r.sdk.deny = 4; break;
        case 1: f.stopAfter = 4; break;
        case 2: f.loseAfter = 3; break;
        case 3: f.lateAfter = 7; break;
        case 4: f.resetAfter = 7; break;
        case 5: f.releaseAfter = 7; break;
        }
        const auto d = r.poll();
        const auto& result = d.last;
        check(result.code != OperationCode::Success && result.operation == Operation::IrqClear &&
              !d.timerCleared && d.calls == 4 && d.passes == 1 &&
              r.sdk.selects == (fault ? 4u : 3u) && r.sdk.selects == r.sdk.releases,
              "no replay after interrupted W1C");
        check(!result.open.csrCommandOutstanding && !result.open.fifoEngineActive &&
              !result.open.bufferPossiblyOpened && !result.open.eepromClaimUnresolved &&
              !result.open.eepromCommandOutstanding && !result.open.miiClaimUnresolved &&
              !result.open.miiCommandOutstanding, "no indirect obligations on host clear");
        check(result.open.busNotReleased == (fault == 5) && !result.open.transferNotRetired &&
              result.open.writePossiblyCommitted == (fault != 0) &&
              result.attempt.lateReturn() == (fault == 3) &&
              result.attempt.generationChanged == (fault == 4), "recovery flags");
        if (fault == 2) check(!(r.m.latched & irq::timer) && result.received == 3, "lost after clear");
    }
}

void bench() {
    constexpr Byte frame[]{3,0,100,0,0,0,0};
    Rig invalid(parts[0],false,false);
    invalid.m.bus.nowUs = -1;
    const auto clock = invalid.monitor.benchFrame(frame);
    check(clock.timing.invalidTime && !clock.attempted && !clock.complete &&
          invalid.m.log.empty(), "invalid raw clock stops before CS");
    Rig open(parts[0],false);
    check(!open.monitor.benchFrame(frame).attempted && open.m.log.empty(), "open refusal");
    Rig other(parts[0],false,false);
    other.m.fault(2).releaseAfter = 7;
    const auto failed = other.monitor.benchFrame(frame);
    check(failed.complete && failed.validation.open.busNotReleased && other.m.log.size() == 2 &&
          !other.monitor.benchFrame(frame).attempted && open.m.log.empty(),
          "startup failure kept separately, no repeat or cross-controller effect");
    for (unsigned failure = 0; failure < 8; ++failure) {
        Rig r(parts[0],false,false);
        auto& f = r.m.fault(1);
        switch (failure) {
        case 1: r.sdk.deny = 1; break;
        case 2: f.stopAfter = 1; break;
        case 3: f.loseAfter = 6; break;
        case 4: f.releaseAfter = 7; break;
        case 5: f.lateAfter = 7; break;
        case 6: f.resetAfter = 7; break;
        case 7: f.resetAfter = f.lateAfter = f.releaseAfter = 7; break;
        }
        const auto result = r.monitor.benchFrame(frame);
        check(result.timing.deadlineReached == (failure == 5 || failure == 7) &&
              result.timing.generationChanged == (failure == 6 || failure == 7) &&
              !result.timing.invalidTime && bool(result.wire.cleanupError) == (failure == 4 || failure == 7),
              "independent raw frame observations");
        if (!failure) {
            check(result.complete && result.validation.code == OperationCode::Success &&
                  r.m.log.size() == 52 && r.m.log.front().requested == Bytes{3,0,100,0,0,0,0} &&
                  result.wire.received == 7 && result.rx[3] == 0x21, "one frame then full startup");
        } else {
            check(!result.complete && result.validation.operation == Operation::None &&
                  r.sdk.selects == (failure == 1 ? 0u : 1u), "isolate on raw failure");
        }
        const auto n = r.sdk.acquisitions;
        check(!r.monitor.benchFrame(frame).attempted && r.sdk.acquisitions == n, "one-shot");
    }
}

// Run the actual campaign dispatcher and terminal formatter over the chip
// model. The replay test imports these lines without opening a device.
void campaignReplay() {
    const Settings settings{PinPackage::Tqfp80,1,0,8,2000,1500,400,1000};
    const auto run = [&](const char* name, Trial t, Rig& r) {
        std::printf("trial %s\n",name);
        r.sdk.until = 10000000;
        const auto result = campaign::execute(r.owner.port(),r.config,settings,t,
            [&](unsigned us) {
                r.m.bus.advance(us);
                r.m.advanceTimers(25ull * us);
                if (t.action == Action::Remap) r.m.core[0x801] = 17;
                if (t.action == Action::Repeat) r.m.core[0x806] = 1;
                if (t.action == Action::Rollover) {
                    r.m.systemNs = 0x800000000ULL + 600000;
                    r.m.captureReceive({600000,0,0},0);
                }
                if (t.action == Action::Link) {
                    r.m.setPhyLink(2,false);
                    r.m.setPhyLink(2,true);
                }
            }, [&](unsigned, unsigned us) { r.m.bus.advance(us); return true; });
        bringup::report(result);
        return result;
    };
    {
        Rig r(parts[2],true,false,true);
        r.config.startup.chipMode = 3;
        r.config.campaignStraps = 0xC3;
        r.m.setStrapInputs(0xC3);
        r.m.reset();
        r.m.generation = 0;
        r.m.core[0x301] = 99; // External port, never the counter for connector A.
        r.m.core[0x305] = 5;
        r.m.setPhyLink(2,true);
        r.m.phys[2][1] = 36;
        r.m.phys[2][31] = 0x1058;
        check(run("link-0",{Action::Link,0},r).code == OperationCode::Success, "mode 11 PHY A");
    }
    {
        Rig r(parts[2],true,false,true);
        r.m.core[0x500] = 1;
        r.m.eeprom.resize(128);
        r.m.eeprom[4] = 100;
        r.m.eeprom[6] = 1;
        check(run("eeprom-2",{Action::Eeprom,2},r).code == OperationCode::Success &&
              r.m.eepromReads == 1 && !r.m.core[0x501], "one commanded read and release");
    }
    for (bool sending : {false,true}) for (unsigned scenario = 0; scenario < 4; ++scenario) {
        const bool mailbox = scenario == 1 || scenario == 2;
        const bool overrun = scenario == 3;
        if (sending && overrun) continue;
        Rig r(parts[2],true,false,true);
        auto& m = r.m;
        check(m.configureBuffer(0,4096,16,mailbox,!sending),"setup manager");
        m.core[0x601] = 32;
        m.core[0x604] = 16;
        m.core[0x607] = 7;
        m.core[0x609] = 16;
        m.core[0x60b] = Byte(sending ? 1 : 2);
        m.core[0x60c] = 1;
        Bytes expected(16);
        for (unsigned i = 0; i < 16; ++i) expected[i] = Byte(31 + 17 * i);
        const auto& bank = m.buffers[0];
        unsigned indices[3]{};
        if (overrun) {
            Bytes first(16, 17), second(16, 34);
            check(m.networkAccess(0,true,0,first), "publish first image");
            indices[0] = bank.latest;
            check(m.networkAccess(0,true,0,second), "publish second image");
            indices[1] = bank.latest;
        }
        if (!sending) check(m.networkAccess(0,true,0,expected),"master publish");
        indices[2] = bank.latest;
        auto name = overrun ? "overrun" :
                    scenario == 2 ? (sending ? "mailbox-out-partial" : "mailbox-in-partial") :
                    mailbox ? (sending ? "mailbox-out" : "mailbox-in") :
                              (sending ? "buffer-out" : "buffer-in");
        const auto d = run(name,{Action::Manager,mailbox,sending,scenario >= 2},r);
        check(d.code == OperationCode::Success && !d.open.bufferPossiblyOpened, "handoff closed");
        if (overrun) {
            check(bank.writes == 3 && bank.reads == 1 && bank.consumer == bank.latest,
                  "only the latest publication consumed once");
            std::printf("peer %u %u %u %u\n",indices[0],indices[1],indices[2],unsigned(bank.consumer));
        }
        if (sending) {
            Bytes received(16);
            check(m.networkAccess(0,false,0,received) && expected == received,"master receives complete image");
        }
        if (!sending && scenario == 0)
            check(run("remap",{Action::Remap},r).code == OperationCode::InvalidRequest,"revoke after map change");
    }
    struct Example { const char* name; Trial trial; };
    constexpr Example examples[]{
        {"probe-cold",{Action::Probe}}, {"probe-no-edge",{Action::Reject}},
        {"blocking-mismatch",{Action::Startup,0,1}}, {"stepped-warm",{Action::Startup,1}},
        {"lower-range",{Action::Range,8191}}, {"lower-write-1001-64",{Action::Fifo,4097,64,1}},
        {"pdi-expiry",{Action::Refresh,1}}, {"process-expiry",{Action::Refresh,0}},
        {"free-run",{Action::FreeRun}}, {"gpt",{Action::Timer}}, {"wrong-port",{Action::WrongPort}},
        {"forbidden-pin",{Action::Pin,2}}, {"owner-conflict",{Action::Eeprom}},
        {"repeat",{Action::Repeat}}, {"load-write-64",{Action::Load,64,1}},
        {"load-read-256",{Action::Load,256,0}},
        {"user-ram",{Action::UserRam}}, {"al",{Action::Al}},
        {"led",{Action::Pin}}, {"gpo",{Action::Pin,1}},
        {"rollover",{Action::Rollover}}, {"difference-behind",{Action::Difference}},
        {"ch0-pulse",{Action::Pulse}}, {"ch0-ack",{Action::Pulse,0,0,1}},
        {"ch1-pending",{Action::Latch,1}},
        {"clock-09a0",{Action::ClockWrite,6,1000000}}, {"clock-0981",{Action::ClockWrite,8,1}},
#if LAN925X_ENABLE_CLOCK_CONTROLS
        {"clock-0920",{Action::ClockWrite,1,1000}},
#endif
#if LAN925X_ENABLE_SYNC_START
        {"start-owner-0",{Action::Start}}, {"start-owner-1",{Action::Start,1}},
#endif
#if LAN925X_ENABLE_UPPER_FIFO_WINDOW
        {"upper-alias",{Action::Alias}},
#endif
#if LAN925X_ENABLE_IRQ_CLOCK_TEST
        {"irq-crystal",{Action::IrqClock}},
#endif
        {"fault-chip",{Action::Reset,0}}, {"fault-core",{Action::Reset,2}},
        {"fault-phy-a",{Action::Reset,3}}, {"fault-phy-b",{Action::Reset,4}},
        {"fault-digital",{Action::Reset,1}},
    };
    for (const auto& e : examples) {
        Rig r(parts[2],true,false,true);
        r.m.core[0x806] = 3;
        auto& m = r.m;
        const auto action = e.trial.action;
        if (action == Action::Load) {
            r.sdk.timeWire = true;
            for (unsigned i = 0; i < e.trial.a; ++i) m.ram[256+i] = Byte(31 + 17*i);
        }
        if (action == Action::UserRam)
            for (unsigned i = 0; i < 4; ++i) m.core[4092+i] = Byte(1 + i*34);
        if (action == Action::Al) check(m.requestAl(2), "master AL request");
        if (action == Action::Pin) m.core[0x152] = 1;
        if (action == Action::Rollover) {
            m.systemNs = 0x800000000ULL - 500000;
            m.captureReceive({0xFFFFFFFFu-399999,0,0},0);
        }
        if (action == Action::Difference) m.core[0x92C] = 100;
        if (action == Action::Pulse) {
            m.core[0x151] = 4;
            m.core[0x9A0] = 0x40;
            m.core[0x9A1] = 0x42;
            m.core[0x9A2] = 0x0F;
            m.core[0x982] = e.trial.c ? 0 : 100;
            m.pulse(0);
        }
        if (action == Action::Latch) {
            m.core[0x980] = 0x20;
            m.core[0x9A9] = 1;
            m.latchLevel(1,true,1020);
            m.latchLevel(1,false,1070);
            m.latchLevel(1,true,1120);
        }
        if (action == Action::Start) m.core[0x980] = Byte(e.trial.a);
        if (action == Action::ClockWrite) m.core[0x980] = Byte(e.trial.a >= 6);
        const auto outcome = run(e.name,e.trial,r);
        if (action == Action::Load) {
            check(outcome.code == OperationCode::Success, "loaded samples completed");
            for (const auto& frame : m.log)
                std::printf("capture %lld %lld %u\n", static_cast<long long>(frame.selectedUs),
                            static_cast<long long>(frame.retiredUs), unsigned(frame.clocked));
        }
        if (action == Action::Pulse)
            check(m.releases[0] == e.trial.c, "acknowledge only the zero-length pulse");
        if (action == Action::Latch)
            check(m.edgeReads[2] == 1, "one consume for two pending edges");
        if (e.trial.action == Action::Refresh) {
            unsigned reads{};
            for (const auto& frame : r.m.log) {
                const auto& tx = frame.requested;
                if (tx == Bytes{2,3,4,16,1,2,192}) ++reads;
            }
            check(reads == (e.trial.a ? 2u : 13u), "only startup and declared watchdog accesses");
        }
        if (e.trial.action == Action::Reset) {
            ++r.m.generation;
            check(outcome.code == OperationCode::Success && r.owner.afterReset(r.m.generation),
                  "advance after reset");
            std::printf("generation %lu\n",static_cast<unsigned long>(r.m.generation));
            bringup::report(r.monitor.startup());
        }
    }
}

// Two chips that differ only in the declared connection of GPIO1.
void pinExclusion(Part part, bool fast) {
    const PinPackage package = part.device == Device::Lan9254 ? PinPackage::Tqfp80 : PinPackage::Qfn64;
    const GpioRouting excluded{package,1,1,0}, connected{package,3,1,0};
    const auto request = [&](GpioRouting route, bool driven) {
        Rig r(part,fast,false);
        r.m.core[0x152] = 1;
        r.m.core[0xF10] = 1;
        Controller chip(r.owner.port(),r.config.board.profile,r.config.startup);
        check(chip.startup(r.m.bus.nowUs + 2000,{2,1,1}).detail.code == OperationCode::Success, "pin startup");
        r.m.log.clear();
        const auto result = campaign::secondGpo(chip,route,r.m.bus.nowUs + 32000);
        check(result.operation == Operation::GpoWrite && r.m.log.empty() == !driven &&
              r.m.core[0xF10] == (driven ? 3 : 1), "GPO request effect");
        return result.code;
    };
    check(request(excluded,false) == OperationCode::InvalidRequest, "excluded GPIO1 refused without traffic");
    check(request(connected,true) == OperationCode::Success, "connected GPIO1 accepted and driven");

    // The campaign sends its refusal on a closed controller without a bus. A
    // driver that ignored the exclusion would stop there with another code.
    campaign::SilentPort none;
    Rig r(part,fast,false);
    Controller isolated(none.spi(r.config.board),r.config.board.profile,r.config.startup);
    check(campaign::secondGpo(isolated,excluded,32000).code == OperationCode::InvalidRequest &&
          campaign::secondGpo(isolated,connected,32000).code == OperationCode::NotReady && !none.calls,
          "neither request reaches the silent port");
    r.m.core[0x152] = 1;
    r.m.core[0xF10] = 1;
    const auto outcome = campaign::execute(r.owner.port(),r.config,{package,1,0,3,2000,1500,400,1000},
        {Action::Pin,2},[](unsigned) {},[](unsigned,unsigned) { return false; });
    check(outcome.operation == Operation::GpoWrite && outcome.code == OperationCode::InvalidRequest &&
          r.m.core[0xF10] == 1, "campaign refuses GPIO1 and leaves the outputs");
}

void campaignPaths() {
    constexpr Trial table[]{{}, {Action::Probe}, {Action::Startup,1}};
    check(selectTrial("17 52 2 CONFIRM",17,52,table) == 2 && !selectTrial("17 52 1 CONFIRM",17,52,table) &&
          !selectTrial("17 52 2",17,52,table) && !selectTrial("18 52 2 CONFIRM",17,52,table) &&
          !selectTrial("17 51 2 CONFIRM",17,52,table), "frozen trial request and boot");
    for (auto part : parts) for (bool fast : {false,true}) {
        pinExclusion(part,fast);
        Rig r(part,fast,false);
        const Settings settings{PinPackage::Qfn64,1,0,3,2000,1500,400,1000};
        unsigned slots{};
        const auto run = [&](Trial t) {
            return campaign::execute(r.owner.port(),r.config,settings,t,
                [&](unsigned us) { r.m.bus.advance(us); },
                [&](unsigned bus, unsigned cpu) {
                    ++slots;
                    r.m.bus.advance(cpu);
                    return bus == 400 && cpu == 1000;
                });
        };
        check(run({Action::Reject}).code == OperationCode::InvalidRequest && r.m.log.empty(),
              "over-ceiling probe has no edges");
        check(run(table[1]).code == OperationCode::Success && r.m.log.size() == 3, "campaign probe");
        {
            Rig cold(part,fast,false);
            const auto boot = cold.m.generation;
            cold.m.reset();
            cold.m.generation = boot;
            cold.m.readyLowReads = 1;
            const auto outcome = campaign::execute(cold.owner.port(),cold.config,settings,table[1],
                [](unsigned) {}, [](unsigned, unsigned) { return false; });
            check(outcome.code == OperationCode::Success && cold.m.log.size() == 5,
                  "ignored first CS and low READY both bounded");
        }
        for (auto action : {Action::Cut,Action::Fault}) {
            Rig cut(part,fast,false);
            const auto result = campaign::execute(cut.owner.port(),cut.config,settings,{action,4352,257,1},
                [](unsigned) {}, [](unsigned, unsigned) { return true; });
            const auto& burst = cut.m.log.back().requested;
            check(result.code == OperationCode::Invalidated && result.phase == OperationPhase::FifoData &&
                  result.open.fifoEngineActive && result.open.writePossiblyCommitted &&
                  result.attempts == 5 && burst.size() == 63 && burst[0] == 2 && burst[2] == 32,
                  "missed cut stops at first burst with live engine and no diagnostic");
        }
        for (bool mirror : {false,true}) {
            Rig changed(part,fast,false);
            changed.config.campaignStraps = changed.m.core[0xE04];
            if (mirror) changed.m.core[0x141] |= 1;
            else changed.m.core[0xE04] ^= 16;
            const auto result = campaign::execute(changed.owner.port(),changed.config,settings,{Action::Al},
                [](unsigned) {}, [](unsigned, unsigned) { return false; });
            check(result.code == OperationCode::ConfigurationMismatch &&
                  result.operation == Operation::CompatibilityStartup,
                  "changed strap or AL ownership stops before consumption");
        }
        check(run(table[2]).code == OperationCode::Success, "campaign startup");
        check(run({Action::Startup,0,1}).code == OperationCode::ConfigurationMismatch,
              "startup terminal mismatch code");
        check(run({Action::Range,8191}).code == OperationCode::InvalidRequest, "guarded boundary");
        for (unsigned state : {0u, 8u, 0x48u, 0x80u}) {
            const bool sending = state == 8 || state == 0x80;
            Rig bad(part,fast,false);
            auto& m = bad.m;
            check(m.configureBuffer(0,4096,16,true,!sending), "mailbox state control");
            m.core[0x601] = 32;
            m.core[0x604] = 16;
            m.core[0x607] = 7;
            m.core[0x609] = 16;
            m.core[0x60b] = sending ? 1 : 2;
            m.core[0x60c] = 1;
            m.core[0x805] |= Byte(state);
            const auto outcome = campaign::execute(bad.owner.port(),bad.config,settings,
                {Action::Manager,1,sending,1},[](unsigned) {},[](unsigned,unsigned) { return false; });
            bool fifoTraffic{};
            for (const auto& frame : m.log) {
                const auto& tx = frame.requested;
                if (tx.size() >= 3 && tx[1] == 3 && tx[2] >= 8) fifoTraffic = true;
            }
            check(!fifoTraffic && outcome.code == OperationCode::ConfigurationMismatch,
                  "empty inbound, full outbound or open mailbox refused before FIFO");
        }
        check(run({Action::Fifo,4097,257,1}).code == OperationCode::Success, "campaign refills");
        check(run({Action::Fifo,4097,257,0}).code == OperationCode::Success, "campaign read");
        check(run({Action::WrongPort}).code == OperationCode::InvalidRequest, "wrong PHY refused");
        check(run({Action::Pin,2}).code == OperationCode::InvalidRequest, "absent pin refused");
        Rig led(part,fast,false);
        auto pads = settings;
        if (part.device == Device::Lan9254) pads.package = PinPackage::Tqfp80;
        bool steady{};
        const auto indication = campaign::execute(led.owner.port(),led.config,pads,{Action::Pin,0},
            [&](unsigned us) { steady = us == 10000 && led.m.core[0x138] == 31; },
            [](unsigned, unsigned) { return false; });
        check(steady && indication.code == OperationCode::Success && !(led.m.core[0x138] & 16),
              "steady RUN during the measurement, then return to automatic");
        check(run({Action::Eeprom}).code == OperationCode::ConfigurationMismatch, "no master handoff");
        check(run({Action::Load,64,1}).code == OperationCode::Success && slots == settings.samples,
              "periodic write, competing slots and snapshot");
        check(run({Action::FreeRun}).code == OperationCode::Success, "passive counter pair");
        Rig irqRig(part,fast);
        check(irqRig.monitor.arm(irq::timer).gate.code == OperationCode::Success &&
              irqRig.monitor.stimulus(true).code == OperationCode::Success, "timer stimulus");
        irqRig.m.advanceTimers(25000);
        check(irqRig.poll().timerCleared && !irqRig.poll().timerCleared &&
              irqRig.monitor.stimulus(false).code == OperationCode::Success,
              "one timer clear and stop without reloading");
        Rig events(part,fast);
        events.m.core[0x220] = 1;
        events.m.core[0x204] = 1;
        const auto observed = events.poll();
        check(observed.exhausted && observed.residualAl == 1 && events.m.core[0x220] == 1,
              "monitor leaves AL control to owner through final recheck");
        for (const auto& frame : events.m.log) {
            const auto& tx = frame.requested;
            if (tx[0] == 2)
                check(tx.size() == 7 && tx[1] == 3 && tx[2] == 4 && tx[4] == 2 &&
                      (tx[3] == 4 || tx[3] == 32) && tx[5] == 4 && tx[6] == 192,
                      "monitor issues only mask and event reads, never a consuming recovery read");
        }
        for (bool lost : {false,true}) {
            Rig al(part,fast);
            check(al.monitor.armControl().code == OperationCode::Success &&
                  al.monitor.arm(irq::etherCat).gate.code == OperationCode::Success &&
                  al.m.requestAl(2) && al.m.asserted(), "campaign AL source armed");
            al.m.log.clear();
            // Three host reads, eight mask/event exchanges and one CSR
            // control read. Lose DATA after acknowledgement on the chip.
            if (lost) al.m.fault(15).loseAfter = 0;
            const auto response = al.poll();
            unsigned commands{};
            for (const auto& frame : al.m.log)
                commands += unsigned(frame.requested == Bytes{2,3,4,0x20,1,2,192});
            check(commands == 1 && !al.m.core[0x220] && !al.m.asserted() &&
                  (lost ? (!response.complete() && !response.control && al.m.log.size() == 15)
                        : (response.complete() && response.control == 2 && !response.residualAl)),
                  "campaign consumes AL Control once and never replays lost DATA");
        }
    }
    for (bool fifo : {false,true}) {
        Rig r(parts[0],false,false);
        const auto m = r.monitor.benchLaunch(fifo);
        const Bytes stage = fifo ? Bytes{2,3,8,0,16,4,0} : Bytes{2,3,0,232,3,0,0};
        const Bytes launch = fifo ? Bytes{2,3,12,0,0,0,128} : Bytes{2,3,4,144,9,4,128};
        check(m.complete && r.m.log.size() > 2 && r.m.log[0].requested == stage &&
              r.m.log[1].requested == launch && r.m.log[2].requested == Bytes{3,0,100,0,0,0,0}
              && !r.monitor.benchLaunch(fifo).attempted, "single closed launch then fresh probe");
    }
    for (unsigned failure : {1u,2u}) {
        Rig r(parts[0],false,false);
        r.m.fault(failure).loseAfter = 0;
        const auto result = r.monitor.benchLaunch(true);
        check(!result.complete && r.m.log.size() == failure && !r.monitor.benchLaunch(true).attempted,
              "lost stage or launch stops before startup and cannot repeat");
    }
}

void optionalControls([[maybe_unused]] bool replay = false) {
#if LAN925X_ENABLE_EEPROM_WRITE || (LAN925X_ENABLE_WAKE && LAN925X_ENABLE_POWER)
    const options::Settings settings{1,0xc0,64,48,0,0x5aa5,PinPackage::Tqfp80,1,0,nullptr};
    using Code = OperationCode;
    for (unsigned test = 0; test < 8; ++test) {
        Rig r(parts[2],false,false,true);
        auto& m = r.m;
        Controller chip(m.port(),r.config.board.profile,r.config.startup);
        const auto run = [&](Trial t) {
            return options::execute(chip,settings,t,[&] { return m.bus.nowUs; },
                [&](unsigned us) { m.bus.advance(us); });
        };
#if LAN925X_ENABLE_EEPROM_WRITE
        if (test < 4 || test >= 6) {
            if (replay && test == 1) continue; // Unexpected permission has no normal terminal record.
            if (replay) std::printf("trial %u\n",test);
            m.eeprom.resize(128);
            m.eeprom[0] = 128;
            m.core[0x500] = 1;
            m.core[0x502] |= 1;
            if (test == 0) m.core[0x500] = 0;
            if (test == 2) {
                m.storeUs = 3000;
                m.hooks.observing = [&] { m.bus.advance(1); };
            }
            if (test == 6) m.core[0x502] &= 0xfe; // Write disabled.
            if (test == 7) m.core[0x501] = 1;    // Claim already held.
            auto outcome = run({Action::Option,test == 3 ? 4u : 3u,unsigned(test < 2 || test >= 6),0});
            const Code codes[]{Code::ConfigurationMismatch, Code::Invalidated, Code::Success,
                               Code::Success, Code::Success, Code::Success, Code::NotReady, Code::Busy};
            check(m.eepromWrites == unsigned(test == 2) && m.eepromReloads == unsigned(test == 3) &&
                  outcome.code == codes[test],
                  "refusal control cannot become an EEPROM change");
            if (test == 2) check(m.eepromReads == 5, "three paced verification repeats");
            if (test == 3) {
                ++m.generation;
                if (replay) std::puts("generation 1");
                outcome = options::startup(chip,settings,m.bus.nowUs + 60000,true);
                check(outcome.code == Code::Success,
                      "new generation validates the completed reload");
            }
            if (replay) report(outcome);
        }
#endif
#if LAN925X_ENABLE_WAKE && LAN925X_ENABLE_POWER
        if (replay) continue;
        if (test == 4) {
            const auto result = run({Action::Option,5,0,57});
            check(result.code == Code::Success && (m.phys[0][0] & 0x800) &&
                  (m.phys[1][0] & 0x800) && !m.asleep && chip.state() == AccessState::Ready,
                  "D3 powers down both PHYs before entry and validates after wake");
        } else if (test == 5) {
            m.phys[0][30] = 0x100;
            const auto result = run({Action::Option,5,0,4});
            check(result.code == Code::Success && !(m.phys[0][30] & 0x3fe) &&
                  m.enabled == irq::power && (m.config & 256), "masked wake replaces the live mask");
        }
#endif
    }
#endif
}

void refusalReplay() {
#if LAN925X_ENABLE_BECKHOFF_SPI
    options::SilentPort probe;
    Board board{{Device::Lan9253,SpiPdi::Beckhoff,0x1234,1,5000000,5000000,true},12,11,13,10};
    board.beckhoff = BeckhoffPortSettings{1,false,true,1000};
    const auto result = probe.wrongInterface(board);
    check(result.operation == Operation::HostProbe && result.code == OperationCode::InvalidPort &&
          !probe.calls, "Microchip declaration rejected before any observation or CS");
    report(result);
    board.beckhoff.reset();
    check(probe.wrongInterface(board).code == OperationCode::TransferError && probe.calls,
          "same compatibility declaration reaches the inert matching port");
#endif
#if LAN925X_ENABLE_EEPROM_EMULATION
    const auto exercise = [](options::SilentPort& port, const EmulationPorts& endpoints, StartupBoard board) {
        const auto rejected = options::externalStraps(endpoints,board);
        check(rejected.operation == Operation::EmulationPoll && rejected.code == OperationCode::InvalidRequest &&
              !port.calls, "external EEPROM rejected before sampling or transfer");
        report(rejected);
        Controller valid(endpoints,board);
        Controller::EepromEmulation work(valid);
        check(work.poll(60000,4).detail.code != OperationCode::InvalidRequest && port.calls,
              "matching emulation declaration reaches the inert port");
    };
    options::SilentPort serial;
    const Board pins{{Device::Lan9254,SpiPdi::Compatibility,0x1234,0,20000000,20000000,false},12,11,13,10};
    const auto spi = serial.spi(pins);
    exercise(serial,EmulationSpiPorts{spi,spi,pins.profile,pins.profile,serial.change(),2},
             {0x5678,0,std::nullopt,0,0});
#if LAN925X_ENABLE_PARALLEL_BUS
    options::SilentPort parallel;
    ParallelBinding bus(parallel.parallel(),{Device::Lan9254,0x93,0,16,ParallelAddressing::DualLatch});
    exercise(parallel,EmulationParallelPorts{&bus,&bus,0x1234,parallel.change()},
             {0x5678,0,std::nullopt,std::nullopt,3});
#endif
#endif
}

void optionalReplay() {
#if LAN925X_ENABLE_DIRECT_SPI
    constexpr Part part{Device::Lan9254,fixture::direct54};
    using Code = OperationCode;
    const options::Settings settings{1,0xc0,64,0,0,0,PinPackage::Tqfp80,0,0,nullptr};
    std::size_t startupFrames{};
    constexpr Trial requests[]{{Action::Option,1}, {Action::Option,7}, {Action::Option,8},
                               {Action::Option,12}, {Action::Option,12,2}};
    for (const auto request : requests) {
        const auto operation = request.a;
        std::printf("trial %u\n",operation);
        Rig r(part,false,false,true);
        r.m.core[0x0f81] = 0x10;
        r.m.hooks.observing = [&] { r.m.bus.advance(1); };
        if (operation == 12) r.m.fault(startupFrames + 1).lateAfter = 0;
        const auto savedRam = r.m.ram;
        Controller chip(r.m.port(),r.config.board.profile,r.config.startup);
        const auto result = options::execute(chip,settings,request,
            [&] { return r.m.bus.nowUs; }, [&](unsigned us) { r.m.bus.advance(us); });
        report(result);
        if (operation == 1) startupFrames = r.m.log.size();
        if (operation == 12 && request.b == 2) {
            check(result.code == Code::Deadline && result.open.writePossiblyCommitted &&
                  r.m.log.size() == startupFrames + 1 &&
                  r.m.log.back().requested == Bytes({2,0xd1,0,31,48,65,82,99,116,133,150,167,184,
                                                      201,218,235,252,13,30}),
                  "late optional write reports possible commitment without retry");
        } else if (operation == 12) {
            check(result.code == Code::Deadline && r.m.log.size() == startupFrames + 1 &&
                  r.m.log.back().requested == Bytes({0x0b,0x51,0,0x10,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}),
                  "late optional scratch save ends before any write");
        } else {
            check(result.code == Code::Success && r.m.core[0x0f81] == 0x10 &&
                  r.m.ram == savedRam, "optional dispatcher verifies restoration");
        }
    }
#endif
}

void console(Part part, bool fast) {
    Rig r(part,fast,false);
    std::string text;
    CaseBus bus;
    FixtureCases cases(bus,Source::Model,r.owner.port(),r.config.setup());
    Lan925xCli cli(cases,r.m.generation,77,17,[](void* p, std::string_view line) {
        static_cast<std::string*>(p)->append(line);
    }, &text);
    const auto send = [&](std::string_view commands) {
        for (auto c : commands) cli.feed(c);
    };
    send("1 version\n2 selftest\n3 case resources\n4 validate\r");
    check(r.m.log.empty(), "no CS on metadata or bare CR");
    send("\n5 case irq\n");
    check(text.find("5 77 end simulated generation=4 calls=3") != std::string::npos, "shared console");
    if (Lan925xCli::maintenance) {
        send("6 case digital-reset CONFIRM\n");
        check(r.m.generation == 5 && r.owner.afterReset(r.m.generation), "reset advances port generation");
        send("7 validate\n8 case irq\n");
        check(text.find("8 77 end simulated generation=5 calls=3") != std::string::npos, "restart");
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 4 && std::string_view(argv[1]) == "--campaign-select") {
        const auto config = declaration(parts[2],true);
        constexpr Trial table[]{{}, {Action::Probe}};
        if (selectMode(&config,argv[2]) != Mode::Campaign) return 1;
        const auto number = selectTrial(argv[3],86,53,table);
        if (number != 2) return 1;
        Rig r(parts[2],true,false,true);
        const Settings settings{PinPackage::Tqfp80,1,0,8,2000,1500,400,1000};
        std::printf("SPI2 init=0 actual=%d kHz\nrequest %u\n",r.owner.actualKHz(),number);
        const auto result = campaign::execute(r.owner.port(),r.config,settings,table[number-1],
            [](unsigned) {}, [](unsigned, unsigned) { return false; });
        bringup::report(result);
        return !failures && result.code == OperationCode::Success && r.m.log.size() == 3 ? 0 : 1;
    }
    if (argc == 1) optionalControls();
    if (argc == 2 && std::string_view(argv[1]) == "--refusal-replay") {
        refusalReplay();
        return failures ? 1 : 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--word-replay") {
#if LAN925X_ENABLE_EEPROM_WRITE
        optionalControls(true);
#else
        std::puts("EEPROM write disabled");
#endif
        return failures ? 1 : 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--option-replay") {
        optionalReplay();
        return failures ? 1 : 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--campaign-replay") {
        campaignReplay();
        return failures ? 1 : 0;
    }
    campaignPaths();
    admission();
    continuous();
    bench();
    for (auto part : parts) for (bool fast : {false,true}) {
        arming(part,fast);
        inputFaults(part,fast);
        notifications(part,fast);
        interrupted(part,fast);
        console(part,fast);
    }
    for (auto part : fixture::directParts<Part>) {
        auto f = declaration(part,false);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
        arming(part,false);
        inputFaults(part,false);
        notifications(part,false);
        interrupted(part,false);
        console(part,false);
        f.board.profile.clockHz = 10'000'001; // Do not truncate to the same kHz.
#endif
        check(!admitted(&f),"disabled or unrepresentable direct clock");
    }
    return failures ? 1 : 0;
}
