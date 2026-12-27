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
