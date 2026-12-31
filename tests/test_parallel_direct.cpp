#include <LAN925x/Controller.h>

#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
#include "support/ParallelModel.h"
#include "support/SpiVectors.h"

#include <algorithm>
#include <cstdio>
#include <functional>

namespace {
using namespace fixture;
using namespace lan925x;
using Code = OperationCode;
constexpr StartupBoard board{0x5678, 0, 1};
constexpr StartupLimits limits{4, 4, 4};
constexpr std::int64_t deadline = 100'000;
unsigned failures{}, mode{};

void check(bool pass, const char* message) {
    if (!pass && ++failures <= 45) std::fprintf(stderr, "%02X: %s\n", mode, message);
}

ParallelProfile declaration(Device part, Byte pdi, bool big, ParallelWait wait, Byte extended) {
    ParallelProfile p;
    p.device = part;
    p.pdi = pdi;
    p.dataBits = (pdi & 1u) ? 16 : 8;
    p.addressing = static_cast<ParallelAddressing>((pdi & 7u) / 2);
    p.order = big ? ParallelOrder::Big : ParallelOrder::Little;
    p.strobes = p.addressing <= ParallelAddressing::DualLatch ?
        ParallelStrobes::DirectionEnable : ParallelStrobes::ReadWrite;
    p.readHigh = p.strobes == ParallelStrobes::DirectionEnable;
    p.wait = wait;
    p.waitHigh = wait == ParallelWait::PushPull;
    p.delayReadAck = (extended & 1) != 0;
    p.nonPostedWrite = (extended & 2) != 0;
    p.byteEnableHigh = (extended & 4) != 0;
    p.byteEnablesConnected = p.dataBits == 16 && p.addressing != ParallelAddressing::Indexed;
    return p;
}

template<typename Work, typename Result>
Result finish(Work& work, Result result, unsigned n = 64) {
    while (n-- && result.detail.code == Code::Pending) result = work.check();
    check(result.detail.code != Code::Pending, "bounded operation");
    return result;
}

struct Effects {
    Word ram{}, al{}, ticks{}, logical{}, phy{};
    std::uint64_t time{};
    Bytes read{}, written{};
    unsigned reads{}, writes{};
    bool operator==(const Effects& rhs) const {
        return ram == rhs.ram && al == rhs.al && ticks == rhs.ticks &&
               time == rhs.time && logical == rhs.logical && phy == rhs.phy &&
               read == rhs.read && written == rhs.written && reads == rhs.reads && writes == rhs.writes;
    }
};

Effects exercise(Controller& owner, IrqModel& chip) {
    Effects e;
    const auto put = owner.writeUserRam(0, 4, 0x73A5B6E9, deadline, 4);
    const auto byte = owner.writeUserRam(1, 1, 0x1C, deadline, 4);
    const auto word = owner.writeUserRam(2, 2, 0x528D, deadline, 4);
    const auto masked = owner.writeUserRam(1, 1, 2, deadline, 4, 0x0F);
    const auto got = owner.readUserRam(0, 4, deadline, 4);
    check(put.detail.code == Code::Success && byte.detail.code == Code::Success &&
          word.detail.code == Code::Success && masked.detail.code == Code::Success &&
          got.value == 0x528D12E9 && !got.lastCommand, "direct register and mask effects");
    e.ram = got.value.value_or(0);

    chip.advanceTimers(0x937E6481);
    const auto timer = owner.readFreeRun(deadline);
    if (timer.sample) e.ticks = timer.sample->ticks;
    check(e.ticks == 0x937E6481, "complete upper-map system DWORD");
    chip.core[0x220] = 1;
    chip.core[0x120] = 2;
    Controller::EventRegisters events(owner);
    const auto sample = finish(events, events.startPoll(deadline, 4));
    const auto acknowledge = owner.consumeAlControl(deadline, 4);
    e.al = sample.al ? sample.al->request : 0;
    check(e.al == 1 && acknowledge.detail.code == Code::Success && !chip.core[0x220],
          "shared event snapshot and destructive acknowledgement");

    Bytes pattern{0xB1,0x32,0xF5,0x5D,0x9E};
    constexpr ManagerSpan incoming{2, SmDirection::PdiRead, SmMode::Buffered, 0x1FFF, 5};
    constexpr ManagerSpan outgoing{3, SmDirection::PdiWrite, SmMode::Mailbox, 0x2FFB, 5};
    check(chip.configureBuffer(2, 0x1FFF, 5, false, true) &&
          chip.configureBuffer(3, 0x2FFB, 5, true, false) &&
          chip.networkAccess(2, true, 0, pattern), "configure independent window fixtures");
    const auto in = owner.bindMapping(incoming);
    const auto out = owner.bindMapping(outgoing);
    check(in && out, "mapping on both sides of the compatibility limit");
    if (!in || !out) return e;
    e.read.resize(pattern.size());
    e.written.resize(pattern.size());
    Controller::BufferTransfer reader(owner, *in, incoming);
    Controller::BufferTransfer writer(owner, *out, outgoing);
    const auto rd = finish(reader, reader.startProcessImage(
        {e.read.data(), nullptr, e.read.size()}, true, deadline, 4));
    const auto first = finish(writer, writer.startMailbox(
        {0x2FFB,1,{nullptr,pattern.data(),1}}, true, deadline, 4));
    const auto last = finish(writer, writer.startMailbox(
        {0x2FFC,4,{nullptr,pattern.data() + 1,4}}, true, deadline, 4));
    check(rd.detail.code == Code::Success && rd.hostBytes == 5 && rd.hostWords == 0 &&
          rd.opened == CoreEffect::Completed && rd.closed == CoreEffect::Completed &&
          first.detail.code == Code::Success && first.opened == CoreEffect::Completed &&
          first.closed == CoreEffect::None && first.detail.open.bufferPossiblyOpened &&
          last.detail.code == Code::Success && last.closed == CoreEffect::Completed &&
          !last.detail.open.fifoEngineActive && !last.detail.open.bufferPossiblyOpened &&
          chip.networkAccess(3, false, 0, e.written) &&
          e.read == pattern && e.written == pattern, "direct window boundaries and exactly one handoff");
    e.reads = chip.buffers[2].reads;
    e.writes = chip.buffers[3].writes;

    Controller::DcRead clock(owner);
    chip.systemNs = 0x12345678ABCDEF01ULL;
    const auto dc = finish(clock, clock.start(DcSource::System, deadline, 4));
    if (dc.sample)
        if (const auto* t = std::get_if<SystemTime<std::uint64_t>>(&dc.sample->value)) e.time = t->ns;
    check(dc.detail.code == Code::Success && e.time == chip.systemNs && chip.systemLatches == 1,
          "both halves of one system-time latch");

    chip.core[0x600] = 0x45;
    chip.core[0x603] = 0x78;
    const auto mapping = owner.readFmmu(0, deadline, 4);
    if (mapping.fmmu) e.logical = mapping.fmmu->logicalStart;
    check(mapping.detail.code == Code::Success && e.logical == 0x78000045, "FMMU native lanes");

    Controller::Mii service(owner);
    const auto mi = finish(service, service.startRead(MiiPhy::A, 2, deadline, 4, 4));
    e.phy = mi.data.value_or(0);
    check(mi.detail.code == Code::Success && e.phy == 7 && chip.miReads == 1 && mi.restored &&
          mi.release == CoreEffect::Completed && !chip.core[0x517], "MI read, restore and release");
    return e;
}

void matrix(Device part, Map map, Byte pdi, bool big, ParallelWait wait, bool nonPosted,
            const std::optional<Effects>& spi) {
    mode = pdi;
    const Byte config = static_cast<Byte>(((pdi & 6u) < 4 ? 0x40u : 0u) |
                        (wait == ParallelWait::PushPull ? 2u : wait == ParallelWait::OpenDrain ? 1u : 0u));
    const bool externalBe = (pdi & 1u) != 0 && (pdi & 6u) != 4;
    const Byte extended = static_cast<Byte>((nonPosted ? 2u : 0u) | (big ? 1u : 0u) |
                                           (big && externalBe ? 4u : 0u));
    auto p = declaration(part, pdi, big, wait, extended);
    ParallelModel model(map, pdi, config);
    model.extended = extended;
    model.order = big ? 3 : 0;
    model.load();
    ParallelBinding binding(model.port(), p);
    Controller owner(binding, 0x1234, board);
    check(model.edges.empty(), "construction is silent");
    const auto start = owner.startup(deadline, limits);
    check(start.detail.code == Code::Success && start.validation.pdi == pdiName(part,pdi),
          "upper-map discovery and EEPROM admission");
    if (start.detail.code != Code::Success) {
        if (failures < 12)
            std::fprintf(stderr, "code %u, field %04X, edges %zu, errors %u\n",
                unsigned(start.detail.code), unsigned(start.detail.offset), model.edges.size(), model.errors);
        return;
    }
    check(model.edges.front().read && !model.edges.front().ack && model.edges.front().activeNs >= 260 &&
          model.edges.front().waitReleaseNs >= 9,
          "first read uses conservative fixed timing before configuration validation");
    const auto before = model.edges.size();
    const auto put = owner.writeUserRam(1, 1, 0x7D, deadline, 4);
    const auto get = owner.readUserRam(1, 1, deadline, 4);
    const unsigned nativeCycles = model.indexed() ? 1 + 4 / model.width() : 1;
    check(model.edges.size() - before == 2 * nativeCycles && put.detail.attempts == 3 * nativeCycles &&
          get.detail.attempts == 3 * nativeCycles && get.value == 0x7D &&
          put.detail.sent == nativeCycles * model.width() && !put.detail.received &&
          get.detail.sent == (model.indexed() ? 4u : 0u) && get.detail.received == model.width() &&
          model.edges.back().internal == 0xF81, "exact cycle counts and odd native byte address");
    if (get.value && put.detail.code == Code::Success && model.edges.size() >= before + 2 * nativeCycles) {
        const auto& write = model.edges[before + nativeCycles - 1];
        const auto& read = model.edges.back();
        const unsigned writeNs = model.width() == 2 ? 280u : 200u;
        const unsigned readNs = (model.width() == 2 ? 320u : 240u) + (big ? 20u : 0u);
        const unsigned pendingNs = model.width() == 2 ? 260u : 200u;
        const unsigned physicalLane = model.width() == 2 && !big ? 1u : 0u;
        const unsigned pins = model.indexed() ? 0x0Cu : model.separate() ?
            (model.width() == 2 ? 0xF80u : 0xF81u) :
            (((model.width() == 2 ? 0xF80u : 0xF81u) | (big ? 0x4000u : 0u)) / model.width());
        check(write.pins == pins && read.pins == pins && write.internal == 0xF81 &&
              write.output == (0x7Du << (8 * physicalLane)) &&
              write.enabled == (1u << physicalLane) && read.enabled == write.enabled &&
              write.activeNs == (nonPosted || model.indexed() ? writeNs : 32) &&
              read.activeNs == readNs + (nonPosted ? 0 : pendingNs) &&
              write.ack == (wait != ParallelWait::Fixed) && read.ack == write.ack,
              "rebuilt read and write pin trace including the pending-write interval");
        if (model.indexed() && !nonPosted)
            check(model.edges[before + nativeCycles].activeNs == writeNs,
                  "next command's first index write observes the pending write");
    }
    const auto actual = exercise(owner, model.chip);
    check(!spi || actual == *spi, "register, AL, clock, service and window effects match SPI 0x82");
    check(!model.errors && !model.chip.core[0x30D], "no timing, rights or address violation");
    {
        Controller::Reset reset(owner);
        auto result = reset.start(ResetScope::Chip, model.chip.bus.nowUs + deadline, 4);
        for (unsigned i = 0; i < 12 && result.detail.code == Code::Pending; ++i) {
            if (result.checkAfterUs) model.chip.bus.nowUs = *result.checkAfterUs;
            result = reset.check();
        }
        check(result.detail.code == Code::Success && owner.state() == AccessState::Closed,
              "three consecutive native reset-key bytes and bounded reset recovery");
        check(!model.edges.back().ack, "reset recovery cannot depend on the previous WAIT configuration");
        ++model.chip.generation;
        check(owner.startup(model.chip.bus.nowUs + deadline, limits).detail.code == Code::Success,
              "configured timing is established again after a reset");
    }
}

void openGroups() {
    mode = 0x91;
    const auto silent = [](auto request, const char* message) {
        ParallelModel model(direct53, 0x91, 0x40);
        model.byteEnablesConnected = false;
        auto p = declaration(Device::Lan9253, 0x91, false, ParallelWait::Fixed, 0);
        p.byteEnablesConnected = false;
        ParallelBinding binding(model.port(), p);
        Controller owner(binding, 0x1234, board);
        check(owner.startup(deadline, limits).detail.code == Code::Success, "open BE group setup");
        const auto before = model.edges.size();
        const auto d = request(owner);
        check(d.code == Code::InvalidRequest && !d.attempts && model.edges.size() == before &&
              owner.state() == AccessState::Ready, message);
    };
    silent([](Controller& c) { return c.readManager(0,deadline,4).detail; }, "open BE manager fields");
    silent([](Controller& c) { return c.readFmmu(0,deadline,4).detail; }, "open BE FMMU fields");
    silent([](Controller& c) {
        Controller::Watchdogs w(c);
        return w.startSnapshot(deadline,4).detail;
    }, "open BE watchdog counters");
    silent([](Controller& c) {
        Controller::SyncPulses w(c);
        return w.startSnapshot(deadline,4).detail;
    }, "open BE SYNC fields");
    silent([](Controller& c) {
        Controller::LatchCapture w(c);
        return w.startStatus({LatchChannel::Latch0,LatchRoute::SharedPad,true},deadline,4).detail;
    }, "open BE latch fields");
    silent([](Controller& c) {
        Controller::PinFunctions w(c);
        return w.startLed({PinPackage::Qfn64,8},Indicator::Run,deadline,4).detail;
    }, "open BE LED fields");
    silent([](Controller& c) {
        Controller::EepromRead w(c);
        return w.start(0,64,deadline,4,4).detail;
    }, "open BE EEPROM access");
    silent([](Controller& c) {
        Controller::Mii w(c);
        return w.startRead(MiiPhy::A,2,deadline,4,4).detail;
    }, "open BE MI claim");
#if defined(LAN925X_ENABLE_EEPROM_WRITE) && LAN925X_ENABLE_EEPROM_WRITE
    silent([](Controller& c) {
        Controller::EepromMaintenance w(c);
        return w.startReload(deadline,4,4).detail;
    }, "open BE EEPROM reload");
#endif
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
    silent([](Controller& c) {
        Controller::Wake w(c);
        return w.startObserve(MiiPhy::A,deadline,4,4).detail;
    }, "open BE wake service");
#endif
}

void resetTiming() {
    mode = 0x94;
    const auto p = declaration(Device::Lan9253,0x94,false,ParallelWait::PushPull,0);
    for (auto scope : {ResetScope::Digital,ResetScope::EtherCatCore}) {
        ParallelModel model(direct53,0x94,2);
        ParallelBinding binding(model.port(),p);
        Controller owner(binding,0x1234,board);
        check(owner.startup(deadline,limits).detail.code == Code::Success, "reset timing setup");
        Controller::Reset reset(owner);
        auto r = reset.start(scope,deadline,4);
        check(r.detail.code == Code::Pending, "guard before reset");
        r = reset.check();
        const auto first = model.edges.size();
        r = finish(reset,r);
        check(r.detail.code == Code::Success && model.edges.size() > first &&
              std::none_of(model.edges.begin()+static_cast<std::ptrdiff_t>(first),model.edges.end(),
                  [](const auto& e) { return e.ack || e.waitReleaseNs < 9; }),
              "module recovery uses conservative timing on every read and pointer write");
    }
    // At one microsecond per cycle, an indexed 8-bit reset write takes
    // eight cycles. A fresh index signature, BYTE_TEST and READY need 19.
    ParallelModel model(direct53,0x94,2);
    ParallelBinding binding(model.port(),p);
    Controller owner(binding,0x1234,board);
    check(owner.startup(deadline,limits).detail.code == Code::Success, "reset budget setup");
    Controller::Reset reset(owner);
    const auto r = reset.start(ResetScope::Digital,deadline,4);
    const auto before = model.edges.size();
    model.chip.bus.nowUs = deadline - 24;
    check(r.detail.code == Code::Pending && reset.check().detail.code == Code::Deadline &&
          model.edges.size() == before, "reserve indexed recovery before issuing digital reset");
}

void fullWindow(Byte pdi) {
    mode = pdi;
    ParallelModel model(direct54,pdi);
    model.order = 3;
    ParallelBinding binding(model.port(),declaration(Device::Lan9254,pdi,true,ParallelWait::Fixed,0));
    Controller owner(binding,0x1234,board);
    check(owner.startup(deadline,limits).detail.code == Code::Success, "full window setup");
    Bytes tx(8192), rx(tx.size());
    for (unsigned i = 0; i < tx.size(); ++i) tx[i] = Byte(i ^ (i >> 8));
    const unsigned units = 8192 / model.width();
    const unsigned cycles = units * (1 + 4 / model.width());
    Controller::FifoWrite w(owner);
    Controller::FifoRead r(owner);
    constexpr ScratchWindow window{0x1000,8192,SmDirection::PdiWrite};
    const RamSpan span{0x1000,tx.size(),{nullptr,tx.data(),tx.size()}};
    const auto at = model.chip.bus.nowUs;
    const auto before = model.edges.size();
    check(w.startScratch(window,span,at + cycles,4).detail.code == Code::Deadline &&
          w.startScratch(window,{0x2FFF,2,span.storage},deadline,4).detail.code == Code::InvalidRequest &&
          model.edges.size() == before, "exclusive deadline and 3000h limit before any pointer writes");
    const auto wr = finish(w,w.startScratch(window,span,at + cycles + 1,4),units - 1);
    const auto rd = finish(r,r.startScratch({0x1000,8192,SmDirection::PdiRead},
        {0x1000,rx.size(),{rx.data(),nullptr,rx.size()}},deadline,4),units - 1);
    check(wr.detail.code == Code::Success && wr.hostBytes == tx.size() && !wr.hostWords &&
          rd.spanValid() && rd.hostBytes == tx.size() && !rd.hostWords && rx == tx &&
          wr.detail.attempts == 3 * cycles && rd.detail.attempts == 3 * cycles &&
          model.edges.size() - before == 2 * cycles && !model.errors, "8 KiB indexed round trip");
}

void interruptedRead() {
    mode = 0x97;
    ParallelModel model(direct54,0x97,2);
    ParallelBinding binding(model.port(),declaration(Device::Lan9254,0x97,false,ParallelWait::PushPull,0));
    Controller owner(binding,0x1234,board);
    check(owner.startup(deadline,limits).detail.code == Code::Success, "clock fault setup");
    model.refuseAddress = true;
    check(owner.readUserRam(0,2,deadline,4).detail.code == Code::TransferError &&
          owner.state() == AccessState::Ready, "refusal before address has no device effect");
    Controller::DcRead clock(owner);
    const auto before = model.edges.size();
    model.cut = ParallelModel::Cut{0x914,0,true,true};
    const auto dc = finish(clock,clock.start(DcSource::System,deadline,4));
    check(dc.detail.code == Code::LengthMismatch && dc.detail.open.parallelResetRequired &&
          !dc.sample && dc.snapshotRead == CoreEffect::Completed && model.chip.systemLatches == 1 &&
          model.edges.size() == before + 3 && owner.state() == AccessState::Uncertain,
          "lost upper timestamp word preserves the latch and stops without replay");
}

#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
void wakeTiming() {
    mode = 0x95;
    ParallelModel model(direct53,0x95,1);
    model.order = 4;
    ParallelBinding binding(model.port(),declaration(Device::Lan9253,0x95,false,ParallelWait::OpenDrain,0));
    Controller owner(binding,0x1234,board);
    Controller::Power power(owner);
    constexpr SleepRequest request{PowerMode::D1};
    check(owner.startup(deadline,limits).detail.code == Code::Success &&
          finish(power,power.startSelect(request,deadline)).detail.code == Code::Success &&
          finish(power,power.startSleep(request,deadline)).detail.code == Code::Success &&
          model.chip.asleep, "arm indexed BYTE_TEST before D1");
    model.edges.clear();
    model.waitFault = ParallelModel::WaitFault::StuckActive;
    const auto wake = finish(power,power.startWake(deadline,2));
    check(wake.detail.code == Code::Success && !model.chip.asleep && !model.edges.empty() &&
          !model.edges.front().read && model.edges.front().internal == 0x3064 &&
          std::none_of(model.edges.begin(),model.edges.end(),[](const auto& e) { return e.ack; }),
          "ignored wake write and initial polls cannot rely on WAIT_ACK");
}
#endif

void openEnables() {
    mode = 0x91;
    ParallelModel model(direct53, 0x91, 0x40);
    model.byteEnablesConnected = false;
    auto p = declaration(Device::Lan9253, 0x91, false, ParallelWait::Fixed, 0);
    p.byteEnablesConnected = false;
    ParallelBinding binding(model.port(), p);
    Controller owner(binding, 0x1234, board);
    check(owner.startup(deadline, limits).detail.code == Code::Success, "startup uses passive words on open BE");
    const auto before = model.edges.size();
    Bytes data(3, 0x7C);
    Controller::FifoWrite write(owner);
    check(owner.writeUserRam(1, 1, 3, deadline, 4).detail.code == Code::InvalidRequest &&
          owner.readUserRam(0, 1, deadline, 4).detail.code == Code::InvalidRequest &&
          write.startScratch({0x1FFE,4,SmDirection::PdiWrite}, {0x1FFE,3,{nullptr,data.data(),3}},
                             deadline, 4).detail.code == Code::InvalidRequest &&
          model.edges.size() == before, "open BE refuses byte operations and an odd tail before strobes");
    check(owner.writeUserRam(2, 2, 0x8AB5, deadline, 4).detail.code == Code::Success &&
          owner.readUserRam(2, 2, deadline, 4).value == 0x8AB5, "open BE still permits complete words");
    const auto stopped = model.edges.size();
    check(write.startScratch({0x1FFE,4,SmDirection::PdiWrite}, {0x1FFE,2,{nullptr,data.data(),3}},
              model.chip.bus.nowUs + 1, 4).detail.code == Code::Deadline &&
          model.edges.size() == stopped, "admit a full direct window under the exclusive deadline");
}

void quarantine() {
    mode = 0x93;
    const auto p = declaration(Device::Lan9253, 0x93, false, ParallelWait::OpenDrain, 0);
    for (auto fault : {ParallelModel::WaitFault::StuckInactive, ParallelModel::WaitFault::StuckActive}) {
        ParallelModel model(direct53, 0x93, 0x41);
        ParallelBinding binding(model.port(), p);
        Controller owner(binding, 0x1234, board);
        check(owner.startup(deadline, limits).detail.code == Code::Success, "fault setup");
        model.waitFault = fault;
        const auto before = model.edges.size();
        const auto lost = owner.readUserRam(0, 2, deadline, 4);
        check(lost.detail.code == Code::Deadline && !lost.value && lost.detail.nativeError == -51 &&
              lost.detail.open.parallelResetRequired && !lost.detail.open.busNotReleased &&
              !model.selected && model.edges.size() == before + 1 &&
              owner.probeHost(deadline, 4).detail.open.parallelResetRequired,
              "bounded stuck WAIT in either state releases the bus and quarantines HBI");
    }

    ParallelModel model(direct53, 0x93, 0x41);
    ParallelBinding binding(model.port(), p);
    Controller owner(binding, 0x1234, board);
    check(owner.startup(deadline, limits).detail.code == Code::Success, "interruption setup");
    const Bytes bytes{0x37,0x61,0x92,0xB7,0xE2};
    constexpr ManagerSpan window{3, SmDirection::PdiWrite, SmMode::Mailbox, 0x1FFF, 5};
    check(model.chip.configureBuffer(3, 0x1FFF, 5, true, false), "interrupt fixture");
    const auto token = owner.bindMapping(window);
    check(token.has_value(), "interrupt mapping");
    if (!token) return;
    const auto before = model.edges.size();
    Controller::BufferTransfer writer(owner, *token, window);
    model.cut = ParallelModel::Cut{0x2000,0,false,true,true,true,true};
    const auto r = finish(writer, writer.startMailbox(
        {0x1FFF,5,{nullptr,bytes.data(),bytes.size()}}, true, deadline, 4));
    check(r.detail.code == Code::LengthMismatch && r.hostBytes == 1 && r.coreBytes == 1 &&
          r.possibleBytes == 3 && r.opened == CoreEffect::Completed && r.closed == CoreEffect::None &&
          r.detail.open.writePossiblyCommitted && r.detail.open.bufferPossiblyOpened &&
          r.detail.open.parallelResetRequired && r.detail.open.busNotReleased &&
          !r.detail.open.fifoEngineActive && !r.detail.open.csrCommandOutstanding &&
          r.detail.cleanupError == -52 && r.detail.attempt.generationChanged &&
          r.detail.attempt.deadlineReached && !r.next && model.edges.size() == before + 2,
          "interrupted native word preserves the confirmed prefix and separate recovery obligations");
    const auto stopped = model.edges.size();
    model.isolate();
    check(owner.notify(OwnerEvent::ExternalReset) &&
          owner.startup(model.chip.bus.nowUs + deadline, limits).detail.open.parallelResetRequired &&
          model.edges.size() == stopped, "concurrent generation change cannot clear quarantine");
    ParallelModel peer(direct53, 0x93, 0x41);
    ParallelBinding other(peer.port(), p);
    Controller independent(other, 0x1234, board);
    check(independent.startup(deadline, limits).detail.code == Code::Success &&
          owner.probeHost(model.chip.bus.nowUs + deadline, 4).detail.open.parallelResetRequired,
          "independent second controller remains usable");
    model.reset();
    ++model.chip.generation;
    check(owner.startup(model.chip.bus.nowUs + deadline, limits).detail.code == Code::Success,
          "new startup after simulated external reset and generation change");
}

void dieErrors(Device part, Map map, Byte pdi) {
    mode = pdi;
    ParallelModel model(map, pdi, 0x40);
    const auto p = declaration(part, pdi, false, ParallelWait::Fixed, 0);
    ParallelBinding binding(model.port(), p);
    Controller owner(binding, 0x1234, board);
    check(owner.startup(deadline, limits).detail.code == Code::Success, "PDI error fixture");
    const auto port = model.port();
    for (unsigned bit : {1u, 2u, 4u, 8u}) {
        const bool read = (bit & 5u) != 0;
        ParallelAccess access{ParallelTarget::CoreUnit,
                              read ? ParallelDirection::Read : ParallelDirection::Write, 0xF80};
        access.coreBytes = 2;
        auto cycle = planParallel(p, access, {true}).cycles[0];
        if (bit < 4) cycle.timing.fixedActiveNs = 1;
        else cycle.address[0].value = 0x1800; // 16-bit mux address phase for reserved 0x3000.
        check(port.latchAddress(port.context,p,cycle,deadline).code == Code::Success,
              "fault strobe latch in the pin model");
        std::uint16_t sample{};
        const auto result = read ? port.readUnit(port.context,p,cycle,sample,deadline) :
                                   port.writeUnit(port.context,p,cycle,deadline);
        (void)port.releaseBus(port.context,p,cycle,deadline);
        check(result.code == Code::TransferError && model.chip.core[0x30E] == bit,
              "faulty waveform produces the datasheet error bit");
        Controller::Diagnostics diagnostic(owner);
        const auto view = finish(diagnostic, diagnostic.startSnapshot(deadline,4), 130);
        const auto error = view.snapshot.pdiError();
        if (view.detail.code != Code::Success && failures < 10)
            std::fprintf(stderr, "diagnostic bit %u code %u offset %04lX, device code %u\n",
                bit, unsigned(view.detail.code), static_cast<unsigned long>(view.detail.offset),
                unsigned(model.chip.core[0x30E]));
        const auto* decoded = error ? std::get_if<DirectHbiError>(&error->decoded) : nullptr;
        check(view.detail.code == Code::Success && decoded && error->raw == bit &&
              decoded->readBusy == (bit == 1) && decoded->writeBusy == (bit == 2) &&
              decoded->readAddress == (bit == 4) && decoded->writeAddress == (bit == 8),
              "public diagnostic observes the generated 0x030E bit");
    }
    check(model.chip.core[0x30D] == 4, "four violations increment the PDI error counter");
}

// The network and the pulse unit can act between two native bus cycles.
struct PeerModel : ParallelModel {
    using ParallelModel::ParallelModel;
    std::function<void(const Edge&)> between;
    std::function<void()> observing;
    decltype(ParallelPort::releaseBus) release{};

    ParallelPort port() {
        auto result = ParallelModel::port();
        release = result.releaseBus;
        result.releaseBus = [](void* context, const ParallelProfile& p, const ParallelCycle& c, std::int64_t end) {
            auto& model = *static_cast<PeerModel*>(static_cast<ParallelModel*>(context));
            const auto reply = model.release(context,p,c,end);
            const auto edge = model.edges.back();
            if (model.between && edge.read && !edge.local) model.between(edge);
            return reply;
        };
        result.observe = [](void* context) {
            auto& model = *static_cast<PeerModel*>(static_cast<ParallelModel*>(context));
            if (model.observing) model.observing();
            return SpiObservation{model.chip.bus.nowUs,model.chip.generation};
        };
        return result;
    }
};

struct PeerRig {
    PeerModel model;
    ParallelBinding binding;
    Controller owner;
    PeerRig(Device part, Map map, Byte pdi, bool emulation = false)
        : model(map,pdi,(pdi & 6u) < 4 ? 0x40 : 0),
          binding(model.port(),declaration(part,pdi,false,ParallelWait::Fixed,0)),
          owner(binding,0x1234,board) {
        mode = pdi;
        model.chip.core[0x141] |= Byte(emulation);
        check(owner.startup(deadline,limits).detail.code == Code::Success, "peer fixture");
    }
};

// The sample that ends the quarantine also anchors the new startup.
void externalReset(Device part, Map map, Byte pdi) {
    for (bool revoked : {false,true}) for (unsigned later : {0u,1u,2u}) {
        PeerRig rig(part,map,pdi);
        auto& m = rig.model;
        OperationResult lost{};
        if (revoked) {
            m.cut = ParallelModel::Cut{0x3064,0,true,true};
            Controller::Reset reset(rig.owner);
            lost = finish(reset,reset.start(ResetScope::Digital,deadline,4)).detail;
        } else {
            m.cut = ParallelModel::Cut{0x309C,0,true,true};
            lost = rig.owner.readFreeRun(deadline).detail;
        }
        check(lost.open.parallelResetRequired && rig.owner.state() == AccessState::Uncertain, "lost cycle");
        m.reset();
        ++m.chip.generation;
        check(rig.owner.notify(OwnerEvent::ExternalReset), "external reset");
        const auto edges = m.edges.size();
        unsigned samples{};
        m.observing = [&] {
            if (++samples != 2) return;
            if (later == 1) ++m.chip.generation;
            if (later == 2) m.chip.bus.advance(-20);
        };
        const auto r = rig.owner.startup(deadline,limits);
        if (!later) {
            check(r.detail.code == Code::Success && rig.owner.state() == AccessState::Ready, "startup after the reset");
            continue;
        }
        check(later == 1 ? r.detail.code == Code::Invalidated && r.detail.attempt.generationChanged
                         : r.detail.code == Code::ClockError && r.detail.attempt.invalidTime,
              "compare with the sample that ended the quarantine");
        check(!r.detail.attempts && m.edges.size() == edges && rig.owner.state() == AccessState::Closed,
              "no cycle after a broken preflight");
    }
}

void mailbox(Device part, Map map, Byte pdi) {
    for (unsigned way = 0; way < 4; ++way) for (bool emulation : {false,true}) {
        PeerRig rig(part,map,pdi,emulation);
        auto& m = rig.model;
        auto& chip = m.chip;
        chip.core[0x220] = 0x40;
        check(chip.requestAl(2) && chip.requestAl(2) == emulation, "one pending request");
        unsigned reads{};
        bool accepted{};
        m.between = [&](const ParallelModel::Edge& e) {
            if (e.internal != 0x120 && e.internal != 0x121) return;
            if (!reads++) accepted = chip.requestAl(4);
        };
        const auto consume = [&]() -> std::optional<Word> {
            if (way == 0) {
                const auto r = rig.owner.consumeAlControl(deadline,4);
                check(r.controlRead == CoreEffect::Completed, "one completed effect");
                if (r.detail.code == Code::Success && r.control) return *r.control;
            } else if (way == 1) {
                Controller::AlDl work(rig.owner);
                const auto r = finish(work,work.startConsume(deadline,4));
                if (r.detail.code == Code::Success && r.control) return *r.control;
            } else if (way == 2) {
                Controller::EventPass pass(rig.owner);
                auto d = pass.poll(deadline,4);
                while (d.code == Code::Pending) d = pass.check();
                if (emulation) {
                    check(pass.initial() && !(pass.initial()->request & 1) &&
                          pass.consumeControl().code == Code::InvalidRequest, "no event with emulation");
                    reads = 1;
                    return chip.core[0x120];
                }
                d = pass.consumeControl();
                while (d.code == Code::Pending) d = pass.check();
                check(d.code == Code::Success, "event consume");
                const auto control = pass.control().control;
                d = pass.recheck();
                while (d.code == Code::Pending) d = pass.check();
                check(d.code == Code::Success && pass.residual() &&
                      pass.residual()->request == (reads == 1 && accepted ? 0x41u : 0x40u),
                      "recheck reports the next request");
                if (control) return *control;
            } else {
                Byte bytes[2]{0xEE,0xEE};
                const auto r = rig.owner.readSpan({0x120,2,{bytes,nullptr,2}},deadline,4,{spanEffect::alControl});
                check(r.detail.code == Code::Success && r.completed == 2 && r.completedEffects == spanEffect::alControl,
                      "both bytes under one effect");
                return Word(bytes[0]) | Word(bytes[1]) << 8;
            }
            return std::nullopt;
        };
        const auto first = consume();
        if (emulation) {
            check(first && (*first == 2 || *first == 4) && chip.core[0x220] == 0x40, "mirrored request");
            continue;
        }
        check(accepted && reads == 1 && first == 2u && chip.core[0x220] == 0x41 && chip.core[0x120] == 4,
              "one native read takes one request");
        check(!chip.requestAl(8), "mailbox holds the second request");
        const auto before = reads;
        check(consume() == 4u && reads == before + 1 && chip.core[0x220] == 0x40,
              "a separate consume takes the second request");
        check(!m.errors, "mailbox cycles");
    }
}

void nextPulses(Device part, Map map, Byte pdi) {
    for (unsigned channel : {0u,1u}) for (bool span : {false,true}) for (std::uint64_t high : {0u,0x12345678u}) {
        const auto base = 0x990u + 8 * channel;
        const auto old = (high << 32) | 65520u, next = (high << 32) | 165520u;
        PeerRig rig(part,map,pdi);
        auto& m = rig.model;
        const auto width = m.width();
        // Advance after this many bytes of the low DWORD. Zero leaves it stable.
        for (unsigned after = 0; after <= 8; after += width) {
            m.chip.nextPulse(channel,old);
            unsigned low{}, all{};
            m.between = [&](const ParallelModel::Edge& e) {
                if (e.internal < base || e.internal >= base + 8) return;
                all += width;
                if (e.internal < base + 4 && (low += width) == after) m.chip.nextPulse(channel,next);
            };
            const auto until = m.chip.bus.nowUs + deadline;
            std::optional<std::uint64_t> value;
            Code code{};
            if (span) {
                Byte bytes[8];
                std::fill_n(bytes,8,Byte(0xEE));
                const auto r = rig.owner.readSpan({base,8,{bytes,nullptr,8}},until,4);
                code = r.detail.code;
                if (code == Code::Success) {
                    value = 0;
                    for (unsigned i = 0; i < 8; ++i) *value |= std::uint64_t(bytes[i]) << (8*i);
                } else check(std::all_of(bytes,bytes+8,[](Byte b) { return b == 0xEE; }),"destination untouched");
            } else {
                Controller::SyncPulses work(rig.owner);
                const auto r = finish(work,work.startNext(channel ? SyncChannel::Sync1 : SyncChannel::Sync0,until,4));
                code = r.detail.code;
                if (r.next) value = r.next->ns;
            }
            check(all <= 16 && (value ? code == Code::Success && (value == old || value == next) :
                                        after && code == Code::Invalidated),
                  "coherent next pulse or no sample");
            check(rig.owner.state() == AccessState::Ready || rig.owner.startup(until,limits).detail.code == Code::Success,
                  "access after a torn sample");
        }
        m.chip.nextPulse(channel,0xFFFFFFF0);
        m.between = [&](const ParallelModel::Edge& e) {
            if (e.internal == base + 4 - width) m.chip.nextPulse(channel,0x100000010ULL);
        };
        Controller::SyncPulses work(rig.owner);
        const auto id = channel ? SyncChannel::Sync1 : SyncChannel::Sync0;
        const auto rollover = finish(work,work.startNext(id,m.chip.bus.nowUs + deadline,4));
        check(rollover.detail.code == Code::Invalidated && !rollover.next, "upper rollover");
        m.between = {};
        check(rig.owner.state() == AccessState::Ready ||
              rig.owner.startup(m.chip.bus.nowUs + deadline,limits).detail.code == Code::Success, "ready again");
        const auto count = m.edges.size();
        check(work.startNext(id,m.chip.bus.nowUs + 2,4).detail.code == Code::Deadline && m.edges.size() == count,
              "no cycle without time for the whole sample");
        check(!m.errors, "pulse cycles");
    }
}

void declarations() {
    for (auto part : {Device::Lan9252, Device::Lan9253}) {
        for (Byte pdi = part == Device::Lan9252 ? 0x90 : 0x96; pdi <= 0x97; ++pdi) {
            mode = pdi;
            ParallelModel model(part == Device::Lan9252 ? compat52 : direct53, pdi);
            const auto p = declaration(part, pdi, false, ParallelWait::Fixed, 0);
            ParallelBinding binding(model.port(), p);
            Controller owner(binding, 0x1234, board);
            check(!owner.probeHost(deadline, 4).matched() &&
                  owner.startup(deadline, limits).detail.code == Code::InvalidRequest && model.edges.empty(),
                  "unsupported direct HBI modes are silent");
        }
    }
    mode = 0x95;
    for (unsigned mismatch = 0; mismatch < 4; ++mismatch) {
        ParallelModel model(direct53, 0x95, 1);
        const auto p = declaration(Device::Lan9253, 0x95, false, ParallelWait::OpenDrain, 0);
        if (mismatch == 0) model.loadedConfig = 2;
        if (mismatch == 1) model.extended = 1;
        if (mismatch == 2) model.extended = 2;
        if (mismatch == 3) model.loadedMode = 0x8D;
        model.load();
        ParallelBinding binding(model.port(), p);
        Controller owner(binding, 0x1234, board);
        check(owner.startup(deadline, limits).detail.code == Code::ConfigurationMismatch &&
              owner.state() != AccessState::Ready &&
              std::none_of(model.edges.begin(),model.edges.end(),[](auto& e) { return e.ack; }),
              "loaded PDI and timing mismatch cannot enable WAIT_ACK");
    }
}
} // namespace

int main() {
    declarations();
    openEnables();
    openGroups();
    resetTiming();
    fullWindow(0x94);
    fullWindow(0x95);
    interruptedRead();
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    wakeTiming();
#endif
    quarantine();
    for (auto map : {direct53, direct54}) {
        const auto part = map.part == 0x9253 ? Device::Lan9253 : Device::Lan9254;
        std::optional<Effects> expected;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
        mode = 0x82;
        IrqModel chip(map);
        chip.hooks.observing = [&] { chip.bus.advance(1); };
        Controller spi(chip.port(), testSpi(part,map,12'000'000), {0x5678,0,1,0});
        check(spi.startup(deadline, limits).detail.code == Code::Success, "SPI parity startup");
        expected = exercise(spi, chip);
#endif
        for (Byte pdi = 0x90; pdi <= (map.part == 0x9253 ? 0x95 : 0x97); ++pdi)
            for (bool big : {false,true})
                for (auto wait : {ParallelWait::Fixed, ParallelWait::OpenDrain, ParallelWait::PushPull})
                    for (bool nonPosted : {false,true}) matrix(part,map,pdi,big,wait,nonPosted,expected);
        dieErrors(part,map,0x91);
        for (Byte pdi = 0x90; pdi <= (map.part == 0x9253 ? 0x95 : 0x97); ++pdi) {
            externalReset(part,map,pdi);
            mailbox(part,map,pdi);
            nextPulses(part,map,pdi);
        }
    }
    return failures ? 1 : 0;
}
#else
int main() {}
#endif
