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
        const auto start = owner.startup(end, limits);
        check(start.detail.code == Code::Success && owner.state() == AccessState::Ready, "all SPI modes and loaded fields");
        const auto field = owner.readField(EscRegister::PdiControl, end, 4);
        check(field.value == 5 && field.beckhoffEvents && field.beckhoffEvents->bytes == 2 &&
              field.beckhoffEvents->value == 0x4C79 && !field.lastCommand, "two earlier event bytes on a core read");

        BeckhoffModel wrong(map,config);
        wrong.chip.core[0x150] ^= 0x20;
        Controller wrongOwner(wrong.port(),p,board(config));
        check(wrongOwner.startup(end,limits).detail.code == Code::ConfigurationMismatch &&
              wrongOwner.state() != AccessState::Ready, "reject sample mode mismatched against loaded configuration");
    }
}

struct Effects {
    Bytes read;
    Word ram{}, event{}, timer{};
    unsigned writes{};
    bool operator==(const Effects& r) const {
        return read == r.read && ram == r.ram && event == r.event && timer == r.timer && writes == r.writes;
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
    return result;
}

void parity(Device device, Map map) {
    BeckhoffModel model(map);
    Controller owner(model.port(131),spi(device),board());
    check(owner.startup(end,limits).detail.code == Code::Success,"Beckhoff parity setup");
    const auto got = exercise(owner,model.chip);
    (void)got;
    const auto frame = [&](const Bytes& prefix,std::size_t n) {
        return std::any_of(model.trace.begin(),model.trace.end(),[&](const Session& s) {
            return s.requested.size() == n && std::equal(prefix.begin(),prefix.end(),s.requested.begin());
        });
    };
    check(frame({0xFF,0xFB,0xFF,0xFF},4) && frame({0,6,0x2C,0xFF},131) &&
          frame({0x7A,0x66,0x30,19},130),
          "literal splits, extended read cap and no write filler");
    for (const auto& s : model.trace)
        check(s.released && s.clocked == s.requested.size() && s.error == Error::None, "complete retired frame");
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    IrqModel normal(map);
    normal.hooks.observing = [&] { normal.bus.advance(1); };
    Controller direct(normal.port(131),testSpi(device,map,12'000'000),board());
    check(direct.startup(end,limits).detail.code == Code::Success && exercise(direct,normal) == got,
          "register, system, AL event and process-window effects match 82h");
#endif
}

void errors(Device device, Map map) {
    BeckhoffModel model(map);
    auto port = model.port();
    Controller owner(port,spi(device),board());
    check(owner.startup(end,limits).detail.code == Code::Success, "diagnostic fixture setup");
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

void refusalsAndFailures() {
    BeckhoffModel model(direct53);
    auto p = spi(Device::Lan9252);
    check(!probeHost(p,model.port(),end,4).matched() && model.trace.empty(), "LAN9252 silent");
    p = spi(Device::Lan9253);
    auto badPort = model.port();
    badPort.beckhoff.reset();
    check(!probeHost(p,badPort,end,4).matched() && model.trace.empty(), "declaration required before CS");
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
    Controller mismatched(model.port(),p,board(16));
    check(mismatched.startup(end,limits).detail.code == Code::ConfigurationMismatch &&
          model.trace.size() == 1, "wrong CS declaration stops before GPIO traffic");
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
        errors(device,map);
    }
    return failures ? 1 : 0;
}
#else
int main() {
    lan925x::SpiProfile p{lan925x::Device::Lan9253,lan925x::SpiPdi::Beckhoff,0x1234,0,10000000,10000000,true};
    return lan925x::hostReadBytes(p) == 0 ? 0 : 1;
}
#endif
