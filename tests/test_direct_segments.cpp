#include <LAN925x/Controller.h>
#include "support/ChipModel.h"

#include <cstdio>

namespace {
using namespace fixture;
using namespace lan925x;
using Code = OperationCode;
constexpr StartupBoard board{0x5678,0,1,0};
constexpr std::int64_t deadline = 100'000;
constexpr StartupLimits once{1,1,1};
unsigned failures{};

void check(bool pass, const char* text) {
    if (!pass && ++failures <= 15) std::fprintf(stderr,"FAIL: %s\n",text);
}

SpiProfile profile(Map map) {
    return {map.part == 0x9253 ? Device::Lan9253 : Device::Lan9254, SpiPdi::Direct,0x1234,
            Byte(map.part == 0x9253 ? 0 : 3),12'000'000,80'000'000,true};
}

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
using Sizes = std::vector<std::size_t>;
using Pin = WaitPin;
constexpr auto low = Pin::LowOpenDrain, high = Pin::HighPushPull;

SpiProfile held(ChipModel& chip, Pin pin, unsigned hz = 80'000'000) {
    auto spi = profile(chip.map);
    spi.clockHz = hz;
    spi.higherDirectClock = hz > 12'000'000;
    spi.directWait = pin == Pin::None ? DirectWait::Pause : DirectWait::WaitAck;
    spi.segments = chip.segments(pin,4);
    chip.elapsed = 0;
    chip.hooks.observing = [&chip] { chip.bus.advance(1); };
    return spi;
}

StartupBoard wired(ChipModel& chip, Pin pin) {
    auto setup = board;
    setup.spiConfiguration = chip.core[0x150] = Byte(pin);
    return setup;
}

bool clear(const OpenConditions& o, bool write = false, bool bus = false) {
    return !o.transferNotRetired && o.busNotReleased == bus && o.writePossiblyCommitted == write &&
           !o.csrCommandOutstanding && !o.fifoEngineActive && !o.bufferPossiblyOpened &&
           !o.eepromClaimUnresolved && !o.eepromCommandOutstanding &&
           !o.miiClaimUnresolved && !o.miiCommandOutstanding;
}

void declarations(Map map) {
    ChipModel chip(map);
    const auto setup = wired(chip,low);
    for (unsigned i = 0; i < 16; ++i) {
        auto spi = held(chip,low);
        auto b = setup;
        auto& io = *spi.segments;
        switch (i) {
        case 0: io.pin = Pin::None; break;
        case 1: io.pin = Pin(3); b.spiConfiguration = 3; break;
        case 2: io.pin = high; break;
        case 3: b.spiConfiguration = 4; break;
        case 4: io.level = nullptr; break;
        case 5: io.begin = nullptr; break;
        case 6: io.end = nullptr; break;
        case 7: io.shift = nullptr; break;
        case 8: io.polls = 0; break;
        case 9: io.polls = 65; break;
        case 10: spi.directWait = DirectWait::Pause; break;
        case 11: spi.directWait = DirectWait::Continuous; break;
        case 12: spi.pdi = SpiPdi::Compatibility; break;
        case 13: spi.device = Device::Lan9252; break;
        case 14: spi.externalEepromDefaults = false; break;
        case 15: spi.higherDirectClock = false; break;
        }
        Controller owner(chip.port(),spi,b);
        check(owner.startup(deadline,once).detail.code == Code::InvalidRequest &&
              chip.log.empty() && chip.bus.nowUs == 10,"silent declaration refusal");
    }
    for (auto mux : {2u,5u,6u,7u}) {
        chip.log.clear();
        chip.power = mux << 7;
        auto spi = held(chip,low);
        spi.setConfig = true;
        Controller owner(chip.port(),spi,setup);
        auto d = owner.startup(deadline,once).detail;
        check(d.code == Code::ConfigurationMismatch && d.offset == 0x3084 && d.attempts == 4 &&
              chip.log.size() == 4 && clear(d.open) && !chip.configurations,
              "PME mapping blocks SETCFG and core traffic even when PME is disabled");
    }
    chip.power = 0;
    for (Byte pin : Bytes{0,2,3,5}) {
        chip.log.clear();
        chip.core[0x150] = pin;
        Controller owner(chip.port(),held(chip,low),setup);
        const auto d = owner.startup(deadline,once).detail;
        check(d.code == Code::ConfigurationMismatch && d.offset == 0x150 &&
              d.attempts == 7 && chip.log.size() == 7 && clear(d.open), "loaded pin mismatch");
        for (const auto& s : chip.log) check(s.pinOffsets.empty(),"no pin sampling before validation");
    }
}

FifoResult scratch(Controller& owner, bool write, Bytes& data, std::int64_t until = deadline) {
    const auto n = data.size();
    const ScratchWindow region{0x1003,n,write ? SmDirection::PdiWrite : SmDirection::PdiRead};
    const RamSpan span{0x1003,n,write ? RamBuffer{nullptr,data.data(),n}
                                      : RamBuffer{data.data(),nullptr,n}};
    if (write) return Controller::FifoWrite(owner).startScratch(region,span,until,1);
    return Controller::FifoRead(owner).startScratch(region,span,until,1);
}

void vectors(Map map, Pin pin, bool configure, unsigned hz) {
    ChipModel chip(map);
    const bool ack = pin != Pin::None;
    auto spi = held(chip,pin,hz);
    spi.setConfig = configure;
    Controller owner(chip.port(),spi,wired(chip,pin));
    const auto s = owner.startup(deadline,once);
    const auto first = 3u+unsigned(ack)+2u*unsigned(configure);
    check(s.detail.code == Code::Success && chip.log.size() == first+13 &&
          s.detail.attempts == chip.log.size() && clear(s.detail.open), "held startup");
    if (s.detail.code != Code::Success) return;
    if (ack) check(chip.log[3].requested == (hz > 30'000'000 ?
        Bytes{11,0x30,0x84,4,0,0,0,0,0} : Bytes{3,0x30,0x84,0,0,0,255}), "PMT_CTRL before pin");
    for (unsigned i = 0; i < chip.log.size(); ++i) {
        const auto& f = chip.log[i];
        check(f.released && f.miso.size() == f.requested.size() &&
              f.segments.size() == (i >= first ? 2u : 0u) &&
              f.pinOffsets.size() == (ack && i >= first+3 ? 3u : 0u),
              "bootstrap uses pauses through 0150");
    }
    chip.log.clear();
    const auto before = chip.bus.sessions;
    Bytes data{1,2,3,4,5,6}, out(6);
    auto w = scratch(owner,true,data);
    auto r = scratch(owner,false,out);
    check(w.detail.code == Code::Success && r.detail.code == Code::Success && out == data &&
          chip.log.size() == 2 && chip.bus.sessions == before+2 && !chip.bus.selected &&
          w.detail.attempts == 1 && r.detail.attempts == 1 && clear(w.detail.open) && clear(r.detail.open),
          "single held CS per command");
    if (chip.log.size() != 2) return;
    // Figures 9-20/21. One valid byte and three leading read pads in
    // the first word, followed by a full DWORD and one final byte.
    const Bytes write = configure ?
        Bytes{2,0xD0,3,1,0,0,0,0,2,0,0,3,0,0,4,0,0,5,0,0,0,0,6} : Bytes{2,0xD0,3,1,2,3,4,5,6};
    Bytes read{11,0x50,3,6};
    read.resize(configure ? 25 : 14);
    const auto& a = chip.log[0];
    const auto& b = chip.log[1];
    check(a.requested == write && b.requested == read && a.miso.size() == write.size() &&
          b.miso.size() == read.size() && a.directUnits == Bytes{1,4,1} &&
          b.directUnits == a.directUnits && a.coreBytesWritten == 6 &&
          a.segments == (configure ? Sizes{8,14,1} : Sizes{4,4,1}) &&
          b.segments == (configure ? Sizes{10,7,7,1} : Sizes{5,4,4,1}) &&
          a.pinOffsets.size() == (ack ? 5u : 0u) && b.pinOffsets.size() == (ack ? 7u : 0u) &&
          b.selectedUs >= a.retiredUs+2, "literal read/write and post-CS hold");
    if (!ack) for (const auto& f : chip.log)
        for (std::size_t i = 1; i < f.segmentTimes.size(); ++i)
            check(f.segmentTimes[i] >= f.segmentTimes[i-1]+2,"pause before shifting next group");
}

void fault(Map map, Pin pin, bool write, unsigned which) {
    ChipModel chip(map);
    auto spi = held(chip,pin);
    Controller owner(chip.port(),spi,wired(chip,pin));
    check(owner.startup(deadline,once).detail.code == Code::Success,"fault setup");
    chip.log.clear();
    chip.bus.sessions = 0;
    auto& f = chip.fault(1);
    const unsigned first = write ? 4 : 5, total = write ? 9 : 14;
    auto code = Code::NotReady;
    unsigned sent = first;
    int native{}, cleanup{};
    const bool active = pin == high;
    switch (which) {
    case 0: f.refuse = true; code = Code::TransferError; native = -9; sent = 0; break;
    case 1: f.stopAfter = first+2; code = Code::LengthMismatch; sent += 2; break;
    case 2: f.loseAfter = 0; code = Code::LengthMismatch; break;
    case 3: f.lateAfter = first; code = Code::Deadline; break;
    case 4: f.resetAfter = first; code = Code::Invalidated; break;
    case 5: f.releaseAfter = total; code = Code::CleanupError; cleanup = -6; sent = total; break;
    case 6: f.stuckWaitLevel = active; sent = 0; break;
    case 7: f.stuckWaitLevel = active; f.stuckFrom = first; break;
    case 8: f.stuckWaitLevel = !active; chip.hooks.observing = {}; break;
    case 9: f.sampleErrorAt = 2; code = Code::TransferError; native = -13; break;
    case 10: f.lateAfter = total; code = Code::Deadline; sent = total; break;
    case 11: f.stuckWaitLevel = active; f.stuckFrom = first; f.releaseAfter = first; cleanup = -6; break;
    case 12: f.report = SpiTransfer{1,1,0,0,ClockActivity::NotStarted};
             f.reportFrom = first; code = Code::TransferError; sent = first+1; break;
    case 13: f.report = SpiTransfer{0,0,-18,0,ClockActivity::Unknown};
             code = Code::TransferError; sent = 0; native = -18; break;
    }
    Bytes data(6,0xCC);
    const auto r = scratch(owner,write,data);
    const auto& d = r.detail;
    const bool effect = which != 0;
    check(d.code == code && d.attempts == 1 && d.attempt.requested == total &&
          d.attempt.sent == sent && d.attempt.received == (which == 2 ? 0u : sent) &&
          d.attempt.lateReturn() == (which == 3 || which == 10) &&
          d.attempt.generationChanged == (which == 4) && d.attempt.clockConflict == (which == 12) &&
          (which != 12 || (d.sent == first && d.received == first)) &&
          d.nativeError == native && d.cleanupError == cleanup &&
          clear(d.open,write && effect,cleanup != 0) && d.attempt.deviceEffectPossible == effect &&
          !r.spanValid() && !r.coreBytes && !r.hostBytes && r.possibleBytes == (effect ? 6u : 0u) &&
          data == Bytes(6,0xCC),"fault progress, effects and open conditions");
    check(chip.log.size() == 1 && chip.bus.sessions == unsigned(effect) &&
          (chip.bus.selected != nullptr) == (cleanup != 0),"one select with bounded release");
    if (chip.log.empty()) return;
    const auto& s = chip.log.front();
    if (which == 6 || which == 7 || which == 11)
        check(s.pinOffsets.size() == (which == 6 ? 4u : 5u),"stuck WAIT bounded at entry or first gap");
    if (which == 3 || which == 7 || which == 8 || which == 9 || which == 11)
        check(s.segments == Sizes{first} && s.directAddresses.size() == 1,
              "prefix already fetched or committed, no second shift");
    if (cleanup) chip.release();
    if (which == 5 || which == 10)
        check(s.directAddresses.size() == 6 && (!write || s.coreBytesWritten == 6),
              "late or repaired release can finish the whole span");
    if (effect)
        check(owner.state() != AccessState::Ready && !scratch(owner,write,data).spanValid() &&
              chip.log.size() == 1,"no replay of uncertain prefix");
}

void deadlines(Map map, Pin pin) {
    ChipModel chip(map);
    auto spi = held(chip,pin);
    Controller owner(chip.port(),spi,wired(chip,pin));
    chip.hooks.observing = {};
    // At 80 MHz allow 13 two-tick waits plus ceil((119 or 128)/10).
    const auto ticks = pin == Pin::None ? 38 : 39;
    check(owner.startup(chip.bus.nowUs+ticks,once).detail.code == Code::Deadline &&
          chip.log.empty(),"reserve all startup waits before first CS");
    chip.hooks.observing = [&] { chip.bus.advance(1); };
    check(owner.startup(deadline,once).detail.code == Code::Success,"deadline setup");
    chip.log.clear();
    chip.hooks.observing = {};
    Bytes data(6);
    const auto now = chip.bus.nowUs;
    check(scratch(owner,true,data,now+7).detail.code == Code::Deadline &&
          scratch(owner,false,data,now+8).detail.code == Code::Deadline &&
          chip.log.empty(),"wire plus waits and write hold are exclusive");
    if (pin != Pin::None) chip.fault(1).stuckWaitLevel = pin == low;
    const auto r = scratch(owner,false,data,now+9);
    check(r.detail.code == Code::NotReady && chip.log.size() == 1 &&
          chip.log.back().clocked == 5 && chip.log.back().released,
          "stalled clock cannot validate a missing pulse or a pause");
}

void delayedWrite(Map map, Pin pin, bool duringWait) {
    ChipModel chip(map);
    auto spi = held(chip,pin);
    Controller owner(chip.port(9),spi,wired(chip,pin));
    check(owner.startup(deadline,once).detail.code == Code::Success,"delayed write setup");
    chip.log.clear();
    chip.hooks.observing = {};
    // At 80 MHz two 9-byte frames take two ticks in aggregate. The
    // first needs two stops, the second one, plus two posted holds.
    // Leave exactly the remaining minimum after selection or the first ACK.
    if (duringWait) {
        chip.hooks.observing = [&] {
            if (chip.bus.selected && chip.log.back().pinOffsets.size() == 3)
                chip.bus.advance(3);
        };
    } else chip.hooks.selected = [&] { chip.bus.advance(1); };
    Bytes data(12,0xA6);
    const auto r = scratch(owner,true,data,chip.bus.nowUs+13);
    const auto sent = duringWait ? 4u : 0u;
    check(r.detail.code == Code::Deadline && r.detail.attempts == 1 &&
          r.detail.sent == sent && r.detail.received == sent && clear(r.detail.open,true) &&
          !r.hostBytes && r.possibleBytes == 6 && chip.log.size() == 1 &&
          chip.log.front().clocked == sent && chip.log.front().released &&
          chip.log.front().coreBytesWritten == unsigned(duringWait) && !chip.bus.selected,
          "keep the second frame reserved after selection and WAIT_ACK");
}

void combined(Map map, Pin pin) {
    ChipModel chip(map);
    auto spi = held(chip,pin);
    spi.setConfig = true;
    Bytes tx(460), rx(460), data(128,0x9F), out(128);
    spi.longFrames = DirectBuffers{tx.data(),rx.data(),tx.size()};
    Controller owner(chip.port(tx.size()),spi,wired(chip,pin));
    check(owner.startup(deadline,once).detail.code == Code::Success,"combined startup");
    chip.log.clear();
    chip.fault(1).stuckWaitLevel = pin == low;
    chip.fault(2).stuckWaitLevel = pin == low;
    const auto w = scratch(owner,true,data);
    const auto r = scratch(owner,false,out);
    check(w.detail.code == Code::Success && r.detail.code == Code::Success &&
          data == out && chip.log.size() == 2,"long held commands with missed WAIT pulses");
    if (chip.log.size() != 2) return;
    const auto& a = chip.log[0];
    const auto& b = chip.log[1];
    // 1 + 31*4 + 3 bytes. WRITE has 32 four-byte boundary gaps
    // and 95 two-byte inner gaps. FASTREAD has 32 three-byte gaps.
    check(a.requested.size() == 449 && a.segments.size() == 33 &&
          a.segments.front() == 8 && a.segments.back() == 7 &&
          b.requested.size() == 238 && b.segments.size() == 34 &&
          b.segments.front() == 11 && b.segments.back() == 3 &&
          b.requested[3] == 128 && b.requested[4] == 1 && a.released && b.released,
          "length, dummies, pads and partial tail");
    for (const auto& f : chip.log)
        for (std::size_t i = 1; i < f.segmentTimes.size(); ++i)
            check(f.segmentTimes[i] >= f.segmentTimes[i-1]+2,"stuck ACK uses full timed guard");
    const auto request = DirectRequest{DirectCommand::ByteWrite,0x1005,5,DirectAddress::Decrement};
    const auto plan = planDirect(spi,request,18);
    check(plan.ready() && plan.waitUs == 8 && plan.segmentBytes(0) == 6 &&
          plan.segmentBytes(1) == 3 && plan.segmentBytes(2) == 5 && plan.segmentBytes(3) == 3 &&
          plan.segmentBytes(4) == 1 && !plan.segmentBytes(5),"byte write stops track address lanes");
}

void isolation() {
    Bus bus;
    ChipModel a(direct53,bus), b(direct54,bus);
    auto spi = held(a,low);
    spi.setConfig = true;
    Controller first(a.port(),spi,wired(a,low));
    Controller second(b.port(),held(b,high),wired(b,high));
    check(first.startup(deadline,once).detail.code == Code::Success &&
          second.startup(deadline,once).detail.code == Code::Success,"shared bus startup");
    a.log.clear();
    b.log.clear();
    a.fault(4).loseAfter = 0;
    const auto lost = first.startup(deadline,once).detail;
    check(lost.code == Code::LengthMismatch && lost.offset == 0x3084 && a.log.size() == 4 &&
          a.log.back().requested.size() == 14 && first.state() != AccessState::Ready &&
          a.configurations == 1,"recheck PME with configured gaps on every startup");
    Bytes data(6);
    check(scratch(second,false,data).detail.code == Code::Success && b.log.size() == 1 &&
          b.log.front().pinOffsets == Sizes{0,5,5,9,9,13,13} && !bus.selected,
          "other controller retains its own pin and counts");
    a.power = 2u << 7;
    check(first.startup(deadline,once).detail.code == Code::ConfigurationMismatch &&
          a.log.size() == 8 && a.configurations == 1,"changed mux stops before any pin use");
}

void mailbox(Map map) {
    ChipModel chip(map);
    auto spi = held(chip,low);
    Bytes tx(137), rx(137), data(128,0xCC);
    spi.longFrames = DirectBuffers{tx.data(),rx.data(),tx.size()};
    Controller owner(chip.port(137),spi,wired(chip,low));
    check(owner.startup(deadline,once).detail.code == Code::Success,"mailbox setup");
    chip.log.clear();
    const ManagerSpan sm{0,SmDirection::PdiRead,SmMode::Mailbox,0x1003,128};
    check(chip.configureBuffer(0,sm.start,128,true,true) &&
          chip.networkAccess(0,true,0,data),"prepare mailbox");
    const auto token = owner.bindMapping(sm);
    if (!token) { check(false,"mapping"); return; }
    data.assign(128,0);
    Controller::BufferTransfer op(owner,*token,sm);
    const RamSpan span{sm.start,128,{data.data(),nullptr,128}};
    auto& f = chip.fault(1);
    f.stuckWaitLevel = false;
    f.stuckFrom = 6;
    const auto r = op.startMailbox(span,true,deadline,1);
    check(r.detail.code == Code::NotReady && r.detail.attempts == 1 && !r.hostBytes &&
          r.possibleBytes == 128 && r.handshakePossiblyConsumed && r.opened == CoreEffect::Possible &&
          r.closed == CoreEffect::Possible && r.detail.open.bufferPossiblyOpened &&
          !r.detail.open.writePossiblyCommitted && !r.detail.open.busNotReleased &&
          !r.detail.open.transferNotRetired && !r.detail.open.csrCommandOutstanding &&
          !r.detail.open.fifoEngineActive && !r.detail.open.eepromClaimUnresolved &&
          !r.detail.open.eepromCommandOutstanding && !r.detail.open.miiClaimUnresolved &&
          !r.detail.open.miiCommandOutstanding && data == Bytes(128),
          "stuck WAIT preserves possible mailbox opening");
    check(op.startMailbox(span,true,deadline,1).detail.code == Code::Invalidated &&
          chip.log.size() == 1 && chip.log.front().segments == Sizes{6} &&
          chip.log.front().directAddresses.size() == 1 && chip.log.front().released,
          "prefix prefetched with no publication or replay");
}
#endif
} // namespace

int main() {
    for (auto map : {direct53,direct54}) {
        ChipModel chip(map);
        Controller owner(chip.port(),profile(map),board);
        const auto s = owner.startup(deadline,once);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
        check(s.detail.code == Code::Success && chip.log.size() == 16,"static startup");
        for (const auto& f : chip.log) check(f.segments.empty() && f.pinOffsets.empty(),"default off");
#else
        check(s.detail.code == Code::InvalidRequest && chip.log.empty(),"direct disabled");
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        declarations(map);
        if (map.part == 0x9253) isolation();
        mailbox(map);
        for (auto pin : {Pin::None,low,high}) {
            deadlines(map,pin);
            delayedWrite(map,pin,false);
            if (pin != Pin::None) delayedWrite(map,pin,true);
            combined(map,pin);
            if (pin != Pin::None)
                for (bool write : {false,true})
                    for (unsigned i = 0; i < 14; ++i) fault(map,pin,write,i);
            for (unsigned base : {12'000'000u,14'750'000u,20'000'000u,40'000'000u,80'000'000u})
                for (auto hz : {base-1,base,base+1})
                    if (hz <= 80'000'000) vectors(map,pin,false,hz);
            vectors(map,pin,true,80'000'000);
        }
#endif
    }
    return failures ? 1 : 0;
}
