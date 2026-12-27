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
    Rig(Part p, L format = L::QuadIo, Word idle = 105, Word hz = 80'000'000)
        : chip(p.map), owner(chip.lanePort(4,idle),format,testSpi(p.device,p.map,hz),board(p)) {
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
    for (auto scope : {ResetScope::Chip,ResetScope::Digital}) {
        Rig r(p);
        check(r.owner.setSqi(true,deadline).code == C::Success,"SQI before reset");
        Controller::Reset reset(r.owner);
        auto result = reset.start(scope,deadline,3);
        for (unsigned i = 0; i < 24 && result.detail.code == C::Pending; ++i) {
            if (result.checkAfterUs) r.chip.bus.nowUs = *result.checkAfterUs;
            result = reset.check();
        }
        check(result.detail.code == C::Success && !r.chip.sqi &&
              r.chip.log.back().requested[0] == 0xEB,"SPI recovery polls");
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
        for (const auto& v : vectors) samples(p,v);
        malformed(p);
        for (bool enter : {false,true})
            for (unsigned fault = 0; fault <= 6; ++fault) lostMode(p,enter,fault);
        discoveryRace(p);
        resets(p);
    }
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
