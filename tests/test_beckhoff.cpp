#include <LAN925x/Controller.h>

#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
#include "support/BeckhoffModel.h"
#include "support/SpiVectors.h"

#include <cstdio>

namespace {
using namespace fixture;
using namespace lan925x;
using Code = OperationCode;
constexpr StartupLimits limits{4,4,4};
constexpr std::int64_t end = 50'000;
unsigned failures{};
void check(bool pass, const char* message) {
    if (!pass && ++failures <= 40) std::fprintf(stderr,"%s\n",message);
}

SpiProfile spi(Device device, unsigned mode = 0) {
    return {device, SpiPdi::Beckhoff, 0x1234, static_cast<Byte>(mode), 20'000'000, 20'000'000, true};
}

StartupBoard board(Byte config = 0) { return {0x5678, 0, 1, config}; }

template<class Op, class Result>
Result finish(Op& work, Result result) {
    for (unsigned i = 0; i < 160 && result.detail.code == Code::Pending; ++i) result = work.check();
    check(result.detail.code != Code::Pending, "finite command count");
    return result;
}

void identification(Device device, Map map) {
    for (unsigned mode = 0; mode < 4; ++mode) {
        const auto config = static_cast<Byte>(mode | ((mode & 1u) ? 16u : 0u) | ((mode & 2u) ? 32u : 0u));
        BeckhoffModel model(map, config);
        model.chip.core[0x220] = 0x79;
        model.chip.core[0x221] = 0x4C;
        model.chip.core[0x222] = 0x11;
        const auto p = spi(device, mode);
        Controller owner(model.port(),p,board(config));
        check(model.trace.empty() && hostReadBytes(p) == 8, "silent construction and extended DWORD size");
        const auto probe = owner.probeHost(end, 4);
        check(probe.matched() && probe.attempts == 4 && model.trace.size() == 4 &&
              model.chip.bus.sessions == 4 && owner.state() != AccessState::Ready, "first safe read plus bounded probe");
        if (model.trace.size() >= 4) {
            check(model.trace[0].requested == Bytes{0x0A,0x03,0xFF,0xFF} &&
                  model.trace[1].requested == Bytes{0x83,0x26,0x2C,0xFF,0,0,0,0xFF} &&
                  model.trace[2].requested == Bytes{0x83,0xA6,0x2C,0xFF,0,0,0,0xFF} &&
                  model.trace[3].requested == Bytes{0x82,0x86,0x2C,0xFF,0,0,0,0xFF} &&
                  probe.lastTransfer.received == 8, "literal core, BYTE_TEST, HW_CFG and ID_REV vectors");
        }
        check(probe.beckhoffEvents && probe.beckhoffEvents->bytes == 3 &&
              probe.beckhoffEvents->value == 0x114C79, "three preceding event bytes");
        Controller::Startup startup(owner);
        const auto first = startup.start(end,limits);
        check(first.detail.code == Code::Pending && first.detail.attempts == 1 &&
              first.detail.space == RegisterPath::EscDirect && first.detail.offset == 0x140 &&
              first.detail.phase == OperationPhase::DirectRead && model.trace.size() == 5 &&
              first.beckhoffEvents && first.beckhoffEvents->value == 0x4C79 && !first.hostValue,
              "nonblocking startup yields after the safe PDI byte");
        const auto start = finish(startup,first);
        check(start.detail.code == Code::Success && owner.state() == AccessState::Ready, "all SPI modes and loaded fields");
        const auto field = owner.readField(EscRegister::PdiControl, end, 4);
        check(field.value == 5 && field.beckhoffEvents && field.beckhoffEvents->bytes == 2 &&
              field.beckhoffEvents->value == 0x4C79 && !field.lastCommand, "two earlier event bytes on a core read");
        const auto irq = owner.readIrq(end);
        check(irq.snapshot && irq.snapshot->beckhoffEvents && irq.snapshot->beckhoffEvents->bytes == 3 &&
              irq.snapshot->beckhoffEvents->value == 0x114C79 && !irq.snapshot->earlyStatus &&
              !irq.snapshot->pending() && model.trace.back().requested == Bytes{0x82,0xC6,0x2C,0xFF,0,0,0,0xFF},
              "earlier AL bytes on INT_STS are independent of enabled interrupt sources");

#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
        // Table 3-7 disables WAIT_ACK on this PDI for all four SPI modes.
        Controller::Wake wakeup(owner);
        WakeRequest request{MiiPhy::A,wake::broadcast,
                            {WakePin::WaitAck,device == Device::Lan9253 ? PinPackage::Qfn64 : PinPackage::Tqfp80,2}};
        const auto prior = model.trace.size();
        check(wakeup.startArm(request,end,2,1).detail.code == Code::InvalidRequest &&
              model.trace.size() == prior, "occupied PME pad is refused before CS");
        request.route.occupied = 0;
        auto armed = wakeup.startArm(request,end,2,1);
        for (unsigned i = 0; i < 2048 && armed.detail.code == Code::Pending; ++i) armed = wakeup.check();
        check(armed.detail.code == Code::Success && model.chip.power == 0x4102,
              "Beckhoff clock mode does not enable WAIT_ACK on the shared PME pad");
#endif

        for (const auto bit : {1, 2, 0x10, 0x20}) {
            BeckhoffModel wrong(map,config);
            wrong.chip.core[0x150] ^= static_cast<Byte>(bit);
            Controller wrongOwner(wrong.port(),p,board(config));
            const auto rejected = wrongOwner.startup(end,limits);
            check(rejected.detail.code == Code::ConfigurationMismatch && !rejected.beckhoffEvents &&
                  wrongOwner.state() != AccessState::Ready && !wrong.trace.empty() &&
                  wrong.trace.back().requested == Bytes{0x0A,0x83,0xFF,0xFF},
                  "loaded mode, select and sample mismatches stop at configuration read");
        }
    }
}

struct Effects {
    Bytes read;
    Word ram{}, event{}, timer{}, pending{}, phy{}, logical{};
    std::uint64_t time{};
    std::array<Byte,8> eeprom{};
    unsigned writes{};
    bool operator==(const Effects& r) const {
        return read == r.read && ram == r.ram && event == r.event && timer == r.timer && writes == r.writes &&
               time == r.time && pending == r.pending && phy == r.phy && logical == r.logical && eeprom == r.eeprom;
    }
};

Effects exercise(Controller& owner, IrqModel& chip) {
    Effects result;
    check(owner.writeUserRam(0,4,0x87654321,end,4).detail.code == Code::Success &&
          owner.writeUserRam(1,1,0x0A,end,4,0x0F).detail.code == Code::Success, "direct DWORD and masked byte write");
    result.ram = owner.readUserRam(0,4,end,4).value.value_or(0);
    check(result.ram == 0x87654A21, "little endian core value");

    chip.advanceTimers(0xE2B30987);
    const auto timer = owner.readFreeRun(end);
    result.timer = timer.sample ? timer.sample->ticks : 0;
    chip.latched |= irq::timer;
    check(owner.configureIrq(IrqPin::PushPullLow,true,0,false,end).code == Code::Success &&
          owner.setIrqSources(irq::timer,end).code == Code::Success, "upper system writes");
    const auto irqRead = owner.readIrq(end);
    if (irqRead.snapshot) result.pending = irqRead.snapshot->pending();
    check(chip.asserted() && result.pending == irq::timer, "enabled timer remains pending across IRQ reads");
    chip.core[0x220] = 1;
    Controller::EventRegisters events(owner);
    const auto event = finish(events, events.startPoll(end,4));
    result.event = event.al ? event.al->request : 0;
    check(result.timer == 0xE2B30987 && result.event == 1 &&
          owner.consumeAlControl(end,4).detail.code == Code::Success && !chip.core[0x220],
          "system register value, passive event and one destructive acknowledgement");

    Bytes pattern(180);
    for (unsigned i = 0; i < pattern.size(); ++i) pattern[i] = static_cast<Byte>(37 * i + 19);
    constexpr ManagerSpan mapping{3, SmDirection::PdiWrite, SmMode::Mailbox, 0x2F4C, 180};
    check(chip.configureBuffer(3,0x2F4C,180,true,false), "configure window ending at the upper RAM limit");
    const auto token = owner.bindMapping(mapping);
    check(token.has_value(), "map write window");
    if (token) {
        Controller::BufferTransfer write(owner,*token,mapping);
        const auto result = finish(write,write.startMailbox(
            {0x2F4C,180,{nullptr,pattern.data(),pattern.size()}},true,end,4));
        check(result.detail.code == Code::Success && result.hostBytes == 180 &&
              result.closed == CoreEffect::Completed && !result.lastCommand &&
              !result.detail.open.fifoEngineActive, "direct write through the last RAM byte");
    }
    Bytes received(pattern.size());
    check(chip.networkAccess(3,false,0,received) && received == pattern, "published one complete mailbox");
    result.writes = chip.buffers[3].writes;

    constexpr ManagerSpan inbound{2, SmDirection::PdiRead, SmMode::Buffered, 0x1FFF, 180};
    check(chip.configureBuffer(2,0x1FFF,180,false,true) &&
          chip.networkAccess(2,true,0,pattern), "configure input window and prepare process data");
    const auto input = owner.bindMapping(inbound);
    check(input.has_value(), "map read window");
    if (input) {
        result.read.resize(pattern.size());
        Controller::BufferTransfer read(owner,*input,inbound);
        const auto got = finish(read,read.startProcessImage(
            {result.read.data(),nullptr,result.read.size()},true,end,4));
        check(got.imageValid() && got.hostBytes == 180 && !got.hostWords &&
              result.read == pattern, "long read with one manager handoff");
    }
    chip.core[0x600] = 0x11;
    chip.core[0x603] = 0xEF;
    const auto fmmu = owner.readFmmu(0,end,4);
    if (fmmu.fmmu) result.logical = fmmu.fmmu->logicalStart;
    check(result.logical == 0xEF000011, "mapping observation");
    Controller::DcRead clock(owner);
    chip.systemNs = 0x1234567887654321ULL;
    const auto dc = finish(clock,clock.start(DcSource::System,end,4));
    if (dc.sample)
        if (const auto* t = std::get_if<SystemTime<std::uint64_t>>(&dc.sample->value)) result.time = t->ns;
    check(result.time == chip.systemNs && chip.systemLatches == 1, "two DWORDs from one time latch");
    Controller::Mii service(owner);
    const auto mi = finish(service,service.startRead(MiiPhy::A,2,end,4,4));
    result.phy = mi.data.value_or(0);
    check(mi.detail.code == Code::Success && result.phy == 7 && chip.miReads == 1 &&
          mi.restored && mi.release == CoreEffect::Completed && !chip.core[0x517], "MII read and release");
    chip.core[0x500] = 1;
    chip.eeprom.resize(128);
    for (unsigned i = 0; i < 8; ++i) chip.eeprom[120+i] = static_cast<Byte>(0xB0+i);
    chip.busyReads = 1;
    Controller::EepromRead eeprom(owner);
    const auto ee = finish(eeprom,eeprom.start(60,64,end,2,2));
    if (ee.data) result.eeprom = *ee.data;
    check(ee.detail.code == Code::Success && ee.detail.attempts == 24 && chip.eepromReads == 1 &&
          result.eeprom.front() == 0xB0 && result.eeprom.back() == 0xB7 &&
          ee.release == CoreEffect::Completed && !chip.core[0x501], "EEPROM last window and verified release");
    return result;
}

void parity(Device device, Map map) {
    BeckhoffModel model(map);
    Controller owner(model.port(131),spi(device),board());
    check(owner.startup(end,limits).detail.code == Code::Success,"Beckhoff parity setup");
    const auto first = model.trace.size();
    const auto got = exercise(owner,model.chip);
    (void)got;
    const auto read = [](Bytes header, std::size_t payload) {
        header.resize(header.size() + payload);
        header.back() = 0xFF;
        return header;
    };
    Bytes writeFirst{0x7A,0x66,0x30}, writeLast{0x7E,0x5E,0x30};
    for (unsigned i = 0; i < 180; ++i)
        (i < 127 ? writeFirst : writeLast).push_back(static_cast<Byte>(37 * i + 19));
    const std::vector<Bytes> expected{writeFirst, writeLast, {0xFF,0xFB,0xFF,0xFF},
                                     read({0,6,0x2C,0xFF},127), read({3,0xFE,0x2C,0xFF},52)};
    std::vector<Bytes> ramFrames;
    for (auto i = first; i < model.trace.size(); ++i) {
        const auto& s = model.trace[i];
        if (s.requested == expected[2] || (s.requested.size() >= 3 &&
            (s.requested[1] & 7) == 6 && (s.requested[2] & 0xE0) == 0x20 &&
            s.requested[0] < 0x80)) ramFrames.push_back(s.requested);
    }
    check(ramFrames == expected && model.chip.bus.sessions == model.trace.size(),
          "five exact RAM frames with one CS each, including both boundary splits");
    check(std::count_if(model.trace.begin(),model.trace.end(),[](const Session& s) {
              return s.requested == Bytes{0x82,0xA6,0x30,1,1,0,0};
          }) == 1, "one extended IRQ_CFG write without a wait byte");
    for (const auto& s : model.trace)
        check(s.released && s.clocked == s.requested.size() && s.reported.received == s.clocked &&
              !s.staged && !s.launched && s.error == Error::None, "complete direct full-duplex frame without CSR");
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    IrqModel normal(map);
    normal.hooks.observing = [&] { normal.bus.advance(1); };
    Controller direct(normal.port(131),testSpi(device,map,12'000'000),board());
    check(direct.startup(end,limits).detail.code == Code::Success && exercise(direct,normal) == got,
          "register, system, AL event and process-window effects match 82h");
#endif
}

// Prompt 53's cyclic stack exchange, with the same 64-byte port on both maps.
Bytes cycle(Controller& owner, IrqModel& chip, unsigned bytes) {
    constexpr ManagerSpan rx{2,SmDirection::PdiRead,SmMode::Buffered,0x1100,16};
    constexpr ManagerSpan tx{3,SmDirection::PdiWrite,SmMode::Buffered,0x1130,112};
    Bytes command(16,0x9E), read(16), image(112), peer(112);
    for (unsigned i = 0; i < image.size(); ++i) image[i] = static_cast<Byte>(80+i);
    check(chip.configureBuffer(2,0x1100,16,false,true) && chip.configureBuffer(3,0x1130,112,false,false) &&
          chip.networkAccess(2,true,0,command), "prepare cyclic pair");
    const auto input = owner.bindMapping(rx), output = owner.bindMapping(tx);
    if (!input || !output) {
        check(false,"bind cyclic pair");
        return {};
    }
    constexpr auto effects = spanEffect::bufferStart | spanEffect::bufferEnd;
    const auto before = chip.bus.sessions;
    const auto rd = owner.readSpan({0x1100,16,{read.data(),nullptr,16}},end,1,{effects,*input});
    const auto wr = owner.writeSpan({0x1130,112,{nullptr,image.data(),112}},end,1,{effects,*output});
    check(rd.detail.code == Code::Success && wr.detail.code == Code::Success &&
          rd.completedEffects == effects && wr.completedEffects == effects &&
          rd.detail.attempts == 1 && wr.detail.attempts == 2 && chip.bus.sessions == before + 3 &&
          rd.detail.sent + wr.detail.sent == bytes && rd.detail.received + wr.detail.received == bytes &&
          read == command && chip.networkAccess(3,false,0,peer) && peer == image,
          "three full-duplex commands publish one complete stack image");
    return peer;
}

void stackAndReset(Device device, Map map) {
    BeckhoffModel model(map);
    Controller owner(model.port(),spi(device),board());
    check(owner.startup(end,limits).detail.code == Code::Success, "stack startup");
    const auto first = model.trace.size();
    const auto image = cycle(owner,model.chip,135);
    Bytes read(19), head{0x89,0x84}, tail{0x8B,0x74};
    read[0] = 0x88;
    read[1] = 3;
    read[2] = read.back() = 0xFF;
    for (unsigned i = 0; i < 112; ++i) (i < 62 ? head : tail).push_back(static_cast<Byte>(80+i));
    check(model.trace.size() == first+3 && model.trace[first].requested == read &&
          model.trace[first+1].requested == head && model.trace[first+2].requested == tail,
          "literal 19, 64 and 52 byte cyclic frames");
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    IrqModel normal(map);
    normal.hooks.observing = [&] { normal.bus.advance(1); };
    Controller direct(normal.port(),testSpi(device,map,12'000'000),board());
    check(direct.startup(end,limits).detail.code == Code::Success && cycle(direct,normal,139) == image,
          "stack image matches Microchip direct SPI");
#endif

    Controller::Reset reset(owner);
    const auto start = model.trace.size();
    auto r = reset.start(ResetScope::Chip,200'000,4);
    for (unsigned i = 0; i < 10 && r.detail.code == Code::Pending; ++i) {
        if (r.checkAfterUs) {
            check(model.chip.drivingReset() && *r.checkAfterUs >= model.chip.bus.nowUs + 80'000,
                  "hold measured after last key");
            model.chip.bus.nowUs = *r.checkAfterUs;
        }
        r = reset.check();
    }
    check(r.detail.code == Code::Success && !r.lastCommand && r.detail.attempts == 8 &&
          model.trace.size() == start+8 && model.trace[start+2].requested == Bytes{2,12,0x52} &&
          model.trace[start+3].requested == Bytes{2,12,0x45} && model.trace[start+4].requested == Bytes{2,12,0x53} &&
          model.trace[start+4].reset && model.trace[start+5].miso == Bytes(8) &&
          owner.state() != AccessState::Ready, "three key writes, ignored cycle, signature and READY");
    ++model.chip.generation;
    check(owner.startup(200'000,limits).detail.code == Code::Success, "fresh startup after simulated reset");
}

void interruptedReads(Device device, Map map) {
    BeckhoffModel model(map);
    Controller owner(model.port(),spi(device),board());
    check(owner.startup(end,limits).detail.code == Code::Success,"interrupted read setup");
    Controller::DcRead clock(owner);
    const auto first = model.trace.size();
    const auto low = clock.start(DcSource::System,end,4);
    model.next.loseAfter = 0;
    const auto high = clock.check();
    check(low.detail.code == Code::Pending && high.detail.code == Code::LengthMismatch && !high.sample &&
          high.snapshotRead == CoreEffect::Completed && model.chip.systemLatches == 1 &&
          model.trace.size() == first+2 && model.trace[first].requested == Bytes{0x48,0x83,0xFF,0,0,0,0xFF} &&
          model.trace.back().requested == Bytes{0x48,0xA3,0xFF,0,0,0,0xFF} &&
          owner.state() == AccessState::Uncertain, "lost timestamp half withholds the sample without relatching");
    check(owner.startup(end,limits).detail.code == Code::Success, "recover after lost time sample");
    model.next.stopAfter = 5;
    const auto result = owner.readField(SystemRegister::ByteTest,end,4);
    check(result.detail.code == Code::LengthMismatch && !result.value && !result.beckhoffEvents &&
          result.detail.attempt.received == 5 && result.detail.attempt.requested == 8 &&
          model.chip.core[0x30E] == 0x50, "short system read loses termination and publishes no data");
}

void errors(Device device, Map map) {
    BeckhoffModel model(map);
    auto port = model.port();
    Controller owner(port,spi(device),board());
    check(owner.startup(end,limits).detail.code == Code::Success, "diagnostic fixture setup");
    {
        // The independent equipment control uses extended READ without
        // a wait byte. Command 2 occupies bits 4:2 after address bit 13.
        Bytes tx{0x83,0x26,0x28,0,0,0,0xFF}, reply(7);
        (void)port.exchange(port.context,tx.data(),reply.data(),tx.size(),end);
        check(model.trace.back().error == Error::None &&
              Bytes(reply.begin()+3,reply.end()) == Bytes{0x21,0x43,0x65,0x87},
              "equipment no-wait read of BYTE_TEST");
        tx[2] = 0x24;
        (void)port.exchange(port.context,tx.data(),reply.data(),tx.size(),end);
        check(model.trace.back().error == Error::Opcode, "reserved command cannot read BYTE_TEST");
    }
    for (unsigned i = 0; i < 10; ++i) {
        Bytes tx{0x7C,0x03,0xFF,0x00,0xFF}, rx(5);
        // Missing terminator, early terminator, read while busy, then
        // every nonzero modulo-eight clock count after a write.
        if (i == 0) tx[4] = 0;
        if (i == 1) tx[3] = 255;
        if (i == 2) model.next.busyAtCommand = true;
        if (i >= 3) {
            tx = {0x7C,0x04,0xA5};
            model.extraBits = i - 2;
        }
        const auto before = model.chip.core[0xF80];
        (void)port.exchange(port.context,tx.data(),rx.data(),tx.size(),end);
        Controller::Diagnostics diagnostics(owner);
        const auto view = finish(diagnostics,diagnostics.startSnapshot(end,4));
        const auto error = view.snapshot.pdiError();
        const auto* decoded = error ? std::get_if<BeckhoffError>(&error->decoded) : nullptr;
        const auto expected = i == 0 ? 0x50u : i == 1 ? 0x60u : i == 2 ? 0x48u : 0x80u + i - 2;
        check(view.detail.code == Code::Success && error && decoded && error->raw == expected &&
              decoded->commandBits21 == (i < 3 ? 1 : 2) &&
              decoded->clocksModulo8 == (i < 3 ? 0 : i - 2) &&
              decoded->terminationMissing == (i == 0) && decoded->terminationError == (i == 1) &&
              decoded->readBusy == (i == 2) &&
              model.chip.core[0xF80] == before, "all Beckhoff diagnostic bits and faulty register write discard");
    }
    check(model.chip.core[0x30D] == 10, "PDI error counter increments for each violation");
    const Bytes writeRam{0x80,0x04,0xA5};
    Bytes rx(3);
    model.extraBits = 1;
    (void)port.exchange(port.context,writeRam.data(),rx.data(),rx.size(),end);
    Bytes value(1);
    Controller::FifoRead read(owner);
    check(finish(read,read.startScratch({0x1000,1,SmDirection::PdiRead},
          {0x1000,1,{value.data(),nullptr,1}},end,4)).detail.code == Code::Success &&
          value.front() == 0xA5 && model.chip.core[0x30D] == 11,
          "faulty RAM write can still modify completed bytes");
}

void interruptedWindow(Device device, Map map) {
    BeckhoffModel model(map);
    Controller owner(model.port(),spi(device),board());
    check(owner.startup(end,limits).detail.code == Code::Success, "interrupted window setup");
    const Bytes source{0x41,0x52,0x63};
    constexpr ManagerSpan mapping{3, SmDirection::PdiWrite, SmMode::Mailbox, 0x1FFF, 3};
    check(model.chip.configureBuffer(3,0x1FFF,3,true,false), "mapped write crosses extension boundary");
    const auto token = owner.bindMapping(mapping);
    check(token.has_value(), "interrupted window mapping");
    if (!token) return;
    Controller::BufferTransfer write(owner,*token,mapping);
    const RamSpan span{0x1FFF,3,{nullptr,source.data(),source.size()}};
    const auto first = model.trace.size();
    const auto started = write.startMailbox(span,true,end,4);
    check(started.detail.code == Code::Pending && started.hostBytes == 1 &&
          started.opened == CoreEffect::Completed && started.closed == CoreEffect::None,
          "first frame opens the mailbox and confirms one byte");
    model.next.loseAfter = 0;
    const auto lost = write.check();
    check(lost.detail.code == Code::LengthMismatch && lost.hostBytes == 1 && lost.possibleBytes == 3 &&
          lost.detail.open.bufferPossiblyOpened && lost.detail.open.writePossiblyCommitted &&
          !lost.detail.open.fifoEngineActive && lost.closed == CoreEffect::Possible && !lost.beckhoffEvents,
          "lost final reply leaves a possible close and possible write, with one confirmed byte");
    const auto stopped = model.trace.size();
    check(stopped == first + 2 && model.trace[first].requested == Bytes{0xFF,0xFC,0x41} &&
          model.trace[first + 1].requested == Bytes{0,6,0x30,0x52,0x63}, "no retry on an accepted frame");
    Bytes peer(source.size());
    check(model.chip.networkAccess(3,false,0,peer) && peer == source, "peer can observe the committed mailbox");
    check(write.startMailbox(span,true,end,4).detail.code != Code::Success && model.trace.size() == stopped,
          "uncertain mailbox blocks another dispatch");
}

void partialRamWrite(Device device, Map map) {
    BeckhoffModel model(map);
    Controller owner(model.port(8),spi(device),board());
    check(owner.startup(end,limits).detail.code == Code::Success, "minimum port startup");
    const auto prior = model.trace.size();
    const Bytes data{0x39,0xC5};
    const RamBuffer buffer{nullptr,data.data(),data.size()};
    Controller::FifoWrite write(owner);
    const auto invalid = write.startScratch({0x2FFF,2,SmDirection::PdiWrite},{0x2FFF,2,buffer},end,1);
    check(invalid.detail.code == Code::InvalidRequest && model.trace.size() == prior,
          "RAM cannot cross into the upper system window");
    model.chip.ram.back() = 0xAE;
    model.next.stopAfter = 4;
    const auto partial = write.startScratch({0x2FFE,2,SmDirection::PdiWrite},{0x2FFE,2,buffer},end,1);
    check(partial.detail.code == Code::LengthMismatch && partial.detail.open.writePossiblyCommitted &&
          !partial.detail.open.fifoEngineActive && !partial.beckhoffEvents &&
          partial.hostBytes == 0 && partial.possibleBytes == 2 && model.trace.size() == prior+1 &&
          model.trace.back().requested == Bytes{0x7F,0xF6,0x30,0x39,0xC5} &&
          model.chip.ram[8190] == 0x39 && model.chip.ram.back() == 0xAE &&
          write.check().detail.code == Code::InvalidRequest && model.trace.size() == prior+1,
          "partial final RAM frame can change a prefix without replay");
}

void refusalsAndFailures() {
    BeckhoffModel model(direct53);
    auto p = spi(Device::Lan9252);
    check(!probeHost(p,model.port(),end,4).matched() && model.trace.empty(), "LAN9252 silent");
    p = spi(Device::Lan9253);
    auto badPort = model.port();
    badPort.beckhoff.reset();
    check(!probeHost(p,badPort,end,4).matched() && model.trace.empty(), "declaration required before CS");
    auto shortIdle = model.port();
    shortIdle.beckhoff->inactiveNs = 239;
    check(probeHost(p,shortIdle,end,4).detail.code == Code::InvalidPort && model.trace.empty(),
          "assumed inactive time enforced before CS");
    check(probeHost(p,model.port(7),end,4).detail.code == Code::FrameTooLarge && model.trace.empty(),
          "require capacity for upper-map identity before CS");
    check(probeHost(p,model.port(),18,4).detail.code == Code::Deadline && model.trace.empty(),
          "reserve all four minimum probe frames and inactive time before CS");
    auto wrongPdi = p;
    wrongPdi.pdi = SpiPdi::Compatibility;
    check(!probeHost(wrongPdi,model.port(),end,4).matched() && model.trace.empty(),
          "Beckhoff board declaration never emits a Microchip instruction");
    auto fast = p;
    fast.clockHz = fast.boardLimitHz = 20'000'001;
    check(!probeHost(fast,model.port(),end,4).matched() && model.trace.empty(), "20 MHz ET1100 ceiling");
    model.chip.core[0x140] = 0x82;
    check(!probeHost(p,model.port(),end,4).matched() && model.trace.size() == 1 &&
          model.trace.back().requested == Bytes{0x0A,3,255,255}, "wrong loaded PDI stops after one safe read");
    model.chip.core[0x140] = 5;
    model.chip.revision = 0x2345;
    const auto wrongId = probeHost(p,model.port(),end,1);
    check(wrongId.status == ProbeStatus::WrongRevision && !wrongId.beckhoffEvents &&
          wrongId.attempts == 4, "failed identification withholds address samples");
    model.chip.revision = 0x1234;
    const auto prior = model.trace.size();
    Controller mismatched(model.port(),p,board(16));
    check(mismatched.startup(end,limits).detail.code == Code::ConfigurationMismatch &&
          model.trace.size() == prior, "wrong CS declaration stops before GPIO traffic");
    for (unsigned i = 0; i < 5; ++i) {
        BeckhoffModel faulted(direct53), peer(direct53);
        Controller owner(faulted.port(),p,board()), other(peer.port(),p,board());
        check(owner.startup(end,limits).detail.code == Code::Success &&
              other.startup(end,limits).detail.code == Code::Success, "independent owners ready");
        const auto before = faulted.trace.size();
        if (i == 0) faulted.next.refuse = true;
        if (i == 1) faulted.next.stopAfter = 2;
        if (i == 2) faulted.next.loseAfter = 0;
        if (i == 3) faulted.next.lateAfter = faulted.next.resetAfter = 3;
        if (i == 4) faulted.next.releaseAfter = 3;
        const auto written = owner.writeUserRam(0,1,0x5E,end,4);
        const auto& d = written.detail;
        check(d.code != Code::Success && d.open.writePossiblyCommitted == (i != 0) &&
              d.open.busNotReleased == (i == 4) && d.attempt.deadlineReached == (i == 3) &&
              d.attempt.generationChanged == (i == 3) && !d.open.csrCommandOutstanding &&
              !d.open.fifoEngineActive && faulted.trace.size() - before == unsigned(i != 0),
              "preserve refusal, short, lost, late, reset and failed CS separately");
        if (i != 0) {
            const auto stopped = faulted.trace.size();
            check((i < 2 || faulted.chip.core[0xF80] == 0x5E) &&
                  owner.writeUserRam(0,1,0xBF,end,4).detail.code == Code::NotReady &&
                  faulted.trace.size() == stopped, "no replay after a possibly accepted write");
        }
        check(other.writeUserRam(0,1,0x91,end,4).detail.code == Code::Success, "peer use remains independent");
    }
}
} // namespace

int main() {
    refusalsAndFailures();
    for (auto map : {direct53,direct54}) {
        const auto device = map.part == 0x9253 ? Device::Lan9253 : Device::Lan9254;
        identification(device,map);
        parity(device,map);
        stackAndReset(device,map);
        interruptedReads(device,map);
        errors(device,map);
        interruptedWindow(device,map);
        partialRamWrite(device,map);
    }
    return failures ? 1 : 0;
}
#else
int main() {
    lan925x::SpiProfile p{lan925x::Device::Lan9253,lan925x::SpiPdi::Beckhoff,0x1234,0,10000000,10000000,true};
    return lan925x::hostReadBytes(p) == 0 ? 0 : 1;
}
#endif
