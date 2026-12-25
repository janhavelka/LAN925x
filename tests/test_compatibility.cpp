#include <LAN925x/Controller.h>
#include "support/ChipModel.h"

#include <cstdio>
#include <type_traits>

namespace {
using namespace lan925x;
using namespace fixture;
using A = AccessState;
using C = OperationCode;
using P = OperationPhase;
using S = StartupStatus;

static_assert(!std::is_copy_constructible_v<Controller::Startup> &&
              !std::is_move_constructible_v<Controller::Startup>);

unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", message);
    }
}

constexpr std::int64_t deadline = 10000;
constexpr StartupLimits once{1, 1, 1};

struct Part {
    Device device;
    Map map;
    bool first() const { return map.part == 0x9252; }
    SpiProfile profile(Word hz = 40'000'000) const {
        return {device, SpiPdi::Compatibility, 0x1234, 3, hz, 80'000'000, true};
    }
    StartupBoard board() const {
        StartupBoard b{0x5678, 0, 1};
        if (!first()) b.spiConfiguration = 0;
        return b;
    }
};

struct Field {
    std::uint16_t address;
    Byte width;
    Word value, mask;
};

// Independent of the catalog, recipe and frame encoder.
std::vector<Field> order(Part p) {
    const Word count = p.first() ? 4 : 8;
    std::vector<Field> fields{
        {0x140,1,0x80,255}, {0x141,1,0,0}, {0x150,1,0,7},
        {0x110,2,1,1}, {0x502,2,p.first() ? 0u : 64u,0x98A0},
        {0,1,0xC0,255}, {1,1,p.first() ? 2u : 3u,255}, {2,2,0,65535},
        {4,1,p.first() ? 3u : 8u,255}, {5,1,count,255}, {6,1,count,255},
        {0xE00,2,0x5678,65535}, {0xE04,2,p.first() ? 0u : 0xC0u,p.first() ? 7u : 0xEBu}
    };
    if (p.first()) fields.erase(fields.begin() + 2);
    return fields;
}

struct Frame {
    Bytes tx;
    P phase;
    std::uint16_t address{};
    Byte width{};
};
using Trace = std::vector<Frame>;
enum class Waits { None, Eeprom, All };

Trace trace(Part part, bool fast = true, Waits waits = Waits::None) {
    const auto read = [&](Byte hi, Byte lo) {
        if (fast) return part.first() ? Bytes{11,hi,lo,0,0,0,0,0} : Bytes{11,hi,lo,4,0,0,0,0,0};
        return part.first() ? Bytes{3,hi,lo,0,0,0,0} : Bytes{3,hi,lo,0,0,0,255};
    };
    Trace frames;
    if (waits == Waits::All) frames.push_back({read(0,0x64),P::ByteTest});
    frames.push_back({read(0,0x64),P::ByteTest});
    if (waits == Waits::All) frames.push_back({read(0,0x74),P::HwCfg});
    frames.push_back({read(0,0x74),P::HwCfg});
    frames.push_back({read(0,0x50),P::IdRev});
    const auto field = [&](std::uint16_t a, Byte n) {
        frames.push_back({read(3,4),P::CsrIdle,a,n});
        frames.push_back({{2,3,4,Byte(a),Byte(a >> 8),n,0xC0},P::CsrLaunch,a,n});
        if (waits == Waits::All) frames.push_back({read(3,4),P::CsrWait,a,n});
        frames.push_back({read(3,4),P::CsrWait,a,n});
        frames.push_back({read(3,0),P::CsrData,a,n});
    };
    for (const auto& f : order(part)) {
        field(f.address, f.width);
        if (waits != Waits::None && f.address == 0x502) {
            field(0x110,2);
            field(0x502,2);
        }
    }
    return frames;
}

bool flags(const OpenConditions& o, bool outstanding = false, bool write = false, bool bus = false) {
    return o.csrCommandOutstanding == outstanding && o.writePossiblyCommitted == write &&
           o.busNotReleased == bus && !o.transferNotRetired && !o.fifoEngineActive &&
           !o.bufferPossiblyOpened;
}

void verify(const ChipModel& chip, const Trace& expected, std::size_t count,
            const CompatibilityResult& r, std::int64_t until = deadline) {
    check(chip.log.size() == count && r.detail.attempts == count &&
          r.detail.operation == Operation::CompatibilityStartup, "exact exchange bound");
    std::size_t sent{}, received{}, selected{};
    for (std::size_t i = 0; i < chip.log.size(); ++i) {
        const auto& f = expected.at(i);
        const auto& s = chip.log[i];
        check(s.requested == f.tx && s.deadline == until && !s.staged && !s.coreWrite &&
              !s.systemWriteUncertain && !s.acknowledged, "only required frames and no general effects");
        if (i + 1 < count || r.detail.code == C::Success ||
            r.validation.status == S::Mismatch || r.validation.status == S::BusyLimit) {
            check(s.released && s.error == Error::None && s.clocked == f.tx.size() &&
                  s.miso.size() == s.clocked && s.reported.received == s.clocked &&
                  s.reported.sent == s.clocked, "one full duplex CS");
            const bool completion = f.phase == P::CsrWait && expected.at(i+1).phase == P::CsrData;
            check(s.launched == (f.phase == P::CsrLaunch) && s.completed == completion &&
                  s.coreRead == completion && (!completion || (s.csrWidth == f.width &&
                  s.csrAddress == f.address)), "only the requested read completes");
        }
        sent += s.reported.sent;
        received += s.reported.received;
        if (s.error != Error::Refused) ++selected;
    }
    check(r.detail.sent == sent && r.detail.received == received && selected == chip.bus.sessions,
          "cumulative TX, RX and CS");
}

CompatibilityResult run(Controller& owner, bool stepped, StartupLimits limits = once) {
    if (!stepped) return owner.startup(deadline, limits);
    Controller::Startup op(owner);
    auto r = op.start(deadline, limits);
    check(r.detail.attempts <= 1, "start takes one slot");
    while (r.detail.code == C::Pending) {
        const auto previous = r.detail.attempts;
        check(owner.state() == A::Validating && !owner.invalidate() &&
              op.start(deadline, once).detail.code == C::Busy &&
              owner.probeHost(deadline, 1).status == ProbeStatus::Busy, "ownership through Pending");
        check(flags(r.detail.open, r.detail.phase == P::CsrLaunch || r.detail.phase == P::CsrWait),
              "pending command obligation");
        r = op.check();
        check(r.detail.attempts >= previous && r.detail.attempts <= previous + 2, "bounded check");
    }
    check(op.check().detail.code == C::InvalidRequest, "terminal check is silent");
    return r;
}

void success(Part part) {
    for (bool fast : {false,true}) for (bool waits : {false,true}) for (bool stepped : {false,true}) {
        ChipModel chip(part.map);
        chip.elapsed = 0;
        chip.asleep = waits;
        chip.readyLowReads = chip.busyReads = chip.eepromBusyReads = waits ? 1 : 0;
        const auto expected = trace(part,fast,waits ? Waits::All : Waits::None);
        Controller owner(chip.port(), part.profile(fast ? 40'000'000 : 20'000'000), part.board());
        const auto r = run(owner, stepped, waits ? StartupLimits{2,2,2} : once);
        verify(chip, expected, expected.size(), r);
        check(r.detail.code == C::Success && flags(r.detail.open) && r.detail.phase == P::CsrData &&
              r.validation.status == S::Matched && r.validation.polls == (waits ? 2 : 1) &&
              r.validation.dlStatus == 1 && r.validation.straps == order(part).back().value &&
              r.lastCommand == 0x40020E04 && owner.state() == A::Ready, "only final match opens");
    }
}

void mutations(Part part) {
    const auto expected = trace(part);
    std::size_t count = 3;
    for (const auto& field : order(part)) {
        count += 4;
        for (Word bit = 1; bit < (1u << (8 * field.width)); bit <<= 1) {
            for (bool stepped : {false,true}) {
                ChipModel chip(part.map);
                const auto raw = field.value ^ bit;
                chip.core[field.address] = Byte(raw);
                if (field.width == 2) chip.core[field.address + 1] = Byte(raw >> 8);
                Controller owner(chip.port(), part.profile(), part.board());
                const auto r = run(owner, stepped);
                const auto& v = r.validation;
                if (bit & field.mask) {
                    const bool busy = field.address == 0x502 && bit == 0x8000;
                    verify(chip, expected, count + (field.address == 0x110 ? 4u : 0u), r);
                    check(r.detail.code == (busy ? C::NotReady : C::ConfigurationMismatch) &&
                          v.status == (busy ? S::BusyLimit : S::Mismatch) &&
                          v.field.address == field.address && v.field.widthBytes == field.width &&
                          v.field.mask == field.mask && v.value == raw && flags(r.detail.open) &&
                          owner.state() == A::Closed, "first mandatory bit failure and raw word");
                } else {
                    verify(chip, expected, expected.size(), r);
                    check(r.detail.code == C::Success && owner.state() == A::Ready &&
                          v.status == S::Matched, "unmasked bits cannot veto");
                }
            }
        }
    }
}

void wrongInterface(Part part) {
    const auto expected = trace(part);
    for (bool stepped : {false,true}) {
        for (unsigned value = 0; value < 256; ++value) {
            if (value == 0x80) continue;
            ChipModel chip(part.map);
            chip.core[0x140] = Byte(value);
            Controller owner(chip.port(),part.profile(),part.board());
            const auto r = run(owner,stepped);
            verify(chip,expected,7,r);
            check(r.detail.code == C::ConfigurationMismatch && flags(r.detail.open) &&
                  r.validation.status == S::Mismatch && r.validation.field.address == 0x140 &&
                  r.validation.value == value && r.validation.pdi == pdiName(part.device,Byte(value)) &&
                  owner.state() == A::Closed, "only compatibility PDI permits a second command");
        }
        if (part.first()) continue;
        // A 52 image can select the right PDI but leave event output disabled.
        ChipModel chip(part.map);
        auto b = part.board();
        b.spiConfiguration = 4;
        Controller owner(chip.port(),part.profile(),b);
        const auto r = run(owner,stepped);
        verify(chip,expected,15,r);
        check(r.detail.code == C::ConfigurationMismatch && flags(r.detail.open) &&
              r.validation.field.address == 0x150 && r.validation.field.expected == 4 &&
              r.validation.value == 0 && !r.validation.polls && owner.state() == A::Closed,
              "missing event output fails before polling");
    }
}

void idleAfterBusy(Part part) {
    const auto expected = trace(part,true,Waits::Eeprom);
    const std::size_t firstPair = part.first() ? 19 : 23;
    struct Pair { Word dl, error; };
    constexpr Pair cases[]{{0x101,0x1000}, {0x101,0x0800}, {0x101,0x0020},
                           {0x101,0x0080}, {0x100,0x0800}};
    for (bool stepped : {false,true}) {
        for (auto [dl,error] : cases) {
            ChipModel chip(part.map);
            chip.elapsed = 0;
            chip.eepromBusyReads = 1;
            // Defer all comparisons on the first busy sample. On the next
            // pair retain historical errors and fail DL and checksum together
            // in the last case. A third poll is available but forbidden.
            chip.fault(firstPair).corruptReply = 0x9F20;
            const Word status = (part.first() ? 0x6000u : 0x6040u) | error;
            chip.core[0x110] = Byte(dl);
            chip.core[0x111] = Byte(dl >> 8);
            chip.core[0x502] = Byte(status);
            chip.core[0x503] = Byte(status >> 8);
            Controller owner(chip.port(),part.profile(),part.board());
            const auto r = run(owner,stepped,{1,3,1});
            verify(chip,expected,firstPair + 8,r);
            const auto& v = r.validation;
            check(r.detail.code == C::ConfigurationMismatch && r.detail.phase == P::CsrData &&
                  r.target && r.target->address == 0x502 && flags(r.detail.open) &&
                  v.status == S::Mismatch && v.polls == 2 && v.dlStatus == dl &&
                  v.eepromStatus == status && v.field.address == ((dl & 1) ? 0x502 : 0x110) &&
                  v.value == ((dl & 1) ? status : dl) && owner.state() == A::Closed,
                  "first idle fault ends polling with both fresh status words");
        }
    }
}

void declarations(Part part) {
    const auto expected = trace(part);
    for (Byte config = 0; config < (part.first() ? 1 : 8); ++config) {
        for (bool stepped : {false,true}) for (bool wrongSize : {false,true}) {
            ChipModel chip(part.map);
            auto b = part.board();
            b.chipMode = 3;
            b.addressBytes = 2;
            if (!part.first()) {
                b.spiConfiguration = config;
                chip.core[0x150] = config;
            }
            chip.core[0x502] |= 0x80;
            chip.core[0x503] = 0x60; // historical command errors
            chip.core[0xE04] = part.first() ? 7 : 0xEB;
            if (wrongSize) chip.core[0xE04] ^= part.first() ? Byte{4} : Byte{8};
            Controller owner(chip.port(),part.profile(),b);
            const auto r = run(owner,stepped);
            verify(chip,expected,expected.size(),r);
            check(r.detail.code == (wrongSize ? C::ConfigurationMismatch : C::Success) &&
                  owner.state() == (wrongSize ? A::Closed : A::Ready) &&
                  r.validation.eepromStatus == (part.first() ? 0x6080 : 0x60C0) &&
                  r.validation.field.address == 0xE04 && r.validation.value == chip.core[0xE04],
                  "two address bytes, exact SPI configuration and independent size strap");
        }
    }

    // Both words fail. A concurrent reset at publication must retain the first fault.
    ChipModel chip(part.map);
    chip.core[0x110] = 0x42;
    chip.core[0x503] = 8;
    Controller owner(chip.port(),part.profile(),part.board());
    const std::size_t count = part.first() ? 19 : 23;
    unsigned samples{};
    chip.hooks.observing = [&] {
        if (chip.log.size() == count && ++samples == 3) chip.reset();
    };
    const auto r = run(owner,true);
    verify(chip,expected,count,r);
    check(r.detail.code == C::ConfigurationMismatch && r.detail.attempt.generationChanged &&
          owner.state() == A::Closed && r.target && r.target->address == 0x502 &&
          r.validation.field.address == 0x110 && r.validation.value == 0x42 &&
          r.validation.dlStatus == 0x42 && r.validation.eepromStatus == (part.first() ? 0x800 : 0x840),
          "paired status precedence across reset");
}

void faults(Part part) {
    const auto expected = trace(part);
    for (std::size_t i = 0; i < expected.size(); ++i) {
        const auto& frame = expected[i];
        const auto n = frame.tx.size();
        enum FaultKind { Refusal, Short, Lost, Late, Reset, Release, Combined };
        for (auto fault : {Refusal, Short, Lost, Late, Reset, Release, Combined}) {
            for (bool stepped : {false,true}) {
                ChipModel chip(part.map);
                Controller owner(chip.port(), part.profile(), part.board());
                auto& f = chip.fault(i+1);
                C code{};
                switch (fault) {
                case Refusal: f.refuse = true; code = C::TransferError; break;
                case Short: f.stopAfter = n-1; code = C::LengthMismatch; break;
                case Lost: f.loseAfter = 0; code = C::LengthMismatch; break;
                case Late: f.lateAfter = n; code = C::Deadline; break;
                case Reset: f.resetAfter = n; code = C::Invalidated; break;
                case Release: f.releaseAfter = n; code = C::CleanupError; break;
                case Combined:
                    f.lateAfter = f.resetAfter = f.releaseAfter = n;
                    f.report = SpiTransfer{n,0,-8,-6,ClockActivity::Possible};
                    code = C::TransferError;
                    break;
                }
                const auto r = run(owner, stepped);
                const auto& d = r.detail;
                verify(chip, expected, i+1, r);
                const bool write = frame.phase == P::CsrLaunch && fault != Refusal;
                const bool bus = fault == Release || fault == Combined;
                const bool command = frame.phase == P::CsrWait || write;
                check(d.code == code && d.phase == frame.phase && owner.state() != A::Ready &&
                      d.attempt.lateReturn() == (fault == Late || fault == Combined) &&
                      d.attempt.generationChanged == (fault == Reset || fault == Combined) &&
                      d.cleanupError == (bus ? -6 : 0) &&
                      d.nativeError == (fault == Combined ? -8 : fault == Refusal ? -9 : 0) &&
                      flags(d.open,command,write,bus), "fault location and independent obligations");
                if (frame.width)
                    check(r.target && r.target->address == frame.address &&
                          r.target->widthBytes == frame.width && r.validation.status == S::Pending,
                          "incomplete field stays unconsumed");
                if (fault == Lost && write)
                    check(chip.log.back().launched && chip.busy(), "accepted launch never replayed");
                if (bus) chip.release();
            }
        }
    }
}

void refusals(Part part) {
    ChipModel chip(part.map);
    unsigned samples{};
    chip.hooks.observing = [&] { ++samples; };
    const auto refuse = [&](SpiProfile p, StartupBoard b, StartupLimits limits = once) {
        Controller owner(chip.port(),p,b);
        check(run(owner,false,limits).detail.code == C::InvalidRequest &&
              run(owner,true,limits).detail.code == C::InvalidRequest &&
              owner.state() == A::Closed, "invalid declaration");
    };
    auto p = part.profile();
    auto b = part.board();
    refuse(p,b,{0,1,1});
    refuse(p,b,{1,0,1});
    refuse(p,b,{1,1,0});
    refuse(p,{});
    b.siliconRevision.reset();
    refuse(p,b);
    b = part.board();
    b.spiConfiguration.reset();
    if (!part.first()) refuse(p,b);
    b.spiConfiguration = part.first() ? 0 : 8;
    refuse(p,b);
    b = part.board();
    b.addressBytes.reset();
    refuse(p,b);
    b.addressBytes = 0;
    refuse(p,b);
    b.addressBytes = 3;
    refuse(p,b);
    b = part.board();
    b.chipMode.reset();
    refuse(p,b);
    b.chipMode = part.first() ? 1 : 4;
    refuse(p,b);
    p.externalEepromDefaults = false;
    refuse(p,part.board());
    p = part.profile();
    p.pdi = SpiPdi::Direct;
    refuse(p,part.board());
    p = part.profile();
    p.revision.reset();
    refuse(p,part.board());
    p = part.profile();
    p.device = Device{};
    refuse(p,part.board());
    Controller small(chip.port(6),part.profile(),part.board());
    check(run(small,false).detail.code == C::FrameTooLarge && !samples && chip.log.empty(),
          "preflight refusals without callbacks");
}

void limits(Part part) {
    for (bool stepped : {false,true}) {
        for (unsigned scenario = 0; scenario < 6; ++scenario) {
            ChipModel chip(part.map);
            Controller owner(chip.port(),part.profile(),part.board());
            chip.elapsed = 0;
            C code = C::NotReady;
            std::size_t count{};
            switch (scenario) {
            case 0: chip.asleep = true; count = 1; code = C::ByteOrder; break;
            case 1: chip.readyLowReads = 3; count = 4; break;
            case 2: chip.revision = 0x4321; count = 3; code = C::WrongRevision; break;
            case 3: chip.busyReads = 3; count = 8; break;
            case 4: chip.eepromBusyReads = 3; count = part.first() ? 35 : 39; break;
            case 5: chip.fault(3).corruptReply = 0x92511234; count = 3; code = C::WrongDevice; break;
            }
            const auto r = run(owner,stepped,scenario == 0 ? once : StartupLimits{3,3,3});
            check(r.detail.code == code && r.detail.attempts == count && chip.log.size() == count &&
                  chip.bus.sessions == count && flags(r.detail.open,scenario == 3) &&
                  owner.state() != A::Ready, "frozen clock poll limits or host mismatch");
            if (scenario == 4)
                check(r.validation.status == S::BusyLimit && r.validation.polls == 3 &&
                      r.validation.dlStatus == 0 && r.validation.eepromStatus ==
                      (part.first() ? 0x9000 : 0x9040), "busy limit retains both words");
            if (scenario == 5) check(r.hostValue == 0x92511234, "wrong host raw ID");
            if (scenario < 3 || scenario == 5)
                for (const auto& s : chip.log) check(s.requested[0] == 11, "no writes before ID");
        }
    }
    const auto expected = trace(part);
    std::int64_t bytes{};
    for (const auto& frame : expected) bytes += static_cast<std::int64_t>(frame.tx.size());
    for (int extra : {0,1}) {
        ChipModel chip(part.map);
        Controller owner(chip.port(),part.profile(),part.board());
        chip.elapsed = 0;
        const auto until = chip.bus.nowUs + (bytes + 4) / 5 + extra;
        const auto r = owner.startup(until, once);
        verify(chip, expected, extra ? expected.size() : 0, r, until);
        check(r.detail.code == (extra ? C::Success : C::Deadline), "exclusive whole wire budget");
    }
    // Exactly enough time for a single poll everywhere. Charge additional
    // polls while retaining room for all mandatory later fields.
    for (unsigned wait = 0; wait < 3; ++wait) {
        ChipModel chip(part.map);
        chip.elapsed = 0;
        if (wait == 0) chip.readyLowReads = 1;
        if (wait == 1) chip.busyReads = 1;
        if (wait == 2) chip.eepromBusyReads = 1;
        Controller owner(chip.port(),part.profile(),part.board());
        const auto until = chip.bus.nowUs + (bytes + 4) / 5 + 1;
        const auto r = owner.startup(until, {2,2,2});
        const auto count = wait == 0 ? 2u : wait == 1 ? 6u : part.first() ? 19u : 23u;
        verify(chip,expected,count,r,until);
        check(r.detail.code == C::Deadline && !r.detail.attempt.requested &&
              flags(r.detail.open,wait == 1) && owner.state() != A::Ready,
              "extra waits cannot consume the mandatory tail");
    }
}

void boundaries(Part part) {
    const auto expected = trace(part);
    for (auto after : {std::size_t{3}, std::size_t{5}, std::size_t{6}, expected.size()}) {
        for (unsigned sample = 1; sample <= (after == expected.size() ? 3u : 2u); ++sample) {
            for (unsigned fault = 0; fault < 3; ++fault) {
                ChipModel chip(part.map);
                Controller owner(chip.port(),part.profile(),part.board());
                unsigned seen{};
                chip.hooks.observing = [&] {
                    if (chip.log.size() == after && ++seen == sample) {
                        if (fault == 0) chip.reset();
                        if (fault == 1) chip.bus.nowUs = deadline;
                        if (fault == 2) chip.bus.advance(-4);
                    }
                };
                const auto r = run(owner,true);
                verify(chip,expected,after,r);
                // A clear CMD goes straight to DATA admission within checkCore.
                const bool beforeData = after == 6 && sample == 2;
                check(r.detail.code == (fault == 0 ? C::Invalidated : fault == 1 ? C::Deadline :
                      C::ClockError) && owner.state() != A::Ready &&
                      (r.detail.attempt.requested == 0) == beforeData &&
                      (!beforeData || (r.detail.phase == P::CsrData && flags(r.detail.open))) &&
                      r.detail.attempt.deadlineAfterReturn == (fault == 1 && sample > 1 && !beforeData),
                      "no grant at ID, launch, poll or final DATA boundary");
            }
        }
    }

    for (unsigned stop : {3u,5u}) {
        ChipModel chip(part.map);
        Controller owner(chip.port(),part.profile(),part.board());
        Controller::Startup op(owner);
        auto r = op.start(deadline,once);
        while (r.detail.code == C::Pending && chip.log.size() < stop) r = op.check();
        chip.reset();
        r = op.check();
        check(r.detail.code == C::Invalidated && chip.log.size() == stop &&
              flags(r.detail.open,stop == 5) && owner.state() == A::Closed, "reset between dispatches");
    }
}

void exclusive(Part part) {
    ChipModel chip(part.map), other(part.map);
    Controller owner(chip.port(),part.profile(),part.board());
    Controller second(other.port(),part.profile(),part.board());
    Controller::Startup op(owner);
    const auto nested = [&] {
        check(op.check().detail.code == C::Busy && owner.startup(deadline,once).detail.code == C::Busy &&
              owner.state() == A::Validating && !owner.invalidate(), "no nested startup or check");
    };
    chip.hooks.observing = chip.hooks.selected = nested;
    auto r = op.start(deadline,once);
    check(run(second,false).detail.code == C::Success && second.state() == A::Ready,
          "independent controller with equal generation");
    while (r.detail.code == C::Pending) r = op.check();
    chip.hooks.observing = chip.hooks.selected = nullptr;
    check(r.detail.code == C::Success && owner.state() == A::Ready, "reentry cannot disturb startup");
    chip.fault(chip.log.size()+1).refuse = true;
    check(run(owner,false).detail.code == C::TransferError && owner.state() == A::Ready,
          "confirmed first refusal preserves ready");
    chip.bus.advance(-1);
    const auto rollback = run(owner,true);
    chip.bus.advance(1);
    check(rollback.detail.code == C::ClockError && !rollback.detail.attempts &&
          owner.state() == A::Closed, "entry rollback cannot be hidden by clock recovery");
    check(run(owner,false).detail.code == C::Success, "fresh startup after rollback");
    chip.core[0x140] = 4;
    const auto wrong = run(owner,false);
    check(wrong.validation.pdi == "digital I/O" && wrong.validation.value == 4 &&
          owner.state() == A::Closed && second.state() == A::Ready, "wrong loaded PDI closes only one");
    {
        Controller::Startup abandoned(owner);
        auto pending = abandoned.start(deadline,once);
        for (int i = 0; i < 3; ++i) pending = abandoned.check();
        check(pending.detail.code == C::Pending && flags(pending.detail.open,true),
              "retain command obligations on abandonment");
    }
    check(owner.state() == A::Uncertain && chip.busy(), "abandonment never opens access");
}
} // namespace

int main() {
    for (auto part : {Part{Device::Lan9252,compat52}, Part{Device::Lan9253,compat53},
                      Part{Device::Lan9254,compat54}}) {
        refusals(part);
        success(part);
        mutations(part);
        wrongInterface(part);
        idleAfterBusy(part);
        declarations(part);
        faults(part);
        limits(part);
        boundaries(part);
        exclusive(part);
    }
    return failures ? 1 : 0;
}
