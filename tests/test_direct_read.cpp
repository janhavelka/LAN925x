#include <LAN925x/Controller.h>
#include "support/ChipModel.h"

#include <cstdio>

namespace {
using namespace fixture;
using namespace lan925x;
using C = OperationCode;
using A = AccessState;
using E = EscRegister;
using S = SystemRegister;
constexpr std::int64_t deadline = 100'000;
constexpr StartupLimits once{1,1,1};
constexpr StartupBoard board{0x5678,0,1,0};
unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok && ++failures <= 10) std::fprintf(stderr, "FAIL: %s\n", message);
}

SpiProfile profile(Device device) {
    return {device, SpiPdi::Direct, 0x1234, 0, 12'000'000, 80'000'000, true};
}

void refused(Device device, Map map) {
    ChipModel chip(map);
    unsigned samples{};
    chip.hooks.observing = [&] { ++samples; };
    Controller owner(chip.port(), profile(device), board);
    Byte byte{};
    check(owner.startup(deadline,once).detail.code == C::InvalidRequest &&
          owner.readLink(deadline,1).detail.code == C::InvalidRequest &&
          owner.consumeActivation(0,deadline,1).detail.code == C::InvalidRequest &&
          owner.readSpan({0x140,1,{&byte,nullptr,1}},deadline,1).detail.code != C::Success &&
          owner.readField(E::Type,deadline,1).detail.code == C::InvalidRequest &&
          owner.state() == A::Closed && !samples && chip.log.empty(), "unsupported direct binding");
}

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
// Tables 5-1, 9-3 and section 9.3.2.1. Complete sessions in validation order.
const std::vector<Bytes> frames{
    {3,0x30,0x64,0,0,0,255}, {3,0x30,0x74,0,0,0,255}, {3,0x30,0x50,0,0,0,255},
    {11,0x41,0x40,1,0,0}, {11,0x41,0x41,1,0,0,0}, {11,0x41,0x50,1,0,0},
    {11,0x41,0x10,2,0,0,0}, {11,0x45,2,2,0,0,0,0,0},
    {11,0x40,0,1,0,0}, {11,0x40,1,1,0,0,0}, {11,0x40,2,2,0,0,0,0,0},
    {11,0x40,4,1,0,0}, {11,0x40,5,1,0,0,0}, {11,0x40,6,1,0,0,0,0},
    {11,0x4E,0,2,0,0,0}, {11,0x4E,4,2,0,0,0}
};

bool flags(const OpenConditions& o, bool held = false) {
    return o.busNotReleased == held && !o.transferNotRetired && !o.csrCommandOutstanding &&
        !o.fifoEngineActive && !o.bufferPossiblyOpened && !o.writePossiblyCommitted &&
        !o.eepromClaimUnresolved && !o.eepromCommandOutstanding &&
        !o.miiClaimUnresolved && !o.miiCommandOutstanding;
}

void prefix(const ChipModel& chip, std::size_t count) {
    check(chip.log.size() == count, "no scan, fallback or replay");
    for (std::size_t i = 0; i < count && i < chip.log.size(); ++i) {
        const auto& s = chip.log[i];
        const auto& expected = i == frames.size() ? frames[3] : frames[i];
        check(s.requested == expected && !s.staged && !s.launched && !s.coreWrite &&
              !s.acknowledged && !s.activationCleared, "read-only wire prefix");
    }
}

void startup(Map map, SpiProfile p) {
    for (Byte config = 0; config < 8; ++config) {
        auto b = board;
        b.spiConfiguration = config;
        ChipModel chip(map);
        const bool enabled = (config & 4) != 0;
        chip.interruptOutput = enabled;
        chip.core[0x150] = config;
        chip.core[0x220] = 0x45;
        chip.core[0x221] = 0xAB;
        chip.dummyStatus = 0xA6;
        const auto before = chip.core;
        p.mode = config & 1 ? 3 : 0;
        p.clockHz = config & 2 ? 10'000'000 : 12'000'000;
        Controller owner(chip.port(9),p,b);
        Controller::Startup op(owner);
        auto r = op.start(deadline,once);
        for (std::size_t i = 0; i < frames.size(); ++i) {
            if (i) r = op.check();
            const auto& d = r.detail;
            const auto& tx = frames[i];
            const bool early = enabled && i >= 6;
            check(d.operation == Operation::DirectStartup && d.attempts == i+1 &&
                  d.code == (i == 15 ? C::Success : C::Pending) && flags(d.open) &&
                  d.attempt.received == tx.size() && d.attempt.sent == tx.size() &&
                  d.space == (i < 3 ? RegisterPath::System : RegisterPath::EscDirect) &&
                  d.offset == ((Word{tx[1]} & 63) * 256 + tx[2]) &&
                  !r.lastCommand && r.target.has_value() == (i >= 3), "one command per step");
            check(early ? r.earlyAlEvents == 0xAB45 && r.earlyStatus == 0xA6 :
                          !r.earlyAlEvents && !r.earlyStatus, "verified enable only");
            if (chip.log.size() != i+1) { check(false,"missing frame"); return; }
            const auto& s = chip.log[i];
            check(s.released && s.deadline == deadline && s.miso.size() == tx.size() &&
                  s.coreRead == (i >= 3) && (i < 3 || s.directUnits == Bytes{tx[3]}),
                  "exact internal fetch and CS");
        }
        prefix(chip,16);
        check(chip.bus.sessions == 16 && r.detail.sent == 113 && r.detail.received == 113 &&
              r.validation.status == StartupStatus::Matched && r.validation.dlStatus == 1 &&
              r.validation.eepromStatus == 0x40 && r.validation.straps == 0xC0 &&
              owner.state() == A::Ready && chip.core == before, "validated direct startup");
        const auto id = owner.readField(S::ByteTest,deadline,1);
        check(id.value == 0x87654321 && chip.log.back().requested == frames[0] &&
              (enabled ? id.earlyAlEvents == 0xAB45 : !id.earlyAlEvents) && !id.earlyStatus,
              "3064 only, no dummy on system READ");
        const auto data = owner.readField(E::PdiControl,deadline,1);
        check(data.value == 0x82 && data.detail.phase == OperationPhase::DirectRead &&
              (enabled ? data.earlyAlEvents == 0xAB45 && data.earlyStatus == 0xA6 :
                         !data.earlyAlEvents && !data.earlyStatus) && owner.state() == A::Ready,
              "event samples separate from PDI");
        check(owner.readField(S::CsrCmd,deadline,1).detail.code == C::InvalidRequest &&
              owner.readField(E::SmActivate,deadline,1).detail.code == C::InvalidRequest &&
              owner.readField(E::AlControl,deadline,1).detail.code == C::InvalidRequest &&
              owner.writeUserRam(127,2,0,deadline,1).detail.code == C::InvalidRequest &&
              owner.clearIrq(irq::etherCat,deadline).code == C::InvalidRequest &&
              chip.log.size() == 18, "no indirect, consuming or unauthorized write");
        chip.core[0x140] = 0x80;
        check(owner.readField(E::PdiControl,deadline,1).value == 0x80 &&
              owner.state() == A::Closed && chip.log.size() == 19, "changed PDI closes binding");
    }
}

void admission(Map map, SpiProfile p) {
    ChipModel chip(map);
    unsigned samples{};
    chip.hooks.observing = [&] { ++samples; };
    const auto reject = [&](SpiProfile spi, DirectStatus reason) {
        Controller owner(chip.port(),spi,board);
        auto r = owner.startup(deadline,once);
        check(r.detail.code == C::InvalidRequest && r.validation.directStatus == reason &&
              owner.probeHost(deadline,1).status == ProbeStatus::InvalidProfile, "profile refusal reason");
    };
    auto spi = p;
    for (auto wait : {DirectWait::WaitAck, DirectWait::Pause}) {
        spi.directWait = wait;
        reject(spi,DirectStatus::UnsupportedWait);
    }
    spi = p;
    spi.clockHz = 12'000'001;
    reject(spi,DirectStatus::OutsideStaticProfile);
    spi.clockHz = 20'000'000;
    reject(spi,DirectStatus::InsufficientClocks);
    spi.clockHz = 9'999'999;
    reject(spi,DirectStatus::OutsideStaticProfile);
    spi = p;
    spi.externalEepromDefaults = false;
    reject(spi,DirectStatus::InvalidProfile);
    Controller missing(chip.port(),p,{0x5678,0,1});
    Controller small(chip.port(8),p,board);
    const auto capacity = small.startup(deadline,once);
    check(missing.startup(deadline,once).detail.code == C::InvalidRequest &&
          capacity.detail.code == C::FrameTooLarge &&
          capacity.validation.directStatus == DirectStatus::FrameTooLarge &&
          !samples && chip.log.empty(), "preflight includes declaration and later padded fields");
    chip.elapsed = 0;
    Controller owner(chip.port(),p,board);
    const auto end = chip.bus.nowUs + 76; // ceil(113*8/12)
    check(owner.startup(end,once).detail.code == C::Deadline && chip.log.empty() &&
          owner.startup(end+1,once).detail.code == C::Success, "exclusive aggregate wire budget");
    StartupRecipe recipe(p,board,1);
    check(recipe.next() && recipe.next()->path == RegisterPath::EscDirect &&
          recipe.observe(RegisterPath::EscCsr,0x140,1,0x82) == StartupStatus::InvalidSample,
          "no indirect transcript");
}

void polling(Map map, SpiProfile p) {
    // Both host phases and the EEPROM pair use their last permitted attempt.
    // 113 + 7 + 7 + 16 = 143 bytes. At 10 MHz reserve 115 us.
    p.clockHz = 10'000'000;
    ChipModel chip(map);
    chip.asleep = true;
    chip.elapsed = 0;
    chip.readyLowReads = chip.eepromBusyReads = 1;
    chip.core[0x502] = 0xC0;
    chip.core[0xE04] = 0xEB;
    Controller owner(chip.port(),p,{0x5678,3,2,0});
    const auto r = owner.startup(chip.bus.nowUs+116,{2,2,1});
    check(r.detail.code == C::Success && r.validation.polls == 2 &&
          r.validation.eepromStatus == 0xC0 && r.validation.straps == 0xEB &&
          r.detail.sent == 143 && r.detail.received == 143 && chip.bus.sessions == 20 &&
          chip.log.front().wake && owner.state() == A::Ready, "bounded wake and two-byte EEPROM");
    constexpr unsigned order[]{0,0,1,1,2,3,4,5,6,7,6,7,8,9,10,11,12,13,14,15};
    for (unsigned i = 0; i < 20 && i < chip.log.size(); ++i)
        check(chip.log[i].requested == frames[order[i]], "only required polls");

    // At 10 MHz a busy pair raises the minimum to ceil(129 * 8 / 10) = 104 us.
    // Even with a stopped clock, refuse before starting the second pair.
    ChipModel tight(map);
    tight.elapsed = 0;
    tight.eepromBusyReads = 1;
    Controller limited(tight.port(),p,board);
    const auto stopped = limited.startup(tight.bus.nowUs + 104,{1,2,1});
    prefix(tight,8);
    check(stopped.detail.code == C::Deadline && stopped.detail.attempts == 8 &&
          stopped.detail.sent == 56 && stopped.detail.received == 56 &&
          stopped.target && stopped.target->address == 0x110 && !stopped.detail.attempt.requested &&
          stopped.validation.polls == 1 && flags(stopped.detail.open) &&
          limited.state() == A::Uncertain, "reserve the full remaining validation after busy");
}

void reentry(Map map, SpiProfile p) {
    ChipModel chip(map);
    chip.interruptOutput = true;
    chip.core[0x150] = 4;
    Controller owner(chip.port(),p,{0x5678,0,1,4});
    Controller::Startup op(owner);
    Controller::FieldRead read(owner);
    unsigned callbacks{};
    chip.hooks.selected = [&] {
        ++callbacks;
        const auto nested = op.check();
        check(nested.detail.operation == Operation::DirectStartup && nested.detail.code == C::Busy &&
              !nested.detail.attempts && !nested.earlyAlEvents && !nested.earlyStatus &&
              read.start(E::Type,deadline,1).detail.code == C::Busy && !owner.invalidate(),
              "no nested check or competing read during startup");
    };
    auto r = op.start(deadline,once);
    while (r.detail.code == C::Pending) r = op.check();
    prefix(chip,16);
    check(r.detail.code == C::Success && callbacks == 16, "one callback for each startup frame");

    // A new event can arrive between address and payload. Neither sample
    // replaces the other, even when the dummy status is an observed zero.
    chip.core[0x220] = 0x10;
    chip.fault(17).corruptReply = 0x0210;
    chip.hooks.selected = [&] {
        ++callbacks;
        check(read.check().detail.code == C::Busy && op.start(deadline,once).detail.code == C::Busy,
              "no nested field check or competing startup");
    };
    const auto events = read.start(E::AlEventRequest,deadline,1);
    check(events.detail.code == C::Success && events.value == 0x0210 &&
          events.earlyAlEvents == 0x10 && events.earlyStatus == 0 &&
          callbacks == 17 && chip.log.size() == 17 &&
          chip.log.back().requested == Bytes{11,0x42,0x20,4,0,0,0,0,0} &&
          !chip.log.back().acknowledged && owner.state() == A::Ready, "distinct event samples");
}

void mismatches(Map map, SpiProfile p) {
    for (unsigned i = 3; i < frames.size(); ++i) {
        if (i == 4) continue; // Device emulation is observed, not prescribed.
        ChipModel chip(map);
        Controller owner(chip.port(),p,board);
        chip.fault(i+1).corruptReply = i == 3 ? 0x80u : i == 6 ? 0u : i == 7 ? 0x800u : 0x55u;
        const auto r = owner.startup(deadline,once);
        prefix(chip,i == 6 ? 8 : i+1);
        check(r.detail.code == C::ConfigurationMismatch && r.validation.status == StartupStatus::Mismatch &&
              r.validation.field.address == ((Word{frames[i][1]} & 63) * 256 + frames[i][2]) &&
              r.validation.value == chip.fault(i+1).corruptReply && flags(r.detail.open) &&
              owner.state() == A::Closed, "stop at first failed comparison");
    }
    ChipModel chip(map);
    chip.eepromBusyReads = 1;
    Controller owner(chip.port(),p,board);
    auto r = owner.startup(deadline,{1,2,1});
    check(r.detail.code == C::Success && r.validation.polls == 2 && r.detail.sent == 129 &&
          chip.log.size() == 18 && chip.log[8].requested == frames[6] &&
          chip.log[9].requested == frames[7], "refresh DL and EEPROM as a pair");
    chip.eepromBusyReads = 1;
    r = owner.startup(deadline,once);
    check(r.detail.code == C::NotReady && r.validation.status == StartupStatus::BusyLimit &&
          r.detail.attempts == 8 && owner.state() == A::Closed, "busy bound revokes previous startup");
}

void faults(Map map, SpiProfile p) {
    for (unsigned call = 1; call <= 17; ++call) {
        for (unsigned fault = 0; fault < 6; ++fault) {
            ChipModel chip(map);
            Controller owner(chip.port(),p,board);
            const bool field = call == 17;
            const auto size = frames[field ? 3 : call-1].size();
            const auto first = size - (call <= 3 ? 4u : frames[field ? 3 : call-1][3]);
            auto& f = chip.fault(call);
            constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,
                                C::Deadline,C::Invalidated,C::CleanupError};
            switch (fault) {
            case 0: f.refuse = true; break;
            case 1: f.stopAfter = first; break;
            case 2: f.loseAfter = first; break;
            case 3: f.lateAfter = first; break;
            case 4: f.resetAfter = size; break;
            case 5: f.releaseAfter = size; break;
            }
            const auto r = owner.startup(deadline,once);
            auto d = r.detail;
            if (field) {
                const auto read = owner.readField(E::PdiControl,deadline,1);
                d = read.detail;
                check(!read.value && !read.lastCommand && chip.log.size() == call &&
                      chip.log.back().requested == frames[3], "discard failed field");
            }
            prefix(chip,call);
            check(d.code == codes[fault] && d.attempts == (field ? 1 : call) &&
                  d.deviceEffectPossible == (fault != 0 || (!field && call > 1)) &&
                  flags(d.open,fault == 5) && d.attempt.lateReturn() == (fault == 3) &&
                  d.attempt.generationChanged == (fault == 4) &&
                  d.attempt.sent == (fault == 0 ? 0 : fault == 1 ? first : size) &&
                  d.attempt.received == (fault == 0 ? 0 : fault <= 2 ? first : size) &&
                  d.cleanupError == (fault == 5 ? -6 : 0) && d.nativeError == (fault == 0 ? -9 : 0),
                  "failed attempt, progress and recovery flags");
            const auto expected = fault == 4 || (call == 1 && !fault) ? A::Closed :
                                  field && !fault ? A::Ready : A::Uncertain;
            check(owner.state() == expected && chip.bus.sessions == call - unsigned(!fault),
                  "state and exact CS count after fault");
            if (fault == 2 && call >= 4) check(chip.log.back().coreRead, "accepted before lost reply");
            if (fault == 5) chip.release();
        }
    }
}

void firstBit(Map map, SpiProfile p) {
    // At 12 MHz the first FASTREAD nominally has 750 ns. Simulate an unavailable
    // high bit despite all six bytes arriving within the callback deadline.
    ChipModel late(map);
    late.fault(4).corruptReply = 0x02;
    Controller start(late.port(),p,board);
    const auto mismatch = start.startup(deadline,once);
    check(mismatch.detail.code == C::ConfigurationMismatch && mismatch.detail.attempt.received == 6 &&
          !mismatch.detail.attempt.lateReturn() && mismatch.validation.value == 2 &&
          late.core[0x140] == 0x82 && start.state() == A::Closed, "bad first bit, timely return");
    prefix(late,4);
}

void publication(Map map, SpiProfile p, C fault) {
    for (unsigned which = 0; which < 3; ++which) {
        ChipModel chip(map);
        chip.core[0x150] = 4;
        chip.interruptOutput = true;
        Controller owner(chip.port(),p,{0x5678,0,1,4});
        unsigned samples{};
        // Completion and publication follow the last CS. Startup checks again after comparison.
        chip.hooks.observing = [&] {
            if (chip.log.size() != (which ? 17u : 16u) || ++samples != (which ? 2u : 3u)) return;
            if (fault == C::Invalidated) ++chip.generation;
            else if (fault == C::ClockError) --chip.bus.nowUs;
            else chip.bus.nowUs = deadline;
        };
        const auto r = owner.startup(deadline,once);
        auto d = r.detail;
        if (!which) {
            check(r.validation.status == StartupStatus::Matched && !r.earlyAlEvents && !r.earlyStatus,
                  "discard early samples at failed startup publication");
        } else {
            const auto field = which == 1 ? FieldSelector{S::ByteTest} : FieldSelector{E::Type};
            const auto data = owner.readField(field,deadline,1);
            d = data.detail;
            check(!data.value && !data.earlyAlEvents && !data.earlyStatus, "discard stale samples");
        }
        const bool closed = fault == C::Invalidated || (which && fault == C::ClockError);
        check(d.code == fault && d.attempt.generationChanged == (fault == C::Invalidated) &&
              d.attempt.invalidTime == (fault == C::ClockError) && !d.attempt.lateReturn() &&
              d.attempt.deadlineAfterReturn == (fault == C::Deadline) && flags(d.open) &&
              owner.state() == (closed ? A::Closed : A::Uncertain), "publication after timely return");
    }
}

void generations() {
    ChipModel a(direct53), b(direct54);
    Controller one(a.port(),profile(Device::Lan9253),board), two(b.port(),profile(Device::Lan9254),board);
    Controller::Startup op(one);
    const auto invalid = op.check();
    auto r = op.start(deadline,once);
    const auto busy = one.startup(deadline,once);
    check(invalid.detail.operation == Operation::DirectStartup && invalid.detail.code == C::InvalidRequest &&
          busy.detail.operation == Operation::DirectStartup && busy.detail.code == C::Busy,
          "direct startup rejected before traffic");
    for (unsigned i = 1; i < 6; ++i) r = op.check();
    check(r.detail.code == C::Pending && one.state() == A::Validating &&
          one.startup(deadline,once).detail.code == C::Busy &&
          two.startup(deadline,once).detail.code == C::Success, "independent controllers");
    a.reset();
    r = op.check();
    check(r.detail.code == C::Invalidated && r.detail.attempt.generationChanged &&
          !r.detail.attempt.requested && r.target && r.target->address == 0x110 &&
          one.state() == A::Closed && two.state() == A::Ready, "reset before DL");
    prefix(a,6);
    unsigned final{};
    b.hooks.observing = [&] { if (++final == 4) ++b.generation; };
    const auto data = two.readField(E::Type,deadline,1);
    check(!data.value && data.detail.code == C::Invalidated && two.state() == A::Closed,
          "field publication checks generation");
}
#endif
} // namespace

int main() {
    refused(Device::Lan9252,compat52);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto map : {direct53,direct54}) {
        const auto p = profile(map.part == 0x9253 ? Device::Lan9253 : Device::Lan9254);
        admission(map,p);
        startup(map,p);
        polling(map,p);
        reentry(map,p);
        mismatches(map,p);
        faults(map,p);
        firstBit(map,p);
        for (auto fault : {C::Invalidated,C::ClockError,C::Deadline}) publication(map,p,fault);
    }
    generations();
#else
    refused(Device::Lan9253,direct53);
    refused(Device::Lan9254,direct54);
#endif
    return failures ? 1 : 0;
}
