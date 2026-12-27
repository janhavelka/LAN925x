#include <LAN925x/Controller.h>
#include "support/ChipModel.h"

#include <cstdio>

namespace {
using namespace fixture;
using namespace lan925x;
using C = OperationCode;
using E = CoreEffect;
using D = SmDirection;
using P = OperationPhase;
constexpr std::int64_t deadline = 100'000;
constexpr StartupBoard board{0x5678,0,1,0};
constexpr StartupLimits once{1,1,1};
unsigned failures{};
void check(bool pass, const char* message) {
    if (!pass && ++failures <= 15) std::fprintf(stderr, "FAIL: %s\n", message);
}

SpiProfile profile(Device device) {
    return {device,SpiPdi::Direct,0x1234,0,12'000'000,12'000'000,true};
}

void disabled(Device device, Map map) {
    ChipModel chip(map);
    Controller owner(chip.port(),profile(device),board);
    Controller::FifoWrite write(owner);
    Byte byte{};
    check(owner.startup(deadline,once).detail.code == C::InvalidRequest &&
          owner.writeUserRam(0,1,1,deadline,1).detail.code == C::InvalidRequest &&
          write.startScratch({0x2000,1,D::PdiWrite},{0x2000,1,{nullptr,&byte,1}},deadline,1)
              .detail.code != C::Success && chip.log.empty(), "disabled binding has no traffic");
}

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
struct Rig {
    ChipModel chip;
    Controller owner;
    explicit Rig(Map map, std::size_t capacity = 64) : chip(map),
        owner(chip.port(capacity), profile(map.part == 0x9253 ? Device::Lan9253 : Device::Lan9254), board) {
        check(owner.startup(deadline,once).detail.code == C::Success, "direct startup");
        chip.log.clear();
        chip.bus.sessions = 0;
        ticking();
    }
    void ticking() {
        chip.hooks.observing = [this] { chip.bus.advance(1); };
    }
};

bool flags(const OpenConditions& o, bool write = false, bool buffer = false, bool bus = false) {
    return o.writePossiblyCommitted == write && o.bufferPossiblyOpened == buffer &&
        o.busNotReleased == bus && !o.transferNotRetired && !o.csrCommandOutstanding &&
        !o.fifoEngineActive && !o.eepromClaimUnresolved && !o.eepromCommandOutstanding &&
        !o.miiClaimUnresolved && !o.miiCommandOutstanding;
}

void user(Map map) {
    Rig rig(map,9);
    auto& c = rig.owner;
    auto& chip = rig.chip;
    check(c.writeUserRam(1,2,1,deadline,1).detail.code == C::InvalidRequest &&
          c.writeUserRam(128,1,1,deadline,1).detail.code == C::InvalidRequest &&
          c.writeUserRam(0,1,0x100,deadline,1).detail.code == C::InvalidRequest &&
          c.writeUserRam(0,1,2,deadline,1,1).detail.code == C::InvalidRequest &&
          c.readUserRam(0,3,deadline,1).detail.code == C::InvalidRequest && chip.log.empty(),
          "silent width, mask, value and index refusals");
    const auto w = c.writeUserRam(127,1,0xAB,deadline,1);
    check(w.detail.code == C::Success && w.detail.operation == Operation::UserRamWrite &&
          w.target && w.target->path == RegisterPath::EscDirect && w.detail.offset == 0xFFF &&
          w.detail.phase == P::DirectWrite && flags(w.detail.open) && !w.lastCommand && !w.value &&
          w.detail.attempts == 1 && chip.core[0xFFF] == 0xAB, "single byte at end of core");
    const auto id = c.readField(SystemRegister::IdRev,deadline,1);
    check(id.value == ((Word{map.part} << 16) | 0x1234u) && chip.log.size() == 2 &&
          chip.log[0].requested == Bytes{2,0x4F,255,0xAB} &&
          chip.log[1].requested == Bytes{3,0x30,0x50,0,0,0,255} &&
          chip.log[1].selectedUs - chip.log[0].retiredUs >= 2, "post-write gap before ID_REV");
    check(c.writeUserRam(0,4,0x12345678,deadline,1).detail.code == C::Success &&
          chip.log.back().requested == Bytes{2,0xCF,0x80,0x78,0x56,0x34,0x12} &&
          chip.log.back().directUnits == Bytes{4}, "aligned DWORD little endian");
    Controller::UserRam merge(c);
    auto r = merge.startWrite(2,2,0x50,deadline,1,0xF0);
    check(r.detail.code == C::Pending && !r.value &&
          chip.log.back().requested == Bytes{11,0x4F,0x82,2,0,0,0,0,0} &&
          c.probeHost(deadline,1).status == ProbeStatus::Busy, "masked update owns binding");
    r = merge.check();
    check(r.detail.code == C::Success && r.detail.attempts == 2 && r.detail.sent == 14 &&
          chip.log.back().requested == Bytes{2,0xCF,0x82,0x54,0x12} &&
          c.readUserRam(0,4,deadline,1).value == 0x12545678, "one merge write");

    // Frozen clock cannot grant a write gap or a later recovery probe.
    chip.hooks.observing = {};
    auto before = chip.log.size();
    check(c.writeUserRam(2,2,0,chip.bus.nowUs+12,1,1).detail.code == C::Deadline &&
          chip.log.size() == before, "reserve 14 bytes and hold before merge read");
    // A single apparent tick may represent almost no time at a tick edge.
    unsigned samples{};
    chip.hooks.observing = [&] {
        if (chip.log.size() > before && ++samples == 2) chip.bus.advance(1);
    };
    const auto stalled = c.writeUserRam(0,4,0,deadline,1);
    check(stalled.detail.code == C::NotReady && flags(stalled.detail.open,true) &&
          samples == 66 && chip.bus.nowUs == chip.log.back().retiredUs + 1 &&
          c.readField(SystemRegister::IdRev,deadline,1).detail.code == C::NotReady &&
          c.probeHost(deadline,1).status == ProbeStatus::NotReady &&
          c.startup(deadline,once).detail.code == C::NotReady && chip.log.size() == before+1,
          "bounded wait, no further command while pending");
    Rig other(map);
    check(other.owner.writeUserRam(0,1,7,deadline,1).detail.code == C::Success, "independent chip");
    // Recovery can fail before discovery. Keep every observed cause even
    // though there is no exchange to report and no new write to reconcile.
    unsigned observations{};
    chip.hooks.observing = [&] {
        if (++observations == 2) --chip.bus.nowUs;
    };
    const auto rollback = c.startup(deadline,once).detail;
    check(rollback.code == C::ClockError && rollback.attempt.invalidTime &&
          !rollback.attempts && chip.log.size() == before+1, "rollback in recovery hold");
    observations = 0;
    chip.hooks.observing = [&] {
        if (++observations == 2) {
            chip.reset();
            chip.bus.advance(1);
        }
    };
    const auto reset = c.startup(chip.bus.nowUs+1,once).detail;
    check(reset.operation == Operation::DirectStartup && reset.code == C::Invalidated &&
          reset.attempt.generationChanged && reset.attempt.deadlineReached &&
          !reset.attempt.lateReturn() && !reset.attempts && !reset.deviceEffectPossible &&
          flags(reset.open) && chip.log.size() == before+1, "reset at recovery deadline");
    rig.ticking();
    // The reset leaves the chip waiting for the first CS rise before BYTE_TEST responds.
    check(c.startup(deadline,{2,1,1}).detail.code == C::Success && chip.log.size() == before+18 &&
          chip.log[before+1].selectedUs >= chip.log[before].retiredUs+2, "fresh guarded startup");
}

void userSamples(Map map) {
    for (bool enabled : {false,true}) {
        ChipModel chip(map);
        auto b = board;
        chip.core[0x150] = enabled ? 4 : 0;
        b.spiConfiguration = chip.core[0x150];
        chip.interruptOutput = enabled;
        chip.core[0x220] = 0x45;
        chip.core[0x221] = 0xAB;
        chip.dummyStatus = 0xA6;
        Controller owner(chip.port(),profile(map.part == 0x9253 ? Device::Lan9253 : Device::Lan9254),b);
        check(owner.startup(deadline,once).detail.code == C::Success, "User RAM sample setup");
        chip.log.clear();
        chip.hooks.observing = [&] { chip.bus.advance(1); };
        chip.core[0xF80] = 0x51;
        const auto read = owner.readUserRam(0,1,deadline,1);
        check(read.value == 0x51 && (enabled ? read.earlyAlEvents == 0xAB45 && read.earlyStatus == 0xA6
                                             : !read.earlyAlEvents && !read.earlyStatus),
              "User RAM read separates samples from payload");
        Controller::UserRam op(owner);
        const auto merge = op.startWrite(0,1,2,deadline,1,0xF);
        check(merge.detail.code == C::Pending && !merge.value &&
              (enabled ? merge.earlyAlEvents == 0xAB45 && merge.earlyStatus == 0xA6
                       : !merge.earlyAlEvents && !merge.earlyStatus), "merge read samples");
        chip.core[0x220] = 0x67;
        const auto write = op.check();
        check(write.detail.code == C::Success && chip.core[0xF80] == 0x52 && !write.value &&
              (enabled ? write.earlyAlEvents == 0xAB67 : !write.earlyAlEvents) &&
              !write.earlyStatus && chip.log.size() == 3, "WRITE has a fresh address sample and no dummy");
        chip.hooks.observing = {};
        const auto stalled = owner.writeUserRam(0,1,3,deadline,1);
        check(stalled.detail.code == C::NotReady && stalled.detail.open.writePossiblyCommitted &&
              !stalled.earlyAlEvents && !stalled.earlyStatus && chip.log.size() == 4,
              "failed hold discards samples");
    }
}

Bytes pattern(std::size_t n) {
    Bytes b(n);
    for (std::size_t i = 0; i < n; ++i) b[i] = Byte(i*31 + i/256 + 1);
    return b;
}

RamBuffer storage(Bytes& data, bool write) {
    return write ? RamBuffer{nullptr,data.data(),data.size()} : RamBuffer{data.data(),nullptr,data.size()};
}

// Derive CS boundaries and internal lane groups by advancing one address
// at a time. No production planner, encoded address or length as input.
bool trace(const ChipModel& chip, bool write, std::size_t start, const Bytes& data,
           std::size_t capacity, const FifoResult& r) {
    std::size_t count{}, pos{}, total{};
    while (pos < data.size()) {
        if (count >= chip.log.size()) return false;
        const auto& s = chip.log[count];
        if (write && count && s.selectedUs - chip.log[count-1].retiredUs < 2) return false;
        ++count;
        const auto address = start+pos;
        Bytes tx(write ? 3 : 5 + address%4);
        tx[0] = write ? 2 : 11;
        tx[1] = Byte(0x40 + address/256);
        tx[2] = Byte(address);
        std::vector<std::uint16_t> visited;
        Bytes groups;
        while (pos < data.size() && tx.size() < capacity && visited.size() < 127) {
            if (visited.empty() || (start+pos)%4 == 0) groups.push_back(0);
            ++groups.back();
            visited.push_back(std::uint16_t(start+pos));
            if (!write && (tx.size() >= s.miso.size() || s.miso[tx.size()] != data[pos])) return false;
            tx.push_back(write ? data[pos] : Byte{0});
            ++pos;
        }
        if (!write) tx[3] = Byte(visited.size());
        else if (visited.size() > 1) tx[1] |= 128;
        if (s.requested != tx || s.directUnits != groups || s.directAddresses != visited ||
            s.miso.size() != tx.size() || s.clocked != tx.size() || s.reported.received != tx.size() ||
            !s.released || s.deadline != deadline || s.staged || s.launched || s.error != Error::None)
            return false;
        total += tx.size();
    }
    return count == chip.log.size() && count == chip.bus.sessions && count == r.detail.attempts &&
           total == r.detail.sent && total == r.detail.received;
}

template<class Work>
FifoResult finish(Work& work, FifoResult r) {
    for (std::size_t i = 1; i < r.length && r.detail.code == C::Pending; ++i) {
        const auto count = r.detail.attempts;
        r = work.check();
        check(r.detail.attempts == count+1, "one command per check");
    }
    return r;
}

void scratch(Map map, bool write, std::size_t cap, std::size_t start, std::size_t n) {
    Rig rig(map,cap);
    auto& chip = rig.chip;
    const auto expected = pattern(n);
    auto data = write ? expected : Bytes(n);
    auto image = chip.ram;
    std::copy_n(expected.data(), n, image.data() + (start-0x1000));
    if (!write) chip.ram = image;
    const ScratchWindow region{0x1000,8192,write ? D::PdiWrite : D::PdiRead};
    const RamSpan span{start,n,storage(data,write)};
    Controller::FifoRead rx(rig.owner);
    Controller::FifoWrite tx(rig.owner);
    auto r = write ? finish(tx,tx.startScratch(region,span,deadline,1))
                   : finish(rx,rx.startScratch(region,span,deadline,1));
    check(r.detail.code == C::Success && r.spanValid() == !write && !r.imageValid() &&
          r.detail.phase == (write ? P::DirectWrite : P::DirectRead) && !r.lastCommand &&
          r.hostBytes == n && r.coreBytes == n && r.possibleBytes == n && !r.hostWords &&
          flags(r.detail.open) && !r.next && !r.handshakePossiblyConsumed &&
          data == expected && chip.ram == image, "scratch progress and guards");
    check(trace(chip,write,start,expected,cap,r), "address, padding, bytes, groups and CS trace");
}

void limits(Map map, bool write) {
    Rig rig(map);
    auto& c = rig.owner;
    auto& chip = rig.chip;
    auto data = pattern(64);
    const auto dir = write ? D::PdiWrite : D::PdiRead;
    const auto b = storage(data,write);
    check(!c.planScratch({0x2FFF,2,dir},{0x2FFF,1,b}) &&
          !c.planScratch({0x1000,8192,dir},{0x2FFF,2,b}) &&
          !c.planScratch({0x1000,8192,dir},{0x3000,1,b}) &&
          !c.planScratch({0x1000,8192,dir},{SIZE_MAX,1,b}) &&
          !c.planScratch({0x1000,8192,dir},{0x2000,SIZE_MAX,b}) &&
          !c.planScratch({0x1000,8192,dir},{0x1000,65,b}) &&
          !c.planScratch({0x1000,1,dir,FifoWindow::ExtendedUnverified},{0x1000,1,b}),
          "reject crossing, invalid storage and FIFO opt-in");
    const ScratchWindow region{0x1000,8192,dir};
    const RamSpan crossing{0x2FFF,2,b};
    Controller::FifoWrite tx(c);
    Controller::FifoRead rx(c);
    const auto rejected = write ? tx.startScratch(region,crossing,deadline,1)
                                : rx.startScratch(region,crossing,deadline,1);
    check(rejected.detail.code == C::InvalidRequest && flags(rejected.detail.open) &&
          !rejected.detail.attempts && chip.log.empty(), "no split into system space");
    chip.hooks.observing = {};
    const ManagerSpan sm{0,dir,SmMode::Mailbox,0x1FFF,64};
    auto token = c.bindMapping(sm);
    if (!token) { check(false,"mapping"); return; }
    Controller::BufferTransfer op(c,*token,sm);
    const RamSpan span{sm.start,64,b};
    // WRITE 64 + 6 header bytes and two holds. READ 64 + two headers,
    // two dummies and two sets of three pads. Round once at 12 MHz.
    const auto minimum = write ? 51 : 54;
    check(chip.configureBuffer(0,sm.start,64,true,!write) &&
          (write || chip.networkAccess(0,true,0,data)), "configure boundary mailbox");
    check(op.startMailbox(span,false,deadline,1).detail.code == C::InvalidRequest &&
          op.startMailbox(span,true,chip.bus.nowUs+minimum,1).detail.code == C::Deadline &&
          chip.log.empty(), "whole operation reserved before opening");
    c.revokeMappings();
    check(op.startMailbox(span,true,deadline,1).detail.code == C::InvalidRequest &&
          chip.log.empty(), "stale session");
    token = c.bindMapping(sm);
    if (!token) { check(false,"new mapping"); return; }
    Controller::BufferTransfer fresh(c,*token,sm);
    const auto until = chip.bus.nowUs + minimum + 1;
    auto first = fresh.startMailbox(span,true,until,1);
    check(first.detail.code == (write ? C::NotReady : C::Pending) && chip.log.size() == 1,
          "one more tick admits the first frame");
    if (write) {
        check(first.detail.code == C::NotReady && first.possibleBytes == 61 &&
              flags(first.detail.open,true,true), "frozen clock cannot complete write");
    } else {
        c.revokeMappings();
        auto end = fresh.check();
        check(end.detail.code == C::Invalidated && end.coreBytes == 56 && end.possibleBytes == 56 &&
              end.opened == E::Completed && end.closed == E::None && flags(end.detail.open,false,true) &&
              chip.log.size() == 1, "revocation keeps confirmed opening, no second frame");
    }
    auto p = profile(map.part == 0x9253 ? Device::Lan9253 : Device::Lan9254);
    p.pdi = SpiPdi::Compatibility;
    ChipModel other(map.part == 0x9253 ? compat53 : compat54);
    Controller compat(other.port(),p,board);
    check(compat.startup(deadline,once).detail.code == C::Success &&
          !compat.planScratch({0x1FFF,64,dir},span), "default FIFO range unchanged");
}

void managed(Map map, bool write, bool mailbox) {
    Rig rig(map);
    auto& chip = rig.chip;
    const ManagerSpan sm{3,write ? D::PdiWrite : D::PdiRead,
                         mailbox ? SmMode::Mailbox : SmMode::Buffered,0x1FFF,112};
    auto data = pattern(112);
    auto peer = write ? Bytes(112) : data;
    if (!write) data.assign(112,0);
    check(chip.configureBuffer(3,sm.start,112,mailbox,!write) &&
          (write || chip.networkAccess(3,true,0,peer)), "network preparation");
    const auto status = rig.owner.readField(EscRegister::SmStatus,deadline,1,3);
    check(status.value && (*status.value & 1) == (write ? 0u : 1u) &&
          chip.log.size() == 1 && chip.log[0].requested == Bytes{11,0x48,0x1D,1,0,0,0},
          "passive manager status before permission");
    chip.log.clear();
    chip.bus.sessions = 0;
    const auto token = rig.owner.bindMapping(sm);
    if (!token) { check(false,"mapping"); return; }
    Controller::BufferTransfer op(rig.owner,*token,sm);
    const auto b = storage(data,write);
    const auto first = mailbox ? op.startMailbox({sm.start,1,b},true,deadline,1)
                               : op.startProcessImage(b,true,deadline,1);
    check(first.opened == E::Completed && first.closed == E::None &&
          first.handshakePossiblyConsumed && flags(first.detail.open,!mailbox && write,true) &&
          first.detail.code == (mailbox ? C::Success : C::Pending) &&
          chip.log.size() == 1 && !chip.log[0].directAddresses.empty() &&
          chip.log[0].directAddresses.front() == sm.start &&
          !(chip.core[0x81D] & 1), "open at first byte, one CS");
    FifoResult last{};
    if (mailbox) {
        const auto middle = op.startMailbox({sm.start+1,4,storage(data,write)},true,deadline,1);
        check(middle.detail.code == C::Success && middle.opened == E::None &&
              middle.closed == E::None && middle.handshakePossiblyConsumed &&
              op.startMailbox({sm.start+3,1,b},true,deadline,1).detail.code == C::InvalidRequest &&
              chip.log.size() == 2, "continue once without overlap");
        last = op.startMailbox({sm.start+111,1,b},true,deadline,1);
        check(chip.log.size() == 3 && chip.log.back().directAddresses ==
              std::vector<std::uint16_t>{0x206E}, "skip to last byte, no adjacent access");
    } else {
        check(first.hostBytes == (write ? 61u : 56u) && first.coreBytes == first.hostBytes &&
              first.possibleBytes == first.hostBytes && !first.next, "confirmed prefix");
        last = op.check();
        check(trace(chip,write,sm.start,pattern(112),64,last) && last.imageValid() == !write,
              "unaligned image across 1FFF");
    }
    const auto& manager = chip.buffers[3];
    check(last.detail.code == C::Success && last.closed == E::Completed && last.next &&
          last.next->closed() == E::Completed && flags(last.detail.open) &&
          last.handshakePossiblyConsumed && !manager.denied &&
          (write ? manager.writes : manager.reads) == 1, "one close");
    if (write) check(chip.networkAccess(3,false,0,peer), "network receipt");
    if (!mailbox) check(peer == data, "same image");
    else check(peer[111] == data[0] && peer[4] == data[3], "mailbox payload");
}

void inject(Fault& fault, unsigned kind, std::size_t length) {
    switch (kind) {
    case 0: fault.refuse = true; break;
    case 1: fault.stopAfter = 4; break;
    case 2: fault.loseAfter = 0; break;
    case 3: fault.lateAfter = 1; break;
    case 4: fault.resetAfter = length; break;
    case 5: fault.releaseAfter = 1; break;
    case 6: fault.report = SpiTransfer{0,0,-13,0,ClockActivity::Unknown}; break;
    }
}

constexpr C outcomes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                       C::Invalidated,C::CleanupError,C::TransferError};

void faults(Map map, bool write) {
    for (unsigned kind = 0; kind < 7; ++kind) {
        Rig rig(map);
        auto& chip = rig.chip;
        const ManagerSpan sm{0,write ? D::PdiWrite : D::PdiRead,SmMode::Mailbox,0x1001,5};
        auto data = pattern(5);
        check(chip.configureBuffer(0,sm.start,5,true,!write) &&
              (write || chip.networkAccess(0,true,0,data)), "prepare mailbox");
        if (!write) data.assign(5,0);
        const auto token = rig.owner.bindMapping(sm);
        if (!token) { check(false,"mapping"); return; }
        Controller::BufferTransfer op(rig.owner,*token,sm);
        const RamSpan span{sm.start,5,storage(data,write)};
        inject(chip.fault(1),kind,write ? 8 : 11);
        const auto r = op.startMailbox(span,true,deadline,1);
        const auto& d = r.detail;
        const bool effect = kind != 0;
        check(d.code == outcomes[kind] && d.attempts == 1 && !r.hostBytes && !r.coreBytes &&
              r.possibleBytes == (effect ? 5u : 0u) && !r.next && !r.spanValid() &&
              r.opened == (effect ? E::Possible : E::None) && r.closed == r.opened &&
              r.handshakePossiblyConsumed == effect && flags(d.open,write && effect,effect,kind == 5) &&
              d.attempt.generationChanged == (kind == 4) && d.attempt.lateReturn() == (kind == 3) &&
              d.nativeError == (kind == 0 ? -9 : kind == 6 ? -13 : 0) &&
              d.cleanupError == (kind == 5 ? -6 : 0), "uncertain effects and recovery");
        check(op.check().detail.code == C::InvalidRequest &&
              op.startMailbox(span,true,deadline,1).detail.code == C::Invalidated &&
              chip.log.size() == 1 && chip.bus.sessions == (effect ? 1u : 0u) &&
              (write || data == Bytes(5)), "no replay or failed read copy");
        if (kind == 1) check(chip.log.back().directUnits == (write ? Bytes{1} : Bytes{3}) &&
                             !chip.buffers[0].reads && chip.buffers[0].writes == (write ? 0u : 1u),
                             "first byte flush or length-triggered fetch");
        if (kind == 5) {
            check(chip.bus.selected == &chip && (!write || !chip.buffers[0].writes),
                  "partial tail can remain pending");
            chip.release();
            const auto time = chip.bus.nowUs;
            check(!write || chip.buffers[0].writes == 1, "CS repair can publish");
            if (write) {
                unsigned observations{};
                chip.hooks.observing = [&] {
                    if (++observations == 2) chip.bus.advance(1);
                };
                const auto blocked = rig.owner.startup(deadline,once).detail;
                check(blocked.code == C::NotReady && !blocked.attempts && chip.log.size() == 1 &&
                      chip.bus.nowUs == time+1, "one tick after CS repair cannot admit discovery");
                rig.ticking();
            }
            check(rig.owner.startup(deadline,once).detail.code == C::Success &&
                  chip.log.size() == 17 && (!write || chip.log[1].selectedUs-time >= 2),
                  "recovery waits from restored CS");
        }
        if (kind == 2 || kind == 6)
            check((write ? chip.buffers[0].writes : chip.buffers[0].reads) == 1,
                  "lost reply after close");
    }
}

void writeFaults(Map map) {
    for (unsigned kind = 0; kind < 7; ++kind) {
        Rig rig(map);
        auto& chip = rig.chip;
        inject(chip.fault(1),kind,7);
        const auto r = rig.owner.writeUserRam(0,4,0x12345678,deadline,1);
        check(r.detail.code == outcomes[kind] && r.detail.phase == P::DirectWrite &&
              flags(r.detail.open,kind != 0,false,kind == 5) && chip.log.size() == 1 &&
              chip.log.back().requested == Bytes{2,0xCF,0x80,0x78,0x56,0x34,0x12} &&
              (kind != 1 || (chip.log.back().coreBytesWritten == 1 && chip.core[0xF80] == 0x78)) &&
              (kind != 2 || chip.core[0xF83] == 0x12), "User RAM failure and committed prefix");
    }
    for (unsigned sample : {2u,4u}) {
        Rig rig(map);
        auto& chip = rig.chip;
        unsigned post{};
        chip.hooks.observing = [&] {
            if (!chip.log.empty() && ++post == sample) chip.bus.nowUs = deadline;
            else chip.bus.advance(1);
        };
        const auto d = rig.owner.writeUserRam(0,1,7,deadline,1).detail;
        check(d.code == C::Deadline && d.attempt.deadlineAfterReturn && !d.attempt.lateReturn() &&
              flags(d.open,true) && chip.core[0xF80] == 7 && chip.log.size() == 1,
              "late hold or publication preserves possible write");
    }
    // A cut in the second command must not replay the confirmed prefix.
    for (std::size_t cut = 0; cut <= 6; ++cut) {
        Rig rig(map,9);
        auto& chip = rig.chip;
        auto data = pattern(9);
        check(chip.configureBuffer(0,0x2000,9,false,false), "configure buffered write");
        const ManagerSpan sm{0,D::PdiWrite,SmMode::Buffered,0x2000,9};
        const auto token = rig.owner.bindMapping(sm);
        if (!token) { check(false,"mapping"); return; }
        Controller::BufferTransfer op(rig.owner,*token,sm);
        chip.fault(2).stopAfter = cut;
        chip.fault(2).report = SpiTransfer{0,0,-8,0,ClockActivity::Unknown};
        check(op.startProcessImage(storage(data,true),true,deadline,1).detail.code == C::Pending,
              "first command");
        const auto r = op.check();
        check(r.detail.code == C::TransferError && r.hostBytes == 6 && r.coreBytes == 6 &&
              r.possibleBytes == 9 && r.opened == E::Completed && r.closed == E::Possible &&
              flags(r.detail.open,true,true) && chip.buffers[0].writes == (cut == 6 ? 1u : 0u) &&
              chip.log.back().coreBytesWritten == (cut > 3 ? cut-3 : 0) &&
              op.check().detail.code == C::InvalidRequest && chip.log.size() == 2,
              "unknown clocks bound all tail cuts without retry");
    }
}
#endif
} // namespace

int main() {
    disabled(Device::Lan9252,compat52);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto map : {direct53,direct54}) {
        user(map);
        userSamples(map);
        writeFaults(map);
        for (bool write : {false,true}) {
            limits(map,write);
            managed(map,write,true);
            managed(map,write,false);
            faults(map,write);
            for (std::size_t lane = 0; lane < 4; ++lane)
                for (std::size_t n = 1; n <= 8; ++n)
                    scratch(map,write,64,0x1000+lane,n);
            scratch(map,write,64,0x1FFF,2);
            scratch(map,write,64,0x2FFF,1);
            scratch(map,write,64,0x1003,write ? 61 : 56);
            scratch(map,write,69,0x2FC0,64);
            scratch(map,write,135,0x1003,127);
            scratch(map,write,9,0x1000,8192);
        }
    }
#else
    disabled(Device::Lan9253,direct53);
    disabled(Device::Lan9254,direct54);
#endif
    return failures ? 1 : 0;
}
