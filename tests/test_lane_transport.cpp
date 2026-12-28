#include <LAN925x/Controller.h>
#include "support/FifoRig.h"
#include "support/IrqModel.h"

#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
#include <string>

namespace {
using namespace fifo_test;
using L = LaneFormat;
constexpr StartupLimits limits{2,1,1};

StartupBoard board(Part p) {
    return p.modern() ? StartupBoard{0x5678,0,1,0} : StartupBoard{0x5678,0,1};
}

struct Rig {
    IrqModel chip;
    Controller owner;
    Rig(Part p, L format = L::QuadIo, Word idle = 105, Word hz = 0)
        : chip(p.map), owner(chip.lanePort(4,idle),format,
              testSpi(p.device,p.map,hz ? hz : p.direct() ? 10'000'000 : 80'000'000),board(p)) {
        check(owner.startup(deadline,limits).detail.code == C::Success,"lane startup");
        chip.log.clear();
        chip.bus.sessions = 0;
    }
};

// One hex digit per rising SCK sample, bit i on SIOi. The slash is
// the falling edge when drive passes from the host to the controller.
std::string pins(const Session& s) {
    if (!s.phases) return {};
    const auto& f = *s.phases;
    std::string result;
    std::size_t offset{};
    const auto phase = [&](LanePhase p, const Bytes& bytes) {
        if (!p.bytes && p.lanes == 0) return;
        if (!p.bytes || (p.lanes != 1 && p.lanes != 2 && p.lanes != 4) ||
            offset > bytes.size() || p.bytes > bytes.size()-offset) {
            result += '?';
            return;
        }
        for (std::size_t i = 0; i < p.bytes; ++i) {
            const unsigned b = bytes[offset++];
            for (unsigned bit = 8; bit; bit -= p.lanes)
                result += "0123456789ABCDEF"[(b >> (bit-p.lanes)) & ((1u << p.lanes)-1)];
        }
    };
    phase(f.command,s.requested);
    phase(f.address,s.requested);
    phase(f.length,s.requested);
    phase(f.dummy,s.requested);
    if (f.read) result += '/';
    phase(f.data,f.read ? s.miso : s.requested);
    return result;
}

// DS00001909A figures 10-6 through 10-10, 10-12 through 10-16.
// DS00003421B/3422B figures 9-8 through 9-12, 9-14 through 9-18.
// BYTE_TEST 0064 returns 21 43 65 87. IRQ_CFG 0054 takes 11 01 00 A5.
struct Samples {
    L format;
    const char *read, *length, *dummy, *rx, *write;
};
constexpr Samples vectors[]{
    {L::DualData,"00111011" "0000000001100100","00000100","00000000","0201100312112013",
     "00110010" "0000000001010100" "0101000100002211"},
    {L::DualIo,"10111011" "00001210","0010","00000000","0201100312112013",
     "10110010" "00001110" "0101000100002211"},
    {L::QuadData,"01101011" "0000000001100100","00000100","00000000","21436587",
     "01100010" "0000000001010100" "110100A5"},
    {L::QuadIo,"11101011" "0064","04","00000000","21436587","11100010" "0054110100A5"},
    {L::Sqi,"0B0064","04","000000","21436587","020054110100A5"}
};

void samples(Part p, const Samples& v) {
    const bool sqi = v.format == L::Sqi;
    Rig r(p,sqi ? L::QuadIo : v.format);
    auto& c = r.owner;
    auto& m = r.chip;
    if (sqi) {
        check(c.setSqi(true,deadline).code == C::Success && m.sqi &&
              pins(m.log.back()) == "00111000","eight EQIO clocks");
        check(c.setSqi(true,deadline).code == C::InvalidRequest && m.bus.sessions == 1,"no second EQIO");
    }
    const auto read = c.readField(SystemRegister::ByteTest,deadline,1);
    const auto expected = std::string(v.read) + (p.modern() ? v.length : "") + v.dummy + "/" + v.rx;
    check(read.value == 0x87654321 && read.detail.attempts == 1 && pins(m.log.back()) == expected,
          "independent address, length, turnaround and data samples");
    const auto write = c.configureIrq(IrqPin::PushPullHigh,true,0xA5,false,deadline);
    check(write.code == C::Success && write.attempts == 1 && write.sent == 7 && write.received == 7 &&
          pins(m.log.back()) == v.write && m.config == 0xA5000111,"IRQ_CFG samples and effect");
    check(c.setSqi(false,deadline).code == C::Success && !m.sqi &&
          pins(m.log.back()) == (sqi ? "FF" : "11111111") && m.bus.sessions == (sqi ? 4u : 3u),
          "RSTQIO uses current mode");
    check(c.probeHost(deadline,1).matched() && m.log.back().phases->command.lanes == 1,"SPI after RSTQIO");
}

void malformed(Part p) {
    Rig r(p);
    auto& chip = r.chip;
    check(r.owner.readField(SystemRegister::ByteTest,deadline,1).value.has_value(),"reference read");
    const auto original = chip.log.back();
    const auto port = chip.lanePort();
    auto tx = original.requested;
    Bytes rx(tx.size());
    const auto send = [&](LaneFrame phases) {
        return port.exchange(port.context,phases,tx.data(),rx.data(),deadline);
    };
    auto f = *original.phases;
    --f.dummy.bytes;
    check(send(f).nativeError && chip.log.back().error == Error::Dummy,"missing dummy");
    f = *original.phases;
    f.address.lanes = 2;
    check(send(f).nativeError && chip.log.back().error == Error::Address,"wrong address lanes");
    f = *original.phases;
    tx[2] = 0x46;
    check(send(f).nativeError && chip.log.back().error == Error::Address,"reversed nibbles");
    chip.sqi = true;
    tx[0] = 3;
    f.command.lanes = 4;
    check(send(f).nativeError && chip.log.back().error == Error::Opcode,"no slow READ in SQI");
}

void lostMode(Part p, bool enter, unsigned fault) {
    Rig r(p), other(p);
    auto& m = r.chip;
    auto& c = r.owner;
    if (p.direct()) m.hooks.observing = [&] { m.bus.advance(1); };
    if (!enter) check(c.setSqi(true,deadline).code == C::Success,"initial EQIO");
    const auto before = m.log.size();
    auto& f = m.fault(before+1);
    C expected = C::LengthMismatch;
    switch (fault) {
    case 0: f.refuse = true; expected = C::TransferError; break;
    case 1: f.stopAfter = 0; break;
    case 2: f.loseAfter = 0; break;
    case 3: f.releaseAfter = 1; expected = C::CleanupError; break;
    case 4: f.lateAfter = 1; expected = C::Deadline; break;
    case 5: f.resetAfter = 1; expected = C::Invalidated; break;
    case 6: f.report = SpiTransfer{1,0,-12,-6,ClockActivity::NotStarted}; expected = C::TransferError; break;
    }
    const auto d = c.setSqi(enter,deadline);
    check(d.operation == Operation::LaneMode && d.code == expected && d.attempts == 1 &&
          d.attempt.requested == 1 && d.attempt.clockConflict == (fault == 6) &&
          d.attempt.lateReturn() == (fault == 4) && d.attempt.generationChanged == (fault == 5) &&
          d.nativeError == (fault == 0 ? -9 : fault == 6 ? -12 : 0) &&
          d.cleanupError == (fault == 3 || fault == 6 ? -6 : 0) &&
          flags(d.open,false,false,fault != 0,fault == 3 || fault == 6) &&
          !d.open.eepromClaimUnresolved && !d.open.eepromCommandOutstanding &&
          !d.open.miiClaimUnresolved && !d.open.miiCommandOutstanding &&
          m.log.size() == before+1 && m.bus.sessions == before+unsigned(fault != 0) &&
          m.sqi == (fault < 2 ? !enter : fault != 5 && enter),"single attempt mode fault and effects");
    check(other.owner.probeHost(deadline,1).matched() && !other.chip.sqi,"independent binding");
    if (!fault) {
        check(c.state() == AccessState::Ready && c.probeHost(deadline,1).matched(),"refusal preserves mode");
        return;
    }
    if (d.open.busNotReleased) m.release();
    if (fault != 5) {
        check(c.invalidate() && !c.probeHost(2*deadline,1).matched() &&
              c.startup(2*deadline,limits).detail.open.writePossiblyCommitted &&
              c.setSqi(false,2*deadline).code != C::Success && m.log.size() == before+1,
              "unknown mode blocks even rediscovery");
        m.reset();
    }
    check(c.startup(2*deadline,limits).detail.code == C::Success && !m.sqi &&
          m.log[before+1].requested[0] == 0xEB,"external reset restores SPI");
}

void discoveryRace(Part p) {
    for (bool revoked : {false,true}) {
        Rig r(p);
        auto& m = r.chip;
        auto& c = r.owner;
        check(c.setSqi(true,deadline).code == C::Success,"enter before race");
        if (revoked) check(c.notify(OwnerEvent::ExternalReset),"revoke before observation");
        unsigned count{};
        m.hooks.observing = [&] {
            ++count;
            if (revoked && count == 2) m.reset();
            if (!revoked) m.bus.advance(count == 1 ? -1 : 1);
        };
        const auto result = c.probeHost(deadline,1);
        check(result.status == (revoked ? ProbeStatus::Invalidated : ProbeStatus::ClockError) &&
              !result.attempts && m.log.size() == 1,
              revoked ? "no stale width across revocation" : "first observation regression");
        m.hooks.observing = {};
        if (revoked && count == 1) m.reset();
        check(c.startup(deadline,limits).detail.code == C::Success && m.sqi != revoked,
              "new discovery uses matching width");
    }
}

void resets(Part p) {
    for (auto scope : {ResetScope::Chip,ResetScope::Digital,ResetScope::EtherCatCore}) {
        Rig r(p);
        check(r.owner.setSqi(true,deadline).code == C::Success,"SQI before reset");
        if (p.direct()) r.chip.hooks.observing = [&] { r.chip.bus.advance(1); };
        Controller::Reset reset(r.owner);
        auto result = reset.start(scope,deadline,3);
        for (unsigned i = 0; i < 24 && result.detail.code == C::Pending; ++i) {
            if (result.checkAfterUs) r.chip.bus.nowUs = *result.checkAfterUs;
            result = reset.check();
        }
        const bool retained = scope == ResetScope::EtherCatCore;
        const auto& poll = r.chip.log.back();
        check(result.detail.code == C::Success && r.chip.sqi == retained &&
              poll.requested[0] == (retained ? 0x0B : 0xEB) && poll.phases &&
              poll.phases->command.lanes == (retained ? 4 : 1),"reset domain selects recovery width");
        if (retained) {
            const auto before = r.chip.log.size();
            check(r.owner.startup(deadline,limits).detail.code == C::Invalidated &&
                  r.chip.log.size() == before,"core reset keeps generation closed");
            r.chip.reset();
            check(r.owner.startup(deadline,limits).detail.code == C::Success &&
                  r.chip.log[before].requested[0] == 0xEB,"independent reset restores SPI");
        }
    }
    Rig r(p);
    check(r.owner.setSqi(true,deadline).code == C::Success && r.owner.invalidate() &&
          r.owner.startup(deadline,limits).detail.code == C::Success && r.chip.sqi,"retain known mode");
    r.chip.reset();
    const auto count = r.chip.log.size();
    check(r.owner.readField(SystemRegister::ByteTest,deadline,1).detail.code == C::Invalidated &&
          r.chip.log.size() == count && r.owner.startup(deadline,limits).detail.code == C::Success &&
          !r.chip.sqi,"reset between commands");
}

void pollLimits(Part p) {
    Rig r(p);
    auto& owner = r.owner;
    const auto now = r.chip.bus.nowUs;
    // At 65535 status polls, 6300 CSR polls fit nine bytes per
    // exchange but exceed UINT32_MAX at either 11 or 12 bytes.
    Controller::Mii mi(owner);
    check(mi.startRead(MiiPhy::A,2,now,65535,6300).detail.code == C::InvalidRequest,
          "MII count includes quad framing");
#if defined(LAN925X_ENABLE_EEPROM_WRITE) && LAN925X_ENABLE_EEPROM_WRITE
    Controller::EepromMaintenance maintenance(owner);
    check(maintenance.startReload(now,65535,6300).detail.code == C::InvalidRequest,
          "reload count includes quad framing");
#endif
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    Controller::Power power(owner);
    check(power.startSleep({PowerMode::D3,false,true},now,32000,6300).detail.code == C::InvalidRequest,
          "D3 count covers both PHY claims");
#endif
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
    Controller::Wake wakeup(owner);
    check(wakeup.startObserve(MiiPhy::A,now,1000,9600).detail.code == C::InvalidRequest,
          "wake count covers all claims");
#endif
    check(r.chip.log.empty() && owner.state() == AccessState::Ready,"oversized plans are silent");
    Controller::EepromRead read(owner);
    for (bool sqi : {false,true}) {
        if (sqi) check(owner.setSqi(true,deadline).code == C::Success,"change framing for next plan");
        const auto bytes = (p.modern() ? 12u : 11u) - unsigned(sqi);
        const auto fields = 65535u + (p.modern() ? 22u : 21u);
        const auto last = UINT32_MAX / bytes / fields - 3;
        const auto end = r.chip.bus.nowUs;
        check(read.start(0,64,end,65535,std::uint16_t(last+1)).detail.code == C::InvalidRequest &&
              read.start(0,64,end,65535,std::uint16_t(last)).detail.code == C::Deadline &&
              r.chip.log.size() == unsigned(sqi),"exact EEPROM poll limit follows active width");
    }
}

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
// Direct keys D001 and 5001, 21 43 low byte first. The model
// poisons the leading receive pad with DE. Figures 9-19 to 9-21.
void directSamples(Part p) {
    struct Sample { L format; const char *tx, *rx; };
    constexpr Sample samples[]{
        {L::DualData,"00110010" "1101000000000001" "02011003",
                     "00111011" "0101000000000001" "00000010" "00000000/313202011003"},
        {L::DualIo,  "10110010" "31000001" "02011003",
                     "10111011" "11000001" "0002" "00000000/313202011003"},
        {L::QuadData,"01100010" "1101000000000001" "2143",
                     "01101011" "0101000000000001" "00000010" "00000000/DE2143"},
        {L::QuadIo,  "11100010" "D0012143", "11101011" "500102" "00000000/DE2143"},
        {L::Sqi,     "02D0012143", "0B500102" "000000/DE2143"}
    };
    for (auto v : samples) {
        Rig r(p,v.format == L::Sqi ? L::QuadIo : v.format,50,10'000'000);
        auto& m = r.chip;
        if (v.format == L::Sqi) check(r.owner.setSqi(true,deadline).code == C::Success,"direct EQIO");
        m.hooks.observing = [&] { m.bus.advance(1); };
        Controller::FifoWrite write(r.owner);
        Controller::FifoRead read(r.owner);
        Byte source[]{0x21,0x43}, out[2]{};
        const auto w = write.startScratch({0x1001,2,SmDirection::PdiWrite},
            {0x1001,2,{nullptr,source,2}},deadline,1);
        check(w.detail.code == C::Success && w.detail.received == 5 && w.detail.attempts == 1 &&
              pins(m.log.back()) == v.tx && m.log.back().directUnits == Bytes{2} &&
              m.bus.nowUs >= m.log.back().retiredUs + 2,"direct pins and posted tail hold");
        const auto d = read.startScratch({0x1001,2,SmDirection::PdiRead},
            {0x1001,2,{out,nullptr,2}},deadline,1);
        check(d.detail.code == C::Success && d.detail.attempts == 1 && out[0] == 0x21 && out[1] == 0x43 &&
              pins(m.log.back()) == v.rx && d.detail.received == m.log.back().requested.size() &&
              m.log.back().directUnits == Bytes{2},"direct pad before valid data");
    }
    for (Word hz : {11'475'409u,11'475'410u}) {
        Rig r(p,L::QuadIo,50,hz);
        const bool fits = hz == 11'475'409;
        check(r.owner.setSqi(true,deadline).code == (fits ? C::Success : C::InvalidRequest) &&
              r.chip.log.size() == unsigned(fits),"seven initial SQI clocks for 610 ns");
    }
    auto spi = testSpi(p.device,p.map,12'000'000);
    spi.lanes = L::QuadData;
    using Cmd = DirectCommand;
    const auto tail = planDirect(spi,{Cmd::DwordWrite,0x1003,3},64);
    check(tail.status == DirectStatus::InsufficientClocks && tail.finalPartial.clocks == 4 &&
          planDirect(spi,{Cmd::DwordWrite,0x1003,4},64).ready() &&
          planDirect(spi,{Cmd::Read,0x140,1},64).status == DirectStatus::InvalidCommand,
          "partial flush needs six clocks and READ has no quad encoding");
}

#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
void wakeBudget(Part p) {
    ChipModel chip(p.map);
    auto spi = testSpi(p.device,p.map,80'000'000);
    spi.higherDirectClock = spi.setConfig = true;
    Controller owner(chip.lanePort(),L::QuadIo,spi,board(p));
    check(owner.startup(deadline,limits).detail.code == C::Success,"configured wake startup");
    chip.log.clear();
    Controller::Wake work(owner);
    WakeRequest request{};
    request.phy = MiiPhy::A;
    request.sources = 127;
    request.route = {WakePin::Irq,p.device == Device::Lan9254 ? PinPackage::Tqfp80 : PinPackage::Qfn64};
    request.filter.length = request.filter.mask[0] = 1;
    // Sixteen PCS writes, three masked updates, one PHY read and
    // five PMT accesses. Core reservations alone exceed 65535 slots.
    constexpr auto bytes = (1893+3)*32 + (422+2)*34;
    const auto until = chip.bus.nowUs + (bytes+9)/10 + 2*422;
    const auto d = work.startArm(request,until,2,1).detail;
    check(d.code == C::Deadline && !d.attempts && chip.log.empty(),"full wake budget before CS");
    check(work.startArm(request,until+1,2,1).detail.code == C::Pending && chip.log.size() == 1,
          "one more tick admits the first PMT read");
}
#endif

// At 80 MHz the first and next reads need 49 clocks each. The
// write minima are 20 clocks per byte and 40 before a partial flush.
void directRates(Part p, Pacing wait) {
    const bool dual = p.lanes.write == 0x32 || p.lanes.write == 0xB2;
    const Byte initial = p.lanes.serialAddress() ? 6 : dual ? 12 : 24;
    const Byte within = dual ? 4 : 9, between = dual ? 9 : 19, gap = dual ? 9 : 21;
    const unsigned base = p.lanes.read == 0x3B ? 7 : dual ? 10 : p.lanes.read == 0x6B ? 13 : 16;
    Bytes config{1, 0,0,0, 1,0,0, 1,0,0, 2,0,0, 1,0,0, 4,0,0,
                 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 24,0,21, 0,9,19};
    config[base] = initial;
    config[base+2] = gap;
    config[base+16] = within;
    config[base+17] = between;
    ChipModel m(p.map);
    ParitySetup setup(m,{80'000'000,true,true,wait},testSpi(p.device,p.map,0),board(p));
    auto owner = setup.bind(m,p.lanes);
    const auto startup = owner.startup(deadline,limits);
    check(startup.detail.code == C::Success && m.configurations == 1,"lane SETCFG startup");
    if (startup.detail.code != C::Success) return;
    const auto& cfg = m.log[wait == Pacing::WaitAck ? 4 : 3];
    check(cfg.phases && cfg.requested == config && cfg.phases->data.lanes == 1 &&
          cfg.phases->data.bytes == 39 && cfg.released,"literal 39-slot serial configuration");
    if (p.lanes.sqi()) check(owner.setSqi(true,deadline).code == C::Success,"configured EQIO");
    m.log.clear();
    m.hooks.observing = [&] { m.bus.advance(1); };
    Controller::FifoWrite write(owner);
    Controller::FifoRead read(owner);
    Bytes tx{p.lanes.write,0xD0,3}, rx{p.lanes.read,0x50,3,128,1};
    Bytes payload(128), out(128);
    rx.resize(rx.size()+initial+3);
    for (unsigned i = 0; i < 128; ++i) {
        payload[i] = Byte(i+1);
        tx.push_back(payload[i]);
        rx.push_back(0);
        if (i == 127) break;
        tx.resize(tx.size()+(i%4 ? within : between));
        if (!(i%4)) rx.resize(rx.size()+gap);
    }
    const auto w = write.startScratch({0x1003,128,SmDirection::PdiWrite},
        {0x1003,128,{nullptr,payload.data(),128}},deadline,1);
    const auto d = read.startScratch({0x1003,128,SmDirection::PdiRead},
        {0x1003,128,{out.data(),nullptr,128}},deadline,1);
    check(w.detail.code == C::Success && d.detail.code == C::Success && m.log.size() == 2 &&
          w.detail.received == tx.size() && d.detail.received == rx.size() && out == payload,
          "long unaligned loopback in two CS sessions");
    if (m.log.size() != 2) return;
    const auto& a = m.log[0];
    const auto& b = m.log[1];
    check(a.requested == tx && b.requested == rx && a.released && b.released &&
          b.phases && b.phases->length.bytes == 2 && b.phases->dummy.bytes == initial &&
          b.selectedUs >= a.retiredUs+2 && a.directUnits.size() == 33 &&
          a.directUnits == b.directUnits && a.directUnits.front() == 1 && a.directUnits.back() == 3,
          "two length slots, three pads, 32 boundary gaps, no trailing gap");
    if (wait != Pacing::Continuous) {
        check(a.segments.size() == 33 && a.segments.front() == 4u+between &&
              a.segments.back() == 3u+2u*within && b.segments.size() == 34 &&
              b.segments.front() == 5u+initial && b.segments[1] == 4u+gap && b.segments.back() == 3 &&
              a.pinOffsets.empty() == (wait == Pacing::Pause) &&
              b.pinOffsets.empty() == (wait == Pacing::Pause),"stops before pad and at each boundary");
    }
    Bytes word{p.lanes.write,0xCF,0x80,0x78};
    for (Byte next : Bytes{0x56,0x34,0x12}) {
        word.resize(word.size()+within);
        word.push_back(next);
    }
    const auto writeRam = owner.writeUserRam(0,4,0x12345678,deadline,1);
    check(writeRam.detail.code == C::Success && writeRam.detail.received == word.size() &&
          m.log.back().requested == word && m.log.back().directUnits == Bytes{4} &&
          owner.readUserRam(0,4,deadline,1).value == 0x12345678,"configured core word and gap positions");
    if (p.lanes.sqi()) {
        check(owner.setSqi(false,deadline).code == C::Success && owner.probeHost(deadline,1).matched() &&
              m.log.back().requested[0] == 0xEB && m.log.back().phases->dummy.bytes == 24 &&
              owner.setSqi(true,deadline).code == C::Success && m.configurations == 1,
              "restore configured SPI without another SETCFG");
        m.log.clear();
        unsigned samples{};
        m.hooks.observing = [&] { if (++samples == 2) m.reset(); };
        check(owner.probeHost(deadline,1).status == ProbeStatus::Invalidated && m.log.empty(),
              "reset after mode sample cannot replace configuration anchor");
        m.hooks.observing = [&] { m.bus.advance(1); };
        check(owner.startup(deadline,limits).detail.code == C::Success && !m.sqi &&
              m.log.front().phases->dummy.bytes == 4 && m.configurations == 2,"reset restores SPI defaults");
    }
}

void heldFaults(Part p) {
    for (unsigned fault = 0; fault < 4; ++fault) {
        ChipModel m(p.map);
        ParitySetup setup(m,{80'000'000,false,false,Pacing::WaitAck},testSpi(p.device,p.map,0),board(p));
        if (!fault) setup.spi.segments->beginLanes = nullptr;
        auto& spi = setup.spi;
        Controller c(m.lanePort(),L::DualIo,spi,setup.board);
        const auto startup = c.startup(deadline,limits);
        if (!fault) {
            check(startup.detail.code == C::InvalidRequest && m.log.empty(),"no serial begin fallback");
            continue;
        }
        check(startup.detail.code == C::Success && c.setSqi(true,deadline).code == C::Success,
              "paced SQI with reset counts");
        m.log.clear();
        auto& f = m.fault(1);
        if (fault == 1) f.lateAfter = 7;
        else {
            f.stuckWaitLevel = fault == 2;
            f.stuckFrom = 7;
        }
        const auto reply = c.readUserRam(0,1,deadline,1);
        check(!m.log.empty(),"one held command");
        if (m.log.empty()) continue;
        const auto& s = m.log.front();
        check(reply.detail.code == (fault == 1 ? C::Deadline : fault == 2 ? C::Success : C::NotReady) &&
              m.log.size() == 1 && s.released && s.segments.size() == (fault == 2 ? 2u : 1u) &&
              s.segments.front() == 7 && (fault != 3 || s.pinOffsets.size() == 9) &&
              (fault != 2 || s.segmentTimes.back() >= s.segmentTimes.front()+2),
              "bounded WAIT, missed pulse fallback and late prefix under one CS");
    }
}

void wholeWindow(Part p) {
    // 8192 bytes, 6144 intra-word gaps and 2047 boundary gaps.
    constexpr unsigned slots = 3 + 8192 + 6144*9 + 2047*19;
    Bytes tx(slots), rx(slots), payload(8192,0x6B);
    auto spi = testSpi(p.device,p.map,80'000'000);
    spi.higherDirectClock = spi.setConfig = true;
    spi.longFrames = DirectBuffers{tx.data(),rx.data(),slots};
    ChipModel m(p.map);
    Controller c(m.lanePort(4,105,slots),L::QuadIo,spi,board(p));
    check(c.startup(deadline,limits).detail.code == C::Success,"full span startup");
    m.log.clear();
    Controller::FifoWrite write(c);
    const auto send = [&](std::int64_t until) {
        return write.startScratch({0x1000,8192,SmDirection::PdiWrite},
            {0x1000,8192,{nullptr,payload.data(),8192}},until,1);
    };
    check(send(m.bus.nowUs+10239+2).detail.code == C::Deadline && m.log.empty(),
          "reserve full frame and posted hold before CS");
    m.hooks.observing = [&] { m.bus.advance(1); };
    const auto result = send(deadline);
    check(result.detail.code == C::Success && result.detail.sent == slots &&
          result.detail.received == slots && m.log.size() == 1 && m.log.front().released &&
          std::equal(payload.begin(),payload.end(),m.ram.begin()),"configured span exceeds 65535 slots");

    ChipModel small(p.map);
    small.ram = m.ram;
    spi.longFrames.reset();
    Controller other(small.lanePort(4,105,40),L::QuadIo,spi,board(p));
    check(other.startup(deadline,limits).detail.code == C::Success,"chunked startup");
    small.log.clear();
    Controller::FifoRead read(other);
    auto r = read.startScratch({0x1000,8192,SmDirection::PdiRead},
        {0x1000,8192,{rx.data(),nullptr,8192}},deadline,1);
    for (unsigned i = 1; i < 2048 && r.detail.code == C::Pending; ++i) r = read.check();
    check(r.detail.code == C::Success && r.detail.received == 65536 && small.log.size() == 2048 &&
          std::equal(payload.begin(),payload.end(),rx.begin()),"chunked aggregate exceeds 65535 slots");
}

void configurationFault(Part p) {
    ChipModel m(p.map);
    auto spi = testSpi(p.device,p.map,80'000'000);
    spi.higherDirectClock = true;
    Controller fast(m.lanePort(),L::QuadIo,spi,board(p));
    check(fast.startup(deadline,limits).detail.code == C::InvalidRequest && m.log.empty(),
          "continuous direct requires enough clocks before discovery");
    spi.setConfig = true;
    Controller c(m.lanePort(),L::QuadIo,spi,board(p));
    auto offline = spi;
    offline.lanes = L::QuadIo;
    offline.clockHz = 12'000'000;
    const auto config = planDirectConfig(offline,40);
    check(config && !config->counts.read.initial && !config->frame[1] &&
          config->counts.fastRead.initial == 4 && config->frame[16] == 4,"inactive READ at reset");
    m.fault(4).loseAfter = 0;
    const auto d = c.startup(deadline,limits).detail;
    check(d.code == C::LengthMismatch && d.open.writePossiblyCommitted && m.configurations == 1 &&
          c.startup(deadline,limits).detail.code == C::Invalidated && m.log.size() == 4,
          "lost SETCFG blocks every command");
    m.reset();
    check(c.startup(deadline,limits).detail.code == C::Success && m.configurations == 2,
          "new generation allows configuration");
}
#endif
#endif

void registerWait(Part p) {
    // Six rising edges span five periods. At 46 MHz, even 50% duty
    // with minimum CS setup, hold and inactive gives only 179.57 ns.
    for (Byte mode : {Byte{0},Byte{3}}) {
        for (Word idle : {50u,56u,57u,UINT32_MAX}) {
            ChipModel chip(p.map);
            auto profile = testSpi(p.device,p.map,46'000'000);
            profile.mode = mode;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
            if (p.direct()) profile.setConfig = profile.higherDirectClock = true;
#endif
            Controller c(chip.lanePort(4,idle),L::QuadIo,profile,board(p));
            check(c.startup(deadline,limits).detail.code == C::Success,"SPI header covers register wait");
            const auto before = chip.log.size();
            const auto d = c.setSqi(true,deadline);
            const bool fits = idle >= 57;
            check(d.code == (fits ? C::Success : C::InvalidRequest) && d.attempts == unsigned(fits) &&
                  chip.log.size() == before + unsigned(fits) && chip.sqi == fits &&
                  c.state() == AccessState::Ready,"SQI register wait from last write sample");
        }
    }
}

void admission(Part p) {
    ChipModel chip(p.map);
    auto profile = testSpi(p.device,p.map,80'000'000);
    const auto silent = [&](LanePort port, L format, SpiProfile spi) {
        Controller c(port,format,spi,board(p));
        check(c.startup(deadline,limits).detail.code != C::Success && chip.log.empty(),"silent declaration");
    };
    for (auto format : {L::Serial,L::Sqi,L(255)}) silent(chip.lanePort(),format,profile);
    for (auto n : {1,2,3,5}) silent(chip.lanePort(Byte(n)),L::QuadIo,profile);
    silent(chip.lanePort(4,49),L::DualIo,profile);
    silent(chip.lanePort(4,105,6),L::QuadData,profile);
    for (unsigned i = 0; i < 6; ++i) {
        auto bad = profile;
        if (!i) { ++bad.clockHz; ++bad.boardLimitHz; }
        if (i == 1) bad.boardLimitHz--;
        if (i == 2) bad.pdi = SpiPdi::Direct;
        if (i == 3) bad.externalEepromDefaults = false;
        if (i == 4) bad.revision.reset();
        if (i == 5) bad.mode = 1;
        silent(chip.lanePort(),L::DualData,bad);
    }
    for (bool narrow : {false,true}) {
        ChipModel dual(p.map);
        Controller c(dual.lanePort(narrow ? 2 : 4,105,narrow ? 64 : 9),L::DualData,profile,board(p));
        check(c.startup(deadline,limits).detail.code == C::Success,"dual data fits");
        const auto count = dual.log.size();
        check(c.setSqi(true,deadline).code == C::InvalidRequest && dual.log.size() == count &&
              c.state() == AccessState::Ready,"SQI needs four lines and space for the new header");
    }
    profile.lanes = L::Sqi;
    Controller serial(chip.port(),profile,board(p));
    check(!probeHost(profile,chip.port(),deadline,1).matched() &&
          !serial.probeHost(deadline,1).matched() && chip.log.empty(),"four-wire entry stays separate");
    for (Word idle : {104u,105u}) {
        Rig r(p,L::QuadData,idle);
        const auto d = r.owner.setSqi(true,deadline);
        check((d.code == C::Success) == (idle == 105) && r.chip.log.size() == idle-104,
              "six SQI header clocks at 80 MHz require 105 ns idle");
    }
    Rig r(p,L::QuadData,50,40'000'000);
    check(r.owner.setSqi(true,r.chip.bus.nowUs+1).code == C::Deadline && r.chip.log.empty() &&
          r.owner.setSqi(true,deadline).code == C::Success,"deadline equality, then 50 ns at 40 MHz");
}
} // namespace
#endif

int main() {
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    for (Part p : {Part{Device::Lan9252,compat52},Part{Device::Lan9253,compat53},
                   Part{Device::Lan9254,compat54}}) {
        admission(p);
        registerWait(p);
        pollLimits(p);
        for (const auto& v : vectors) samples(p,v);
        malformed(p);
        for (bool enter : {false,true})
            for (unsigned fault = 0; fault <= 6; ++fault) lostMode(p,enter,fault);
        discoveryRace(p);
        resets(p);
    }
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        directSamples(p);
        for (bool enter : {false,true})
            for (unsigned fault = 0; fault <= 6; ++fault) lostMode(p,enter,fault);
        resets(p);
        discoveryRace(p);
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        configurationFault(p);
        registerWait(p);
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
        wakeBudget(p);
#endif
        wholeWindow(p);
        heldFaults(p);
        eachLane(p,[](Part q) {
            for (auto wait : {Pacing::Continuous,Pacing::Pause,Pacing::WaitAck}) directRates(q,wait);
        });
#endif
    }
#endif
    return failures ? 1 : 0;
#else
    // The disabled build still exercises the serial control on every part.
    using namespace fifo_test;
    for (Part p : {Part{Device::Lan9252,compat52},Part{Device::Lan9253,compat53},
                   Part{Device::Lan9254,compat54}}) {
        Rig r(p,40'000'000);
        check(r.owner.probeHost(deadline,1).matched() && r.chip.log.size() == 3 &&
              r.chip.log.front().requested[0] == 11,"default four-wire probe");
    }
    return failures ? 1 : 0;
#endif
}
