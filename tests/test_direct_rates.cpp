#include <LAN925x/Controller.h>
#include "support/ChipModel.h"

#include <algorithm>
#include <cstdio>

namespace {
using namespace lan925x;
using namespace fixture;
using Code = OperationCode;
using Direction = SmDirection;
constexpr StartupBoard board{0x5678,0,1,0};
constexpr StartupLimits once{1,1,1};
constexpr std::int64_t deadline = 100'000;
unsigned failures{};

void check(bool pass, const char* message) {
    if (!pass && ++failures <= 15) std::fprintf(stderr, "FAIL: %s\n", message);
}

SpiProfile profile(Map map) {
    return {map.part == 0x9253 ? Device::Lan9253 : Device::Lan9254, SpiPdi::Direct, 0x1234,
            Byte(map.part == 0x9253 ? 0 : 3), 12'000'000, 80'000'000, true};
}

void defaults(Map map) {
    ChipModel chip(map);
    auto spi = profile(map);
    spi.clockHz = 12'000'001;
    Controller higher(chip.port(), spi, board);
    check(higher.startup(deadline,once).detail.code == Code::InvalidRequest && chip.log.empty(),
          "clock extension is off by default");
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    Controller owner(chip.port(137), profile(map), board);
    check(owner.startup(deadline,once).detail.code == Code::Success, "static startup");
    chip.log.clear();
    Controller::FifoRead read(owner);
    Bytes data(128);
    const auto r = read.startScratch({0x1003,128,Direction::PdiRead},
                                    {0x1003,128,{data.data(),nullptr,128}},deadline,1);
    check(r.detail.code == Code::Pending && r.hostBytes == 127 &&
          read.check().detail.code == Code::Success && chip.log.size() == 2,
          "static chunking remains selected");
#endif
}

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
// Independent check at each sampling edge in sections 9.3.2.3 and
// 9.5. READ is never available above 30 MHz. Inspect all 39 slots
// so that moving a count onto an unused opcode cannot pass.
bool covers(const std::array<Byte,40>& tx, unsigned hz) {
    const auto fits = [](unsigned clocks, unsigned ns, unsigned rate) {
        return std::uint64_t{clocks}*1'000'000'000 >= std::uint64_t{ns}*rate;
    };
    if (tx[0] != 1 || !tx[4] || (!tx[2] && tx[3]) || (!tx[20] && tx[21])) return false;
    for (unsigned i = 7; i < tx.size(); ++i) {
        if (i >= 19 && i <= 21) continue;
        const auto reset = i == 7 || i == 13 ? 1 : i == 10 ? 2 : i == 16 ? 4 : i == 34 ? 3 : 0;
        if (tx[i] != reset) return false;
    }
    if (hz <= 30'000'000 && (!fits(1u+8u*tx[1],370,hz) || !fits(8u+8u*tx[2],370,hz) ||
                             !fits(8u+8u*tx[3],370,hz))) return false;
    if (!fits(1u+8u*tx[4],610,hz) || !fits(32u+24u*tx[5]+8u*tx[6],610,hz)) return false;
    if (!fits(8u+8u*tx[20],250,hz) || !fits(8u+8u*tx[21],250,hz)) return false;
    for (unsigned tail = 1; tail <= 4; ++tail) {
        const auto bytes = tx[21] + tail + (tail-1)*tx[20];
        if (!fits(8*bytes,490,hz)) return false;
    }
    return true;
}

void configuration(Map map) {
    auto spi = profile(map);
    check(!planDirectConfig(spi,39), "SETCFG cannot be split");
    const auto slow = planDirectConfig(spi,40);
    check(slow && covers(slow->frame,spi.clockHz) && slow->frame[1] == 1 &&
          slow->frame[4] == 1, "SETCFG independent of high clock and long spans");
    if (!slow) return;
    auto trial = slow->counts;
    trial.read.betweenDwords = 1;
    check(!planDirectConfig(spi,40,trial), "READ forbids zero within and positive between");
    trial.read.withinDword = 1;
    check(planDirectConfig(spi,40,trial).has_value(), "READ permits both nonzero");
    trial.write.betweenDwords = 1;
    check(!planDirectConfig(spi,40,trial), "byte WRITE has the same restriction");
    spi.clockHz = 20'000'000;
    check(!planDirectConfig(spi,40), "higher clock requires explicit selection");
    spi.higherDirectClock = true;
    // Figures 9-1, 9-19 to 9-21. At 80 MHz FASTREAD needs 49 clocks
    // and a one-byte WRITE tail needs 40, including its eight data clocks.
    constexpr std::array<Byte,40> at80{
        1, 0,0,0, 6,0,3, 1,0,0, 2,0,0, 1,0,0, 4,0,0,
        0,2,4, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 3,0,0, 0,0,0};
    for (unsigned base : {14'750'000u,14'754'098u,16'326'530u,20'000'000u,21'621'621u,
                          30'000'000u,32'000'000u,40'000'000u,52'459'016u,80'000'000u}) {
        for (auto hz : {base-1,base,base+1}) {
            spi.clockHz = spi.boardLimitHz = hz;
            const auto plan = planDirectConfig(spi,40);
            if (hz > 80'000'000) { check(!plan,"pin ceiling"); continue; }
            check(plan && covers(plan->frame,hz), "cover every access at actual SCK");
            if (!plan) continue;
            if (hz == 80'000'000) check(plan->frame == at80,"literal 40-byte SETCFG");
            auto less = plan->counts;
            --less.fastRead.initial;
            check(!planDirectConfig(spi,40,less), "first FASTREAD short");
            if (plan->counts.fastRead.betweenDwords) {
                less = plan->counts;
                --less.fastRead.betweenDwords;
                check(!planDirectConfig(spi,40,less), "next FASTREAD short");
            }
            if (plan->counts.write.betweenDwords) {
                less = plan->counts;
                --less.write.betweenDwords;
                check(!planDirectConfig(spi,40,less), "partial WRITE short");
            }
            if (hz <= 30'000'000) {
                less = plan->counts;
                --less.read.initial;
                check(!planDirectConfig(spi,40,less), "first READ short");
            }
            --spi.boardLimitHz;
            check(!planDirectConfig(spi,40), "lower board ceiling");
        }
    }
}

void lengths(Map map) {
    // Independent long division into two base-128 digits, including
    // encodings too large for a contiguous RAM range on either part.
    for (unsigned n = 1; n <= 16'383; ++n) {
        const auto encoded = encodeDirectLength(n);
        check(encoded && encoded->first == n%128 + (n > 127 ? 128u : 0u) &&
              encoded->second == n/128, "14-bit length");
    }
    check(!encodeDirectLength(0) && !encodeDirectLength(16'384) && !encodeDirectLength(SIZE_MAX),
          "invalid wire lengths");
    Bytes tx(16'389), rx(tx.size());
    auto spi = profile(map);
    spi.longFrames = DirectBuffers{tx.data(),rx.data(),tx.size()};
    using Cmd = DirectCommand;
    using Status = DirectStatus;
    check(planDirect(spi,{Cmd::FastRead,0x1000,16'383},tx.size()).status == Status::InvalidWindow &&
          planDirect(spi,{Cmd::FastRead,0x1000,16'384},SIZE_MAX).status == Status::InvalidLength &&
          planDirect(spi,{Cmd::FastRead,0x1000,16'383,DirectAddress::Fixed},tx.size()).status ==
              Status::InvalidWindow, "no wrapping or partial fixed DWORD");
    const auto fixed = planDirect(spi,{Cmd::FastRead,0x2FFC,16'380,DirectAddress::Fixed},tx.size());
    check(fixed.ready() && fixed.header == std::array<Byte,4>{11,0x2F,0xFC,0xFC} &&
          fixed.lengthHigh == 0x7F && fixed.wireBytes == 16'386, "largest aligned fixed repeat");
    spi.higherDirectClock = spi.setConfig = true;
    spi.clockHz = 80'000'000;
    tx.resize(81'914);
    rx.resize(tx.size());
    spi.longFrames = DirectBuffers{tx.data(),rx.data(),tx.size()};
    const DirectRequest repeat{Cmd::ByteWrite,0x1003,16'383,DirectAddress::Fixed};
    check(planDirect(spi,repeat,81'913).status == Status::FrameTooLarge &&
          planDirect(spi,repeat,81'914).wireBytes == 81'914, "four gaps per repeated lane 3");
    // 1005, 1004, 1003, 1002, 1001. Only the gap after 1003 costs four.
    check(planDirect(spi,{Cmd::ByteWrite,0x1005,5,DirectAddress::Decrement},18).wireBytes == 18,
          "descending byte addresses use the preceding lane");
}

void clocks(Map map) {
    for (unsigned hz : {14'749'999u,14'750'000u,14'750'001u,14'754'098u,14'754'099u,
                        19'999'999u,20'000'000u,20'000'001u,39'999'999u,40'000'000u,40'000'001u,
                        79'999'999u,80'000'000u,80'000'001u}) {
        ChipModel chip(map);
        auto spi = profile(map);
        spi.higherDirectClock = true;
        spi.clockHz = spi.boardLimitHz = hz;
        Controller owner(chip.port(),spi,board);
        const auto r = owner.startup(deadline,once);
        const bool fits = hz <= 14'754'098;
        check(r.detail.code == (fits ? Code::Success : Code::InvalidRequest) &&
              chip.bus.sessions == (fits ? 16u : 0u), "first fetch gates startup");
        if (fits) {
            chip.hooks.observing = [&] { chip.bus.advance(1); };
            check(owner.writeUserRam(0,1,42,deadline,1).detail.code == Code::Success &&
                  owner.readUserRam(0,1,deadline,1).value == 42, "higher clock independent of long spans");
        }
    }
}

bool flags(const OpenConditions& o, bool write = false, bool buffer = false, bool bus = false) {
    return o.writePossiblyCommitted == write && o.bufferPossiblyOpened == buffer &&
           o.busNotReleased == bus && !o.transferNotRetired && !o.csrCommandOutstanding &&
           !o.fifoEngineActive && !o.eepromClaimUnresolved && !o.eepromCommandOutstanding &&
           !o.miiClaimUnresolved && !o.miiCommandOutstanding;
}

void frames(Map map, unsigned n, unsigned lane, bool higher) {
    ChipModel chip(map);
    auto spi = profile(map);
    spi.higherDirectClock = higher;
    if (higher) spi.clockHz = 14'754'098;
    const unsigned size = n + lane + (n > 127 ? 6u : 5u);
    Bytes tx(size+1,0xCC), rx(size+1,0xDD);
    spi.longFrames = DirectBuffers{tx.data(),rx.data(),size};
    chip.interruptOutput = true;
    chip.core[0x150] = 4;
    chip.dummyStatus = 0xA7;
    auto declaration = board;
    declaration.spiConfiguration = 4;
    Controller owner(chip.port(size),spi,declaration);
    check(owner.startup(deadline,once).detail.code == Code::Success, "long frame startup");
    chip.log.clear();
    chip.bus.sessions = 0;
    chip.hooks.observing = [&] { chip.bus.advance(1); };
    const unsigned address = 0x1000 + lane;
    Bytes source(n), destination(n);
    for (unsigned i = 0; i < n; ++i) source[i] = Byte(i*31 + i/256 + 1);
    Controller::FifoWrite write(owner);
    Controller::FifoRead read(owner);
    const auto w = write.startScratch({address,n,Direction::PdiWrite},
                                      {address,n,{nullptr,source.data(),n}},deadline,1);
    const auto r = read.startScratch({address,n,Direction::PdiRead},
                                    {address,n,{destination.data(),nullptr,n}},deadline,1);
    check(chip.log.size() == 2 && chip.bus.sessions == 2 && w.detail.code == Code::Success &&
          r.detail.code == Code::Success && w.coreBytes == n && r.coreBytes == n &&
          w.detail.attempts == 1 && r.detail.attempts == 1 && flags(r.detail.open) &&
          flags(w.detail.open) && r.spanValid() && source == destination,
          "single command each way");
    if (chip.log.size() != 2) return;
    Bytes input{2,0xD0,Byte(lane)};
    input.insert(input.end(),source.begin(),source.end());
    Bytes output;
    if (n == 127) output = {11,0x50,3,0x7F};
    else if (n == 128) output = {11,0x50,3,0x80,1};
    else if (n == 255) output = {11,0x50,3,0xFF,1};
    else if (n == 8192) output = {11,0x50,0,0x80,0x40};
    else check(false,"missing vector");
    const auto status = output.size();
    output.resize(size);
    const auto& a = chip.log[0];
    const auto& b = chip.log[1];
    check(a.requested == input && b.requested == output && a.released && b.released &&
          a.coreBytesWritten == n && a.directAddresses == b.directAddresses &&
          a.directUnits == b.directUnits && a.directAddresses.size() == n &&
          a.directAddresses.front() == address && a.directAddresses.back() == address+n-1 &&
          b.selectedUs >= a.retiredUs + 2 && a.miso.size() == n+3 && b.miso.size() == size &&
          b.miso[status] == 0xA7 && b.miso[status-1] == 0xDE &&
          std::equal(source.begin(),source.end(),b.miso.end()-n) &&
          tx.back() == 0xCC && rx.back() == 0xDD, "exact commands, pad, interrupt and hold");
}

void refusals(Map map) {
    ChipModel chip(map);
    auto spi = profile(map);
    Bytes storage(274), data(128);
    for (auto bad : {DirectBuffers{}, DirectBuffers{storage.data(),nullptr,137},
                     DirectBuffers{storage.data(),storage.data()+136,137}}) {
        spi.longFrames = bad;
        Controller owner(chip.port(137),spi,board);
        check(owner.startup(deadline,once).detail.code == Code::InvalidRequest &&
              chip.log.empty(), "invalid wire storage");
    }
    spi.longFrames = DirectBuffers{storage.data(),storage.data()+137,137};
    auto bad = spi;
    bad.device = Device::Lan9252;
    check(!hostReadBytes(bad) && !planDirectConfig(bad,40), "no LAN9252 direct rate");
    bad = spi;
    bad.pdi = SpiPdi::Compatibility;
    check(!hostReadBytes(bad) && !planDirectConfig(bad,40), "no compatibility fallback");
    bad = spi;
    bad.externalEepromDefaults = false;
    check(!hostReadBytes(bad) && !planDirectConfig(bad,40), "require external EEPROM defaults");
    const ScratchWindow region{0x1003,128,Direction::PdiRead};
    for (unsigned i = 0; i < 4; ++i) {
        spi.longFrames->capacity = i == 1 ? 136 : 137;
        Controller owner(chip.port(i == 0 ? 136 : 137),spi,board);
        check(owner.startup(deadline,once).detail.code == Code::Success, "capacity setup");
        chip.log.clear();
        auto* out = i == 2 ? storage.data()+1 : i == 3 ? storage.data()+138 : data.data();
        Controller::FifoRead read(owner);
        const auto r = read.startScratch(region,{0x1003,128,{out,nullptr,128}},deadline,1);
        check(r.detail.code == Code::InvalidRequest && flags(r.detail.open) &&
              !r.detail.attempts && chip.log.empty(), "no split, overrun or payload alias");
    }
}

SpiProfile configured(Map map, unsigned hz = 80'000'000) {
    auto spi = profile(map);
    spi.higherDirectClock = hz > 12'000'000;
    spi.setConfig = true;
    spi.clockHz = hz;
    return spi;
}

// Literal triples from tables 9-1 to 9-3 and integer cycle budgets.
struct Timing {
    unsigned hz;
    Byte initial, readGap, fast, boundary, withinWrite, betweenWrite;
};
constexpr Timing timings[]{
    {12'000'000,1,0,1,0,0,0}, {14'750'000,1,0,1,0,0,0}, {20'000'000,1,0,2,0,1,1},
    {25'000'000,2,1,2,0,1,1}, {40'000'000,0,0,3,0,1,2}, {80'000'000,0,0,6,3,2,4}};

Bytes command(Timing t) {
    return {1, t.initial,t.readGap,t.readGap, t.fast,0,t.boundary,
            1,0,0, 2,0,0, 1,0,0, 4,0,0, 0,t.withinWrite,t.betweenWrite,
            0,0,0, 0,0,0, 0,0,0, 0,0,0, 3,0,0, 0,0,0};
}

void startup(Map map, Timing t) {
    auto spi = configured(map,t.hz);
    if (t.hz == 20'000'000) {
        for (unsigned address : {0x140u,0x1100u}) {
            const auto plan = planDirect(spi,{DirectCommand::FastRead,address,1},40);
            check(plan.ready() && plan.counts.initial == 2 && plan.first.clocks == 17 &&
                  plan.first.requiredNs == 610, "SETCFG gives 850 ns before the first sample");
        }
    }
    ChipModel chip(map);
    chip.elapsed = 0;
    Controller small(chip.port(39),spi,board);
    check(small.startup(deadline,once).detail.code == Code::FrameTooLarge &&
          chip.log.empty(), "reserve SETCFG before discovery");
    const bool fast = t.hz > 30'000'000;
    const Bytes initial = fast ? Bytes{11,0x30,0x64,4,0,0,0,0,0} : Bytes{3,0x30,0x64,0,0,0,255};
    Bytes signature = initial;
    signature.resize(fast ? 8u+t.fast : 7u+t.initial+3u*t.readGap);
    if (!fast) { signature[6] = 0; signature.back() = 255; }
    Bytes pdi{11,0x41,0x40,1};
    pdi.resize(5u+t.fast);
    const auto total = 3*initial.size()+40+signature.size()+92+13u*(t.fast-1u);
    const auto minimum = static_cast<std::int64_t>((total*8'000'000 + t.hz-1)/t.hz);
    Controller owner(chip.port(40),spi,board);
    check(owner.startup(chip.bus.nowUs+minimum,once).detail.code == Code::Deadline &&
          chip.log.empty(), "reserve discovery, SETCFG and confirmation before CS");
    Controller::Startup op(owner);
    const auto until = chip.bus.nowUs+minimum+1;
    auto r = op.start(until,once);
    for (unsigned i = 1; i <= 18; ++i) {
        if (i > 1) r = op.check();
        const auto& d = r.detail;
        check(d.attempts == i && d.operation == Operation::DirectStartup &&
              d.code == (i == 18 ? Code::Success : Code::Pending) &&
              flags(d.open,i == 4 || i == 5) && chip.log.size() == i &&
              chip.log.back().released && chip.log.back().deadline == until &&
              chip.log.back().miso.size() == d.attempt.received &&
              !d.attempt.lengthMismatch, "one session per startup step");
        if (i == 4) check(d.phase == OperationPhase::SetConfig && d.attempt.sent == 40 &&
                          !r.hostValue && !r.target, "addressless SETCFG");
        if (i == 5) check(d.phase == OperationPhase::ByteTest && r.hostValue == 0x87654321,
                          "single signature check");
        if (i == 6) check(d.phase == OperationPhase::DirectRead && d.offset == 0x140 &&
                          r.validation.value == 0x82, "core confirmation");
    }
    if (chip.log.size() != 18) return;
    check(chip.configurations == 1 && chip.log[0].requested == initial &&
          chip.log[3].requested == command(t) && chip.log[4].requested == signature &&
          chip.log[5].requested == pdi && chip.log[5].miso.back() == 0x82 &&
          r.detail.sent == total && r.detail.received == total &&
          owner.state() == AccessState::Ready, "exact startup and counts");
    chip.log.clear();
    check(owner.probeHost(deadline,1).matched() && owner.invalidate() &&
          owner.startup(deadline,once).detail.code == Code::Success &&
          chip.log.size() == 19 && chip.log[0].requested == signature &&
          chip.log[3].requested == signature && chip.configurations == 1,
          "reuse verified framing without replay");

    Word timer = 0x20000000;
    chip.hooks.system = [&](std::uint16_t a, std::size_t n, bool write, Word& word) {
        if (a != 0x308C || n != 4) return false;
        if (write) timer = word;
        else word = timer;
        return true;
    };
    chip.log.clear();
    Bytes load{2,0x30,0x8C,0xCD};
    for (Byte b : Bytes{0xAB,0,32}) {
        load.resize(load.size()+t.withinWrite);
        load.push_back(b);
    }
    const auto cost = static_cast<std::int64_t>(((load.size()+signature.size())*8'000'000+t.hz-1)/t.hz);
    check(owner.loadTimer(0xABCD,chip.bus.nowUs+cost).code == Code::Deadline && chip.log.empty() &&
          owner.loadTimer(0xABCD,chip.bus.nowUs+cost+1).code == Code::Success &&
          chip.log.size() == 2 && chip.log.back().requested == load && timer == 0x2000ABCD,
          "configured system read and write with exact reservation");
    chip.hooks.observing = [&] { chip.bus.advance(1); };
    check(owner.writeUserRam(0,4,0x78563412,deadline,1).detail.code == Code::Success &&
          owner.writeUserRam(0,4,0xAB00,deadline,1,0xFF00).detail.code == Code::Success &&
          owner.readUserRam(0,4,deadline,1).value == 0x7856AB12, "configured masked writes");
}

void quarantined(Controller& owner, ChipModel& chip) {
    const auto sessions = chip.log.size();
    const auto probe = owner.probeHost(deadline,1);
    check(probe.detail.code == Code::Invalidated && flags(probe.detail.open,true) &&
          owner.invalidate(), "probe cannot guess framing");
    const auto r = owner.startup(deadline,once);
    check(r.detail.code == Code::Invalidated && flags(r.detail.open,true) &&
          !r.detail.attempts && owner.state() == AccessState::Uncertain &&
          owner.readUserRam(0,1,deadline,1).detail.code != Code::Success &&
          chip.log.size() == sessions, "quarantine survives invalidation and restart");
}

void interrupted(Map map, unsigned step, unsigned fault) {
    ChipModel chip(map);
    Controller owner(chip.port(40),configured(map),board);
    auto& f = chip.fault(step);
    const auto bytes = step == 4 ? 40u : step == 5 ? 14u : 11u;
    unsigned observations{};
    switch (fault) {
    case 0: f.refuse = true; break;
    case 1: f.stopAfter = bytes-1; break;
    case 2: f.loseAfter = 0; break;
    case 3: f.lateAfter = 1; break;
    case 4: f.releaseAfter = 1; break;
    case 5: f.resetAfter = bytes; break;
    case 6: f.report = SpiTransfer{0,0,-13,0,ClockActivity::Unknown}; break;
    case 7:
        chip.hooks.observing = [&] {
            if (chip.log.size() == step && ++observations == 2) chip.reset();
        };
        break;
    case 8: f.corruptReply = 0; break;
    }
    const Code codes[]{Code::TransferError,Code::LengthMismatch,Code::LengthMismatch,
                       Code::Deadline,Code::CleanupError,Code::Invalidated,Code::TransferError,
                       Code::Invalidated,step == 5 ? Code::ByteOrder : Code::ConfigurationMismatch};
    const auto r = owner.startup(deadline,once);
    const auto& d = r.detail;
    const bool reset = fault == 5 || fault == 7;
    const bool effect = step != 4 || fault != 0;
    check(d.code == codes[fault] && d.attempts == step && chip.log.size() == step &&
          d.phase == (step == 4 ? OperationPhase::SetConfig : step == 5 ? OperationPhase::ByteTest :
                      OperationPhase::DirectRead) && d.attempt.requested == bytes &&
          flags(d.open,effect,false,fault == 4) && d.attempt.generationChanged == reset &&
          d.nativeError == (fault == 0 ? -9 : fault == 6 ? -13 : 0) &&
          d.cleanupError == (fault == 4 ? -6 : 0) && d.attempt.lateReturn() == (fault == 3) &&
          owner.state() != AccessState::Ready, "SETCFG and confirmation faults");
    if (fault == 4) chip.release();
    if (!reset && effect) {
        quarantined(owner,chip);
        chip.reset();
    }
    const auto prior = chip.configurations;
    const auto again = owner.startup(2*deadline,{2,1,1});
    check(again.detail.code == Code::Success && chip.configurations == prior+1 &&
          chip.log.size() > step && chip.log[step].requested == Bytes{11,0x30,0x64,4,0,0,0,0,0},
          "known reset defaults or untouched chip allow explicit restart");
}

void abandon(Map map) {
    ChipModel wrong(map);
    auto invalid = configured(map,80'000'001);
    invalid.boardLimitHz = invalid.clockHz;
    Controller excessive(wrong.port(),invalid,board);
    check(excessive.startup(deadline,once).detail.code == Code::InvalidRequest &&
          wrong.log.empty(), "SETCFG cannot exceed the pin limit");
    wrong.revision = 42;
    Controller mismatch(wrong.port(),configured(map),board);
    check(mismatch.startup(deadline,once).detail.code == Code::WrongRevision &&
          wrong.log.size() == 3 && !wrong.configurations, "identity gates SETCFG");
    for (unsigned step : {4u,5u}) {
        Bus bus;
        ChipModel a(map,bus), b(map,bus);
        Controller owner(a.port(),configured(map),board), other(b.port(),configured(map),board);
        {
            Controller::Startup op(owner);
            auto r = op.start(deadline,once);
            for (unsigned i = 1; i < step; ++i) r = op.check();
            check(r.detail.code == Code::Pending && flags(r.detail.open,true), "abandon confirmation");
        }
        quarantined(owner,a);
        check(other.startup(deadline,once).detail.code == Code::Success && b.configurations == 1,
              "isolated SETCFG on a shared bus");
    }
}

void pacedRam(Map map, unsigned n, unsigned lane, bool whole) {
    ChipModel chip(map);
    auto spi = configured(map);
    const unsigned address = 0x1000 + lane;
    Bytes tx(32768), rx(tx.size()), source(n), target(n);
    if (whole) spi.longFrames = DirectBuffers{tx.data(),rx.data(),tx.size()};
    Controller owner(chip.port(whole ? tx.size() : 64),spi,board);
    check(owner.startup(deadline,once).detail.code == Code::Success, "paced RAM setup");
    chip.log.clear();
    chip.hooks.observing = [&] { chip.bus.advance(1); };
    for (unsigned i = 0; i < n; ++i) source[i] = Byte(i*31 + i/256 + 1);
    Controller::FifoWrite write(owner);
    auto w = write.startScratch({address,n,Direction::PdiWrite},
                                {address,n,{nullptr,source.data(),n}},deadline,1);
    if (!whole) check(w.hostBytes == 18, "18 aligned write bytes fit a 64-byte port");
    for (unsigned i = 0; i < n && w.detail.code == Code::Pending; ++i) w = write.check();
    const auto writes = chip.log.size();
    Controller::FifoRead read(owner);
    auto r = read.startScratch({address,n,Direction::PdiRead},
                               {address,n,{target.data(),nullptr,n}},deadline,1);
    if (!whole) check(r.hostBytes == 32, "32 aligned reads fit a 64-byte port");
    for (unsigned i = 0; i < n && r.detail.code == Code::Pending; ++i) r = read.check();
    check(w.detail.code == Code::Success && r.detail.code == Code::Success &&
          w.coreBytes == n && r.spanValid() && source == target &&
          (!whole || (writes == 1 && chip.log.size() == 2)), "paced RAM progress");
    unsigned offset{};
    for (std::size_t i = 0; i < chip.log.size(); ++i) {
        const auto& s = chip.log[i];
        if (i == writes) offset = 0;
        const auto a = address+offset;
        const bool input = i < writes;
        Bytes expected{Byte(input ? 2 : 11),Byte((input ? 0xC0 : 0x40) + a/256),Byte(a)};
        const auto length = s.directAddresses.size();
        if (length > n-offset) { check(false,"RAM overrun"); return; }
        if (!input) {
            expected.push_back(Byte(length%128 + (length >= 128 ? 128 : 0)));
            if (length >= 128) expected.push_back(Byte(length/128));
            expected.resize(expected.size()+6+a%4);
        }
        for (unsigned j = 0; j < length; ++j) {
            if (j) {
                const bool boundary = (a+j)%4 == 0;
                const auto gap = input ? (boundary ? 4u : 2u) : (boundary ? 3u : 0u);
                expected.resize(expected.size()+gap);
            }
            expected.push_back(input ? source[offset] : 0);
            ++offset;
        }
        check(s.released && s.requested == expected && (whole || expected.size() <= 64),
              "interleaved dummy bytes with no trailing gap");
    }
}

void recovery(Map map, ResetScope scope) {
    ChipModel chip(map);
    Controller owner(chip.port(),configured(map),board);
    check(owner.startup(deadline,once).detail.code == Code::Success, "configured reset setup");
    chip.log.clear();
    chip.hooks.observing = [&] { chip.bus.advance(1); };
    Controller::Reset op(owner);
    auto r = op.start(scope,deadline,3);
    for (unsigned i = 0; i < 16 && r.detail.code == Code::Pending; ++i) {
        if (r.checkAfterUs) chip.bus.nowUs = *r.checkAfterUs;
        r = op.check();
    }
    const bool retained = scope == ResetScope::EtherCatCore;
    check(r.detail.code == Code::Success && flags(r.detail.open) && chip.log.size() >= 5 &&
          chip.log.front().requested.size() == 14 &&
          chip.log.back().requested.size() == (retained ? 14u : 9u) &&
          owner.startup(deadline,once).detail.code == Code::Invalidated,
          "SPI block follows reset scope and admission requires a new generation");
    chip.reset();
    check(owner.startup(deadline,{2,1,1}).detail.code == Code::Success &&
          chip.configurations == 2, "fresh defaults after external reset");
}

void rediscovery(Map map) {
    ChipModel chip(map);
    Controller owner(chip.port(),configured(map),board);
    check(owner.startup(deadline,once).detail.code == Code::Success, "rediscovery setup");
    chip.log.clear();
    chip.bus.nowUs = 0;
    check(owner.probeHost(deadline,1).detail.code == Code::ClockError && chip.log.empty(),
          "reject clock regression before configured discovery");
    chip.bus.advance(1000);
    check(owner.startup(deadline,once).detail.code == Code::Success && chip.configurations == 1,
          "clock fault leaves verified counts intact");
    chip.reset();
    chip.log.clear();
    check(owner.startup(deadline,{2,1,1}).detail.code == Code::Success &&
          chip.configurations == 2 && chip.log.front().requested.size() == 9,
          "generation change while Ready forgets confirmed counts");
    // Two 14-byte guards, 13-byte RESET_CTL and two 9-byte recovery reads.
    chip.log.clear();
    chip.elapsed = 0;
    Controller::Reset op(owner);
    const auto now = chip.bus.nowUs;
    check(op.start(ResetScope::Digital,now+6,1).detail.code == Code::Deadline &&
          chip.log.empty(), "budget all 59 digital reset bytes");
    auto r = op.start(ResetScope::Digital,now+7,1);
    if (r.detail.code == Code::Pending) r = op.check();
    // Exercise the minimum budget with the first recovery CS accepted.
    // recovery() also covers the extra poll when that CS is ignored.
    chip.waitingForRise = false;
    for (unsigned i = 0; i < 2 && r.detail.code == Code::Pending; ++i) r = op.check();
    check(r.detail.code == Code::Success && r.detail.sent == 59, "exact digital reset reservation");
}

// One preflight anchors every later check. A second sample must be
// compared with the first one instead of replacing it.
void revokedRediscovery(Map map) {
    for (bool held : {false,true}) for (unsigned form : {0u,1u,2u}) for (unsigned fault : {0u,1u,2u}) {
        ChipModel chip(map);
        Controller owner(chip.port(),configured(map),board);
        check(owner.startup(deadline,once).detail.code == Code::Success, "revocation setup");
        if (held) {
            // A failed digital reset leaves both a revoked generation and
            // the hold after its unconfirmed write.
            Controller::Reset op(owner);
            auto r = op.start(ResetScope::Digital,deadline,1);
            for (unsigned i = 0; i < 100 && r.detail.code == Code::Pending; ++i) r = op.check();
            check(r.detail.code != Code::Success && r.detail.open.writePossiblyCommitted &&
                  owner.state() == AccessState::Uncertain, "digital reset without recovery");
        } else check(owner.notify(OwnerEvent::ExternalReset), "revoke the configured binding");
        const auto state = owner.state();
        const auto configurations = chip.configurations;
        chip.reset();
        chip.log.clear();
        unsigned samples{};
        chip.hooks.observing = [&] {
            ++samples;
            if (!fault) ++chip.bus.nowUs;
            if (fault == 1) chip.bus.nowUs = samples == 1 ? deadline : samples == 2 ? deadline - 1000 : chip.bus.nowUs;
            if (fault == 2 && samples == 2) chip.reset();
        };
        const StartupLimits limits{2,1,1};
        ProbeResult probe{};
        CompatibilityResult start{};
        if (!form) probe = owner.probeHost(deadline,2);
        else if (form == 1) start = owner.startup(deadline,limits);
        else {
            Controller::Startup op(owner);
            start = op.start(deadline,limits);
            for (unsigned i = 0; i < 100 && start.detail.code == Code::Pending; ++i) start = op.check();
        }
        const auto& d = form ? start.detail : probe.detail;
        if (!fault) {
            check(form ? d.code == Code::Success && chip.configurations == configurations + 1 &&
                             owner.state() == AccessState::Ready
                       : probe.matched() && chip.configurations == configurations,
                  "stable generation after revocation");
            continue;
        }
        check(chip.log.empty() && !d.attempts && !probe.value && chip.configurations == configurations &&
              owner.state() == state, "no traffic across a broken preflight");
        check(fault == 1 ? d.code == Code::ClockError && d.attempt.invalidTime && d.attempt.deadlineReached
                         : d.code == Code::Invalidated && d.attempt.generationChanged,
              "keep the first preflight sample");
    }

    // The wait after an unconfirmed direct write also anchors discovery.
    // Move the clock back at each sample before the first CS.
    unsigned preflight{};
    for (unsigned back = 0; back <= preflight; ++back) {
        ChipModel chip(map);
        Controller owner(chip.port(),configured(map),board);
        check(owner.startup(deadline,once).detail.code == Code::Success, "unconfirmed write setup");
        check(owner.writeStationAlias(0x1234,deadline,1).detail.open.writePossiblyCommitted &&
              owner.state() == AccessState::Uncertain, "clock stopped during the write hold");
        chip.log.clear();
        unsigned samples{};
        chip.hooks.observing = [&] {
            if (chip.log.empty()) ++samples;
            chip.bus.nowUs += back && samples == back + 1 && chip.log.empty() ? -1 : 1;
        };
        const auto r = owner.probeHost(deadline,1);
        if (!back) {
            preflight = samples - 1;
            check(r.matched() && preflight >= 4, "discovery after the write hold");
        } else check(r.detail.code == Code::ClockError && r.detail.attempt.invalidTime && chip.log.empty(),
                     "clock regression before the first CS");
    }
}

void isolation() {
    Bus bus;
    ChipModel a(direct53,bus), b(direct54,bus);
    Bytes tx(134), rx(134), data(128);
    auto spi = profile(direct53);
    spi.longFrames = DirectBuffers{tx.data(),rx.data(),134};
    Controller first(a.port(134),spi,board);
    spi = profile(direct54);
    spi.higherDirectClock = true;
    spi.clockHz = 14'750'000;
    Controller second(b.port(134),spi,board);
    check(first.startup(deadline,once).detail.code == Code::Success &&
          second.startup(deadline,once).detail.code == Code::Success, "two profiles on one bus");
    a.log.clear();
    b.log.clear();
    a.fault(1).resetAfter = 5;
    Controller::FifoRead one(first), two(second);
    const ScratchWindow region{0x1000,128,Direction::PdiRead};
    const RamSpan span{0x1000,128,{data.data(),nullptr,128}};
    const auto interrupted = one.startScratch(region,span,deadline,1);
    check(interrupted.detail.code == Code::LengthMismatch && interrupted.detail.attempt.generationChanged &&
          a.log.size() == 1 && a.log.front().requested.size() == 134 &&
          first.state() == AccessState::Closed, "short transfer also reports reset");
    check(two.startScratch(region,span,deadline,1).detail.code == Code::Pending &&
          two.check().detail.code == Code::Success && b.log.size() == 2 &&
          b.log.front().requested.size() == 132 && second.state() == AccessState::Ready,
          "generation and single-command choice stay local");
}

void mailbox(Map map, bool write, unsigned fault) {
    ChipModel chip(map);
    auto spi = profile(map);
    Bytes tx(137), rx(137), data(128,0x31);
    spi.longFrames = DirectBuffers{tx.data(),rx.data(),137};
    Controller owner(chip.port(137),spi,board);
    check(owner.startup(deadline,once).detail.code == Code::Success, "mailbox startup");
    chip.log.clear();
    chip.bus.sessions = 0;
    const ManagerSpan sm{0,write ? Direction::PdiWrite : Direction::PdiRead,SmMode::Mailbox,0x1003,128};
    check(chip.configureBuffer(0,sm.start,128,true,!write) &&
          (write || chip.networkAccess(0,true,0,data)), "prepare mailbox");
    if (!write) data.assign(128,0);
    const auto token = owner.bindMapping(sm);
    if (!token) { check(false,"mapping"); return; }
    Controller::BufferTransfer op(owner,*token,sm);
    const RamSpan span{sm.start,128,write ? RamBuffer{nullptr,data.data(),128}
                                         : RamBuffer{data.data(),nullptr,128}};
    // At 12 MHz reserve ceil(137*2/3) or ceil(131*2/3) + two ticks.
    const auto limit = chip.bus.nowUs + (write ? 90 : 92);
    check(op.startMailbox(span,true,limit,1).detail.code == Code::Deadline &&
          chip.log.empty(), "exclusive wire budget");
    const auto bytes = write ? 131u : 137u;
    auto& f = chip.fault(1);
    switch (fault) {
    case 0: f.refuse = true; break;
    case 1: f.stopAfter = 4; break;
    case 2: f.stopAfter = 5; break;
    case 3: f.loseAfter = 0; break;
    case 4: f.lateAfter = bytes; break;
    case 5: f.resetAfter = bytes; break;
    case 6: f.releaseAfter = bytes; break;
    }
    constexpr Code codes[]{Code::TransferError,Code::LengthMismatch,Code::LengthMismatch,
                           Code::LengthMismatch,Code::Deadline,Code::Invalidated,Code::CleanupError};
    const auto r = op.startMailbox(span,true,limit+1,1);
    const auto& d = r.detail;
    const bool effect = fault != 0;
    check(d.code == codes[fault] && d.attempts == 1 && !r.coreBytes && !r.hostBytes &&
          !r.spanValid() && !r.next && r.possibleBytes == (effect ? 128u : 0u) &&
          r.opened == (effect ? CoreEffect::Possible : CoreEffect::None) && r.closed == r.opened &&
          r.handshakePossiblyConsumed == effect && flags(d.open,write && effect,effect,fault == 6) &&
          d.nativeError == (effect ? 0 : -9) && d.cleanupError == (fault == 6 ? -6 : 0) &&
          d.attempt.generationChanged == (fault == 5) && d.attempt.lateReturn() == (fault == 4),
          "long command progress and obligations");
    check(op.check().detail.code == Code::InvalidRequest &&
          op.startMailbox(span,true,deadline,1).detail.code == Code::Invalidated &&
          chip.log.size() == 1 && chip.bus.sessions == unsigned(effect) &&
          (write || data == Bytes(128)), "no replay or publication");
    if (chip.log.empty()) return;
    const auto& s = chip.log.front();
    if (fault == 1 || fault == 2)
        check(s.directAddresses.size() == (write ? fault : fault-1),
              "only the second length byte triggers fetch");
    if (fault == 6) {
        check(chip.bus.selected == &chip && (!write || s.coreBytesWritten == 125),
              "tail still pending on failed CS release");
        chip.release();
    }
    if (fault == 3 || fault == 6)
        check(s.directAddresses.size() == 128 &&
              (write ? chip.buffers[0].writes : chip.buffers[0].reads) == 1,
              "a lost reply or repaired CS can finish the mailbox once");
}
#endif
} // namespace

int main() {
    for (const auto map : {direct53,direct54}) {
        defaults(map);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        configuration(map);
        for (auto timing : timings) {
            const auto base = timing.hz;
            for (auto hz : {base-1,base,base+1}) {
                if (hz > 80'000'000) continue;
                timing.hz = hz;
                startup(map,timing);
            }
        }
        abandon(map);
        rediscovery(map);
        revokedRediscovery(map);
        for (auto scope : {ResetScope::Chip,ResetScope::Digital,ResetScope::EtherCatCore})
            recovery(map,scope);
        pacedRam(map,128,0,false);
        for (unsigned lane = 0; lane < 4; ++lane)
            for (unsigned n : {127u,128u}) pacedRam(map,n,lane,true);
        pacedRam(map,8192,0,true);
        for (unsigned step = 4; step <= 6; ++step)
            for (unsigned fault = 0; fault < (step == 4 ? 8u : 9u); ++fault)
                interrupted(map,step,fault);
        if (map.part == 0x9253) isolation();
        lengths(map);
        clocks(map);
        refusals(map);
        for (auto n : {127u,128u,255u,8192u})
            for (bool higher : {false,true}) frames(map,n,n == 8192 ? 0 : 3,higher);
        for (unsigned fault = 0; fault < 7; ++fault)
            for (bool write : {false,true}) mailbox(map,write,fault);
#endif
    }
    return failures ? 1 : 0;
}
