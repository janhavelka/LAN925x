#include "Port.h"
#include "support/FifoRig.h"
#include "support/IrqModel.h"

#include <algorithm>
#include <string>

namespace {
using namespace fifo_test;
using L = LaneFormat;
using bringup::LaneBoard;

LaneBoard wiring(Part p) {
    auto profile = testSpi(p.device,p.map,p.direct() ? 10'000'000 : 20'000'000);
    profile.mode = 0;
    return {{profile,12,11,13,10},14,9,p.lanes.active() ? p.lanes.format : L::QuadIo,
            p.modern() ? StartupBoard{0x5678,0,1,0} : StartupBoard{0x5678,0,1}};
}

// Reassemble the device input from the descriptor fields alone. The model
// independently checks widths, lengths, dummy counts, mode and effects.
struct Fake {
    explicit Fake(Map m) : chip(m) {}
    IrqModel chip;
    std::string trace;
    Bytes tx, widths;
    bringup::LaneStep step{};
    const Byte* output{};
    Byte* input{};
    bool pending{}, mismatch{}, late{}, reset{}, fast{};
    int acquireError{}, releaseError{}, csError{};
    unsigned starts{}, failAt{};

    SpiObservation observe() {
        const auto port = chip.port();
        return port.observe(port.context);
    }
    int begin(const LaneBoard&) { trace += 'B'; return 0; }
    int frequencyKHz(int& actual) {
        trace += 'F';
        actual = (chip.map.pdi == 0x82 ? 10000 : fast ? 40000 : 20000) + int(mismatch);
        return 0;
    }
    int acquire() { trace += 'A'; return acquireError; }
    int release() {
        check(!pending && !input && !output,"retire before release");
        trace += 'U';
        return releaseError;
    }
    int select(bool low) {
        check(!pending,"retire before CS change");
        trace += low ? 'L' : 'H';
        if (!low) return csError;
        starts = 0;
        tx.clear();
        widths.clear();
        return 0;
    }
    void delayUs(unsigned us) {
        check(us == 1,"setup, hold and idle");
        trace += '.';
        chip.bus.advance(us);
    }
    int startLane(bringup::LaneStep descriptor, const Byte* out, Byte* in) {
        trace += 'S';
        check(!pending && ++starts <= 2 && descriptor.addressBytes <= 4 &&
              bool(in) == descriptor.read && bool(out) == (!in && descriptor.dataBytes) &&
              !(reinterpret_cast<std::uintptr_t>(out) % 4) &&
              !(reinterpret_cast<std::uintptr_t>(in) % 4),"bounded aligned half-duplex descriptor");
        if (starts == failAt) return -71;
        pending = true;
        step = descriptor;
        input = in;
        output = out;
        if (late) chip.bus.nowUs = deadline;
        return 0;
    }
    SpiTransfer finish() {
        check(pending,"one retirement per launch");
        trace += 'E';
        pending = false;
        const auto before = tx.size();
        tx.push_back(step.command);
        widths.push_back(step.wideCommand ? step.width : 1);
        for (auto i = step.addressBytes; i; --i) {
            tx.push_back(Byte(step.address >> (8*(i-1))));
            widths.push_back(step.wideAddress ? step.width : 1);
        }
        if (reset) chip.reset();
        if (!step.dataBytes && step.addressBytes) {
            check(starts == 1,"only the first launch can pause");
            return {tx.size(),tx.size()};
        }
        const auto prefix = tx.size();
        for (std::size_t i = 0; i < step.dataBytes; ++i) {
            tx.push_back(output ? output[i] : 0);
            widths.push_back(step.width);
        }
        LaneFrame frame{};
        frame.command = {1,widths[0]};
        frame.read = step.read;
        if (step.dataBytes) frame.data = {step.dataBytes,step.width};
        if (prefix > 1) {
            frame.address = {2,widths[1]};
            if (frame.read && chip.map.part != 0x9252) frame.length = {1,widths[1]};
            const auto header = 3 + frame.length.bytes;
            if (prefix > header) frame.dummy = {prefix-header,widths[1]};
            check(std::all_of(widths.begin()+1,widths.begin()+static_cast<std::ptrdiff_t>(prefix),
                              [&](Byte n) { return n == widths[1]; }),"uniform address through last dummy");
            check(!frame.read || (prefix > header && before <= header),"no pause at turnaround");
        }
        Bytes rx(tx.size());
        const auto port = chip.lanePort();
        auto result = port.exchange(port.context,frame,tx.data(),rx.data(),deadline);
        if (input) std::copy_n(rx.data()+prefix,step.dataBytes,input);
        input = nullptr;
        output = nullptr;
        result.sent -= before;
        result.received -= before;
        return result;
    }
};
using Owner = bringup::Port<Fake>;

void exercise(Part p, bool configure = false) {
    auto board = wiring(p);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    board.spi.profile.setConfig = configure;
#else
    (void)configure;
#endif
    Fake sdk(p.map);
    Owner owner(sdk);
    check(!owner.open(board),"lane open");
    const auto port = owner.lanePort();
    check(port.pins == 4 && port.inactiveNs == 1000 && port.maxBytes == 64,"lane limits");
    Controller c(port,board.format,board.spi.profile,board.startup);
    auto& m = sdk.chip;
    check(c.startup(deadline,{2,1,1}).detail.code == C::Success,"real controller startup");
    if (configure) {
        check(std::count_if(m.log.begin(),m.log.end(),[](const Session& s) {
            return s.requested.size() == 40 && s.requested[0] == 1;
        }) == 1,"SETCFG once");
    }
    if (p.lanes.sqi())
        check(c.setSqi(true,deadline).code == C::Success && m.sqi &&
              sdk.tx == Bytes{0x38} && sdk.widths == Bytes{1},"serial entry");
    sdk.trace.clear();
    m.bus.sessions = 0;
    const auto read = c.readField(SystemRegister::ByteTest,deadline,1);
    const Byte hi = p.direct() ? 0x30 : 0;
    Bytes expected{p.lanes.read,hi,0x64};
    if (p.modern()) expected.push_back(4);
    expected.resize(expected.size()+p.lanes.dummy+4);
    const bool split = expected.size() > 9;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    check(!read.earlyAlEvents && !read.earlyStatus,"no early samples");
#endif
    check(read.value == 0x87654321 &&
          read.detail.attempts == 1 && read.detail.received == expected.size() &&
          sdk.tx == expected && sdk.trace == (split ? "AL.SESE.H.U" : "AL.SE.H.U") &&
          m.bus.sessions == 1,"BYTE_TEST descriptor, clocks, RX and CS");
    sdk.trace.clear();
    const auto write = c.configureIrq(IrqPin::PushPullHigh,true,0xA5,false,deadline);
    Bytes payload{0x11,1,0,0xA5};
    if (configure) payload = {0x11,0,1,0,0,0,0xA5};
    expected = {p.lanes.write,hi,0x54};
    expected.insert(expected.end(),payload.begin(),payload.end());
    check(write.code == C::Success && write.attempts == 1 && sdk.trace == "AL.SE.H.U" &&
          sdk.tx == expected && m.config == 0xA5000111 && m.bus.sessions == 2,"IRQ_CFG write and effect");
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (p.direct()) {
        // Fill exactly 64 slots, including the leading pad at address 1001.
        const auto count = 59u - p.lanes.dummy;
        Byte data[60]{};
        for (unsigned i = 1; i <= count; ++i) m.ram[i] = Byte(i);
        Controller::FifoRead ram(c);
        const auto r = ram.startScratch({0x1001,count,SmDirection::PdiRead},
            {0x1001,count,{data,nullptr,count}},deadline,1);
        check(r.detail.code == C::Success && r.detail.attempts == 1 && r.detail.received == 64 &&
              sdk.tx.size() == 64 && sdk.tx[1] == 0x50 && sdk.tx[2] == 1 && sdk.tx[3] == count &&
              std::equal(data,data+count,m.ram.begin()+1) && !data[count] && m.bus.sessions == 3,
              "full direct frame excludes leading RX pad from payload");
        m.hooks.observing = [&] { m.bus.advance(1); };
        Controller::FifoWrite tail(c);
        const Byte value = 0xAA;
        const auto w = tail.startScratch({0x1001,1,SmDirection::PdiWrite},
            {0x1001,1,{nullptr,&value,1}},deadline,1);
        check(w.detail.code == C::Success && w.detail.attempts == 1 &&
              sdk.tx == Bytes{p.lanes.write,0x50,1,value} && m.ram[1] == value &&
              m.bus.sessions == 4,"one unaligned RAM byte is a valid direct write");
    }
#endif
    check(c.setSqi(false,deadline).code == C::Success && !m.sqi && sdk.tx == Bytes{0xFF} &&
          sdk.widths == Bytes{Byte(p.lanes.sqi() ? 4 : 1)} &&
          m.bus.sessions == 3u+2u*unsigned(p.direct()),"RSTQIO command width");
}

constexpr Part modern{Device::Lan9253,compat53};
void refusals() {
    Fake sdk(compat53);
    Owner owner(sdk);
    for (unsigned i = 0; i < 10; ++i) {
        auto b = wiring(modern);
        switch (i) {
        case 0: b.spi.mosi = -1; break;
        case 1: b.spi.miso = -1; break;
        case 2: b.sio2 = -1; break;
        case 3: b.sio3 = -1; break;
        case 4: b.sio3 = b.spi.cs; break;
        case 5: b.sio2 = b.sio3; break;
        case 6: b.format = L::Sqi; break;
        case 7: b.spi.profile.mode = 3; break;
        case 8: b.startup.spiConfiguration = 4; break;
        case 9: b.spi.profile.externalEepromDefaults = false; break;
        }
        check(owner.open(b) && sdk.trace.empty(),"bad wiring or sampling declaration before GPIO");
    }
    const auto board = wiring(modern);
    check(!owner.open(board),"valid declaration");
    const auto port = owner.lanePort();
    Byte tx[64]{0xEB,0,0x64,4}, rx[64]{};
    const LaneFrame good{{1,1},{2,4},{1,4},{4,4},{4,4},true};
    auto overflow = good;
    overflow.dummy.bytes = std::size_t(-7);
    const Byte one[]{0xEB};
    check(overflow.wireBytes() == 1 &&
          port.exchange(port.context,overflow,one,rx,deadline).clocks == ClockActivity::NotStarted &&
          sdk.trace == "BF","reject wrapped size before accessing length");
    for (unsigned i = 0; i < 11; ++i) {
        auto f = good;
        tx[0] = 0xEB;
        tx[2] = 0x64;
        tx[6] = 0;
        switch (i) {
        case 0: f.command.lanes = 4; break;
        case 1: f.address.lanes = 2; break;
        case 2: f.length.lanes = 1; break;
        case 3: f.dummy.bytes = std::size_t(-1); break;
        case 4: f.data.bytes = 57; break;
        case 5: tx[0] = 3; break;
        case 6: f.read = false; break;
        case 7: f.data.lanes = 2; break;
        case 8: f.length.bytes = 2; break;
        case 9: tx[6] = 1; break;
        case 10: tx[2] = 0x65; break;
        }
        const auto r = port.exchange(port.context,f,tx,rx,deadline);
        check(r.nativeError && r.clocks == ClockActivity::NotStarted && sdk.trace == "BF","silent refusal");
    }
    tx[2] = 0x64;
    std::fill_n(rx,64,guard);
    const auto r = port.exchange(port.context,good,tx,rx,deadline);
    check(r.received == 12 && std::all_of(rx,rx+8,[](Byte b) { return !b; }) &&
          rx[8] == 0x21 && rx[11] == 0x87 && rx[12] == guard,"zero unused RX and exact payload");
    Fake other(compat53);
    Owner wrong(other);
    other.mismatch = true;
    check(wrong.open(board) == Owner::wrongClock && !wrong.lanePort().exchange &&
          other.trace == "BF","frequency mismatch before acquisition");
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    Fake direct(direct53);
    Owner binding(direct);
    check(!binding.open(wiring({Device::Lan9253,direct53})),"direct open");
    const auto lanes = binding.lanePort();
    Byte request[12]{0xEB,0x10,1,2};
    auto f = good;
    f.data.bytes = 2;
    check(lanes.exchange(lanes.context,f,request,rx,deadline).nativeError &&
          direct.trace == "BF","direct read missing leading pad");
    request[1] = 0x30;
    request[2] = 0x64;
    check(lanes.exchange(lanes.context,f,request,rx,deadline).nativeError &&
          direct.trace == "BF","direct system reads take a DWORD");
#endif
}

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
void systemWrites(Part p, bool configured) {
    auto board = wiring(p);
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    board.spi.profile.setConfig = configured;
#endif
    const std::size_t slots = configured ? 7 : 4;
    for (unsigned i = 0; i < (configured ? 5u : 3u); ++i) {
        Fake sdk(p.map);
        Owner owner(sdk);
        check(!owner.open(board),"system write binding");
        const auto port = owner.lanePort();
        Byte tx[]{0xE2,0x30,0x54,0xAA,0,0xBB,0,0xCC,0,0xDD}, rx[sizeof tx]{};
        LaneFrame frame{{1,1},{2,4},{},{},{slots,4},false};
        switch (i) {
        case 0: frame.data.bytes = 1; break;
        case 1: tx[2] = 0x55; break;
        case 2: frame.data.bytes = slots-1; break;
        case 3: frame.data.bytes = 4; break;
        case 4: tx[8] = 1; break;
        }
        const auto r = port.exchange(port.context,frame,tx,rx,deadline);
        check(r.nativeError == Owner::refused && r.clocks == ClockActivity::NotStarted &&
              !r.sent && !r.received && sdk.trace == "BF" && sdk.chip.log.empty(),
              "reject incomplete, unaligned or malformed direct system write before acquisition");
    }
}
#endif

void faults() {
    const auto board = wiring(modern);
    auto otherBoard = wiring({Device::Lan9252,compat52});
    otherBoard.spi.profile.clockHz = 40'000'000;
    Fake other(compat52);
    other.fast = true;
    Owner second(other);
    check(!second.open(otherBoard),"independent 40 MHz binding");
    Controller peer(second.lanePort(),otherBoard.format,otherBoard.spi.profile,otherBoard.startup);
    for (unsigned i = 0; i < 9; ++i) {
        Fake sdk(compat53);
        Owner owner(sdk);
        check(!owner.open(board),"fault open");
        Controller c(owner.lanePort(),board.format,board.spi.profile,board.startup);
        auto& m = sdk.chip;
        check(c.startup(deadline,{2,1,1}).detail.code == C::Success,"startup before fault");
        sdk.trace.clear();
        const auto before = m.log.size();
        auto& fault = m.fault(before+1);
        switch (i) {
        case 0: sdk.acquireError = -70; break;
        case 1: sdk.failAt = 1; break;
        case 2: sdk.failAt = 2; break;
        case 3: sdk.reset = true; break;
        case 4: sdk.late = true; break;
        case 5: fault.stopAfter = 0; break;
        case 6: fault.loseAfter = 0; break;
        case 7: sdk.csError = -72; sdk.releaseError = -73; break;
        case 8: sdk.releaseError = -73; break;
        }
        if (i >= 2 && i <= 4) {
            const auto r = c.readField(SystemRegister::ByteTest,deadline,1);
            const auto& o = r.detail.open;
            check(!r.value && r.detail.sent == 4 && r.detail.received == 4 &&
                  flags(o,false,false) && !o.eepromClaimUnresolved && !o.eepromCommandOutstanding &&
                  !o.miiClaimUnresolved && !o.miiCommandOutstanding &&
                  r.detail.nativeError == (i == 2 ? -71 : Owner::refused) &&
                  r.detail.attempt.generationChanged == (i == 3) &&
                  r.detail.attempt.lateReturn() == (i == 4) &&
                  sdk.trace == (i == 2 ? "AL.SES.H.U" : "AL.SE.H.U"),"retire header, stop before RX");
        } else {
            const auto r = c.setSqi(true,deadline);
            const auto& o = r.open;
            check(r.code == (i < 2 ? C::TransferError : i < 7 ? C::LengthMismatch : C::CleanupError) &&
                  r.attempts == 1 && r.nativeError == (i == 0 ? -70 : i == 1 ? -71 : 0) &&
                  r.cleanupError == (i == 7 ? -72 : i == 8 ? -73 : 0) &&
                  flags(o,false,false,i != 0,i >= 7) && !o.eepromClaimUnresolved &&
                  !o.eepromCommandOutstanding && !o.miiClaimUnresolved && !o.miiCommandOutstanding &&
                  m.sqi == (i >= 6) && sdk.trace == (i == 0 ? "A" : i == 1 ? "AL.S.H.U" : "AL.SE.H.U"),
                  "mode effect, native failure, cleanup and open conditions");
        }
        const auto trace = sdk.trace;
        check(!sdk.pending && !sdk.input && !sdk.output &&
              !c.probeHost(2*deadline,1).matched() && sdk.trace == trace &&
              m.log.size() == before + unsigned(i >= 5),"no retained borrow or replay");
        check(peer.probeHost(deadline,1).matched() && other.chip.bus.sessions == 3*(i+1) &&
              !other.chip.sqi && sdk.trace == trace,"a failed binding leaves the second owner usable");
    }
}
} // namespace

int main() {
    for (Part p : {Part{Device::Lan9252,compat52},modern,Part{Device::Lan9254,compat54}})
        eachLane(p,[](Part q) { exercise(q); });
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        systemWrites(p,false);
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        systemWrites(p,true);
#endif
    }
    for (auto p : directParts<Part>) eachLane(p,[](Part q) {
        exercise(q);
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        exercise(q,true);
#endif
    });
#endif
    refusals();
    faults();
    return failures ? 1 : 0;
}
