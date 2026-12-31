#include "support/IrqModel.h"

#include <cstdio>

namespace {
using namespace fixture;

unsigned failures{};
void check(bool ok, const char* label) {
    if (!ok) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", label);
    }
}

// Exercise only the port. Check physical progress independently of the
// returned prefix, including untouched bytes after a lost reply.
Session send(ChipModel& chip, const Bytes& tx, Error expected = Error::None,
             std::optional<std::size_t> clocked = {}, std::optional<std::size_t> received = {},
             int native = 0) {
    const auto port = chip.port();
    Bytes rx(tx.size(), 0xA5);
    const auto calls = chip.log.size();
    const auto cs = chip.bus.sessions;
    constexpr std::int64_t deadline = 100'000;
    const auto reply = port.exchange(port.context, tx.data(), rx.data(), tx.size(), deadline);
    const auto& s = chip.log.back();
    check(chip.log.size() == calls + 1 && chip.bus.sessions == cs + (expected != Error::Refused) &&
          s.requested == tx && s.deadline == deadline, "one attempt and at most one CS");
    check(s.error == expected, "frame disposition");
    const auto wire = clocked.value_or(expected == Error::Refused ? 0 : tx.size());
    check(s.clocked == wire && s.miso.size() == wire && reply.received == received.value_or(wire) &&
          (native || reply.sent == wire) && (expected != Error::None || reply.nativeError == native),
          "wire and reported counts");
    for (std::size_t i = 0; i < rx.size(); ++i)
        check(rx[i] == (i < reply.received && i < s.miso.size() ? s.miso[i] : 0xA5),
              "initialized MISO prefix");
    return s;
}

void framing() {
    ChipModel old(compat52);
    const Bytes signature{0xDE, 0xDE, 0xDE, 0x21, 0x43, 0x65, 0x87};
    check(send(old, {3, 0, 0x64, 0, 0, 0, 0}).miso == signature, "52 READ");
    check(send(old, {11, 0, 0x50, 0, 0, 0, 0, 0}).miso ==
          Bytes{0xDE, 0xDE, 0xDE, 0xDE, 0x34, 0x12, 0x52, 0x92}, "52 FASTREAD");
    send(old, {11, 0, 0x64, 4, 0, 0, 0, 0, 0}, Error::Dummy);
    send(old, {3, 0x64, 0, 0, 0, 0, 0}, Error::Address);
    send(old, {2, 0, 0x50, 0, 0, 0, 0}, Error::Rights);
    send(old, {3, 0x30, 0x64, 0, 0, 0, 0}, Error::Address);
    send(old, {0xFF, 0, 0x64, 0, 0, 0, 0}, Error::Opcode);
    old.readyLowReads = 1;
    send(old, {3, 0, 0x50, 0, 0, 0, 0}, Error::NotReady);
    send(old, {2, 3, 0, 1, 0, 0, 0}, Error::NotReady);
    check(send(old, {3, 0, 0x74, 0, 0, 0, 0}).miso.back() == 0 &&
          send(old, {3, 0, 0x74, 0, 0, 0, 0}).miso.back() == 8, "READY transition");

    for (auto map : {compat53, compat54, direct53, direct54}) {
        ChipModel chip(map);
        const Byte hi = map.pdi == 0x82 ? 0x30 : 0;
        check(send(chip, {3, hi, 0x64, 0, 0, 0, 255}).miso == signature, "READ termination");
        check(send(chip, {11, hi, 0x64, 4, 0, 0, 0, 0, 0}).miso ==
              Bytes{0xDE, 0xDE, 0xDE, 0xDE, 0xDE, 0x21, 0x43, 0x65, 0x87}, "length before dummy");
        send(chip, {3, hi, 0x64, 0, 0, 0, 0}, Error::Si);
        send(chip, {3, hi, 0x64, 0, 255, 0, 255}, Error::Si);
        send(chip, {3, hi, 0x64, 0, 0, 255}, Error::Short);
        send(chip, {11, hi, 0x64, 3, 0, 0, 0, 0, 0}, Error::Length);
        send(chip, {11, hi, 0x64, 4, 0, 0, 0, 0}, Error::Short);
        send(chip, {11, hi, 0x64, 4, 1, 0, 0, 0, 0}, Error::Dummy);
    }
}

const Bytes readPdi{2, 3, 4, 0x40, 1, 1, 0xC0};
const Bytes readControl{2, 3, 4, 0x21, 1, 1, 0xC0};
const Bytes stage{2, 3, 0, 0x34, 0x12, 0, 0};
const Bytes writeRam{2, 3, 4, 0x82, 0x0F, 2, 0x80};

void syncRights(Map map) {
    ChipModel chip(map);
    const Bytes poll{3,3,4,0,0,0,Byte(map.part == 0x9252 ? 0 : 255)};
    chip.core[0x151] = 0xCC;
    chip.pulse(0);
    chip.pulse(1);
    send(chip, stage);
    for (Byte low : {Byte(0x81),Byte(0xA0),Byte(0xA4)}) {
        send(chip, {2,3,4,low,9,Byte(low == 0x81 ? 1 : 4),128});
        send(chip, poll, Error::Rights);
    }
    chip.core[0x980] = 1;
    for (Byte low : {Byte(0x90),Byte(0x94)}) {
        send(chip, {2,3,4,low,9,4,128});
        send(chip, poll, Error::Rights);
    }
    send(chip, {2,3,4,0x8E,9,2,192});
    send(chip, poll, Error::Rights);
    chip.core[0x983] = 1;
    send(chip, {2,3,4,0x8F,9,1,192});
    send(chip, poll, Error::Rights);
    check(chip.core[0x220] == 12 && !chip.core[0x981] && !chip.core[0x990] &&
          !chip.core[0x9A0] && !chip.core[0x9A4], "denied SYNC accesses leave state intact");
    chip.core[0x980] = 0;
    for (Byte low : {Byte(0x90),Byte(0x94)}) {
        send(chip, {2,3,4,low,9,4,128});
        check(send(chip,poll).coreWrite && chip.core[0x900+low] == 0x34, "start under ECAT");
    }
}

void clockRights(Map map) {
    ChipModel chip(map);
    const Bytes poll{3,3,4,0,0,0,Byte(map.part == 0x9252 ? 0 : 255)};
    struct Field { Byte offset, width; };
    constexpr Field fields[]{{0x10,4},{0x20,4},{0x24,4},{0x28,4},{0x30,2},{0x34,1},{0x35,1}};
    for (auto f : fields) {
        send(chip,{2,3,0,Byte(f.width == 1 ? 7 : 128),0,0,0});
        send(chip,{2,3,4,f.offset,9,f.width,128});
        const bool allowed = map.part != 0x9252;
        check(send(chip,poll,allowed ? Error::None : Error::Rights).coreWrite == allowed,
              "clock PDI rights");
    }
    send(chip,{2,3,0,16,0,0,0});
    for (auto f : {Field{0x10,2},Field{0x14,4},Field{0x2C,4},Field{0x30,2},Field{0x32,2},
                   Field{0x34,1},Field{0x35,1},Field{0x90,2}}) {
        send(chip,{2,3,4,f.offset,9,f.width,128});
        send(chip,poll,Error::Rights);
    }
    check(chip.clockWrites == (map.part == 0x9252 ? 0u : 7u), "only legal writes");
}

void pinRights(Map map) {
    ChipModel chip(map);
    chip.core[0xE04] |= 2; // SPI with MII
    const Bytes poll{3,3,4,0,0,0,Byte(map.part == 0x9252 ? 0 : 255)};
    send(chip,{2,3,0,0x55,0xA5,0,0});
    send(chip,{2,3,4,0x10,15,2,128});
    check(send(chip,poll).coreWrite && chip.core[0xF10] == 0x55 &&
          chip.core[0xF11] == 0xA5, "PDI GPO latch remains writable without pads");
    send(chip,{2,3,4,0,15,Byte(map.part == 0x9254 ? 4 : 2),128});
    send(chip,poll,Error::Rights);
    send(chip,{2,3,4,0x18,15,2,128});
    send(chip,poll,Error::Rights);
    if (map.part == 0x9252) {
        send(chip,{2,3,4,0x39,1,1,192});
        send(chip,poll,Error::Rights);
        send(chip,{2,3,4,0x39,1,1,128});
        send(chip,poll,Error::Rights);
    }
    check(!chip.core[0xF00] && !chip.core[0xF18] && !chip.core[0x139], "denied writes leave data intact");
}

void commands(Map map) {
    ChipModel chip(map);
    const Byte end = map.part == 0x9252 ? 0 : 255;
    const Bytes cmd{3, 3, 4, 0, 0, 0, end}, data{3, 3, 0, 0, 0, 0, end};
    check(send(chip, cmd).miso.back() == 0, "initial idle");
    chip.changedManagers = 3;
    chip.core[0x220] = 0x11;
    send(chip, {2,3,4,5,8,1,0xC0});
    check(!send(chip, cmd).acknowledged && chip.changedManagers == 3, "SM status is passive");
    send(chip, {2,3,4,6,8,1,0xC0});
    check(!send(chip, cmd).acknowledged && chip.changedManagers == 2 &&
          chip.core[0x220] == 0x11, "first activation only");
    send(chip, {2,3,4,14,8,1,0xC0});
    check(send(chip, cmd).acknowledged == 0x10 && !chip.changedManagers &&
          chip.core[0x220] == 1, "last changed manager clears shared event");
    chip.core[0x220] = 0;
    chip.busyReads = 1;
    check(send(chip, readPdi).launched && chip.busy(), "launch once");
    send(chip, data, Error::Busy);
    send(chip, stage, Error::Busy);
    send(chip, writeRam, Error::Busy);
    check(send(chip, cmd).miso.back() == 0xC0 && send(chip, cmd).miso.back() == 0x40 &&
          send(chip, data).miso[3] == 0x80, "delayed PDI byte, high DATA ignored");
    chip.busyReads = 0;
    send(chip, {2, 3, 4, 0x10, 1, 2, 0xC0});
    check(send(chip, cmd).coreRead && send(chip, data).miso[3] == 1, "external EEPROM loaded");
    send(chip, {2, 3, 4, 0, 0, 4, 0xC0});
    const Byte rev = map.part == 0x9252 ? 2 : 3;
    check(send(chip, cmd).completed && send(chip, data).miso ==
          Bytes{0xDE, 0xDE, 0xDE, 0xC0, rev, 0, 0}, "four-byte core identity");
    send(chip, {2, 3, 4, 0x41, 1, 1, 0xC0});
    check(send(chip, cmd).coreRead && send(chip, data).miso[3] == 0, "ESC configuration");
    send(chip, {2, 3, 4, 0x50, 1, 1, 0xC0});
    if (map.part == 0x9252) send(chip, cmd, Error::Rights);
    else check(send(chip, cmd).coreRead && send(chip, data).miso[3] == 0, "SPI configuration");
    send(chip, {2, 3, 4, 0, 0xE, 2, 0xC0});
    check(send(chip, cmd).coreRead && send(chip, data).miso ==
          Bytes{0xDE, 0xDE, 0xDE, 0x78, 0x56, 0xDE, 0xDE}, "silicon revision pair");
    send(chip, {2, 3, 4, 4, 0xE, 2, 0xC0});
    check(send(chip, cmd).coreRead &&
          send(chip, data).miso[3] == (map.part == 0x9252 ? 0 : 0xC0), "external straps");
    send(chip, {2, 3, 4, 4, 0xE, 2, 0x80});
    send(chip, cmd, Error::Rights);
    const auto old = chip.core[0xF82];
    check(send(chip, stage).staged && send(chip, writeRam).launched &&
          chip.core[0xF82] == old && send(chip, cmd).coreWrite &&
          chip.core[0xF82] == 0x34 && chip.core[0xF83] == 0x12, "staged little-endian write");
    send(chip, {2, 3, 4, 0x40, 1, 1, 0x80});
    send(chip, cmd, Error::Rights);
    check(chip.core[0x140] == 0x80, "PDI cannot overwrite loaded selection");
    for (const Bytes& invalid : {Bytes{2, 3, 4, 0, 0, 0, 0xC0}, Bytes{2, 3, 4, 4, 0, 3, 0xC0},
                                Bytes{2, 3, 4, 1, 0, 2, 0xC0}, Bytes{2, 3, 4, 2, 0, 4, 0xC0},
                                Bytes{2, 3, 4, 0, 0, 5, 0xC0}, Bytes{2, 3, 4, 0, 0, 9, 0xC0}})
        check(!send(chip, invalid, Error::Command).launched && !chip.busy(), "bad command cannot launch");
    send(chip, {2, 3, 4, 0, 0x10, 1, 0xC0}, Error::Unsupported);

    chip.core[0x220] = 0x41;
    send(chip, readControl);
    chip.fault(chip.log.size() + 1).loseAfter = 0;
    const auto& lost = send(chip, cmd, Error::None, 7, 0);
    check(lost.completed && lost.acknowledged == 1 && !lost.reported.received &&
          chip.core[0x220] == 0x40, "either AL byte consumes only its cause despite lost poll");
    send(chip, {2, 3, 4, 0x40, 4, 2, 0xC0});
    check(send(chip, cmd).acknowledged == 0x40 && !chip.core[0x220], "watchdog acknowledgement");
}

void interruptions() {
    for (std::size_t k = 0; k <= 7; ++k) {
        ChipModel chip(compat52);
        auto& f = chip.fault(1);
        f.stopAfter = f.releaseAfter = f.lateAfter = k;
        const auto& s = send(chip, readPdi, k == 7 ? Error::None : Error::Short, k);
        check(s.clocked == k && s.reported.received == k && s.reported.cleanupError == -6 &&
              chip.bus.nowUs == s.deadline && s.launched == (k == 7), "early CS, deadline and release");

        ChipModel reset(compat53);
        reset.fault(1).resetAfter = k;
        const auto& r = send(reset, readPdi, k == 7 ? Error::None : Error::Short, k);
        check(r.reset && r.launched == (k == 7) && reset.generation == 5 &&
              !reset.busy() && reset.waitingForRise, "reset before or after acceptance");

        ChipModel stuck(compat54);
        stuck.fault(1).stickAfter = stuck.fault(1).loseAfter = k;
        const auto& l = send(stuck, readPdi, Error::None, 7, k);
        check(l.launched && l.reported.received == k && l.reported.sent == 7 &&
              send(stuck, {3, 3, 4, 0, 0, 0, 255}).miso.back() == 0xC0 && stuck.busy(),
              "lost prefix independent of a stuck engine");
    }

    ChipModel chip(compat52);
    chip.asleep = true;
    chip.fault(1).refuse = true;
    check(send(chip, stage, Error::Refused).reported.clocks == lan925x::ClockActivity::NotStarted &&
          chip.asleep && !chip.bus.sessions, "pre-CS refusal cannot wake");
    check(send(chip, {3, 0, 0x64, 0, 0, 0, 0}).wake && !chip.asleep, "ignored wake cycle");
    send(chip, stage);
    chip.fault(4).report = lan925x::SpiTransfer{0, 0, -5, -6};
    const auto& lost = send(chip, writeRam, Error::None, 7, 0, -5);
    Session completion;
    chip.advanceCsr(completion);
    check(!lost.reported.sent && !lost.reported.received && lost.launched &&
          completion.coreWrite && chip.core[0xF82] == 0x34 && chip.bus.sessions == 3,
          "device finishes accepted command without replay");
}

void pollFaults(Map map) {
    const Byte end = map.part == 0x9252 ? 0 : 255;
    const Bytes fast = map.part == 0x9252 ? Bytes{11, 3, 4, 0, 0, 0, 0, 0}
                                          : Bytes{11, 3, 4, 4, 0, 0, 0, 0, 0};
    for (const auto& poll : {Bytes{3, 3, 4, 0, 0, 0, end}, fast}) {
        for (std::size_t k = 0; k <= poll.size(); ++k) {
            ChipModel chip(map);
            chip.core[0x220] = 1;
            send(chip, readControl);
            chip.fault(2).stickAfter = k;
            const auto s = send(chip, poll);
            const bool completed = k > poll.size() - 4;
            check(s.completed == completed && chip.busy() != completed &&
                  s.miso.back() == (completed ? 0x40 : 0xC0) &&
                  s.acknowledged == (completed ? 1 : 0) && chip.core[0x220] == (completed ? 0 : 1),
                  "busy fault cannot undo a command completed at poll output start");
        }
    }
}

void directAccess(Map map) {
    ChipModel chip(map);
    // 0064h is an unassigned core location here. Only the upper map has BYTE_TEST.
    send(chip, {11,0x40,0x64,4,0,0,0,0,0}, Error::Rights);
    check(send(chip, {3,0x30,0x64,0,0,0,255}).miso ==
          Bytes{0xDE,0xDE,0xDE,0x21,0x43,0x65,0x87}, "upper BYTE_TEST");
    // On this map 0304h is a PDI read-only RX counter, not a command.
    send(chip, readPdi, Error::Rights);
    check(!chip.busy(), "no indirect command engine on direct map");
    check(send(chip, {3, 0x41, 0x40, 255}).miso.back() == 0x82, "direct PDI");
    send(chip, {2, 0x41, 0x40, 0x80}, Error::Rights);
    send(chip, {2, 0x4F, 0x82, 0x34, 0x12});
    check(send(chip, {11, 0x4F, 0x82, 2, 0, 0, 0, 0, 0}).miso ==
          Bytes{0xDE, 0xDE, 0xDE, 0xDE, 0xDE, 0xDE, 0xDE, 0x34, 0x12}, "padding excluded");
    chip.core[0x220] = 3;
    chip.fault(chip.log.size()+1).loseAfter = 3;
    const auto& s = send(chip, {3, 0x41, 0x20, 0, 255}, Error::None, 5, 3);
    check(s.acknowledged == 1 && s.reported.received == 3 && chip.core[0x220] == 2,
          "lost direct reply still consumes AL control");
    for (std::size_t k = 3; k <= 6; ++k) {
        chip.core[0x220] = 0x41;
        chip.fault(chip.log.size() + 1).stopAfter = k;
        const auto cut = send(chip, {11, 0x41, 0x20, 2, 0, 0, 0}, k == 6 ? Error::Length : Error::Short, k);
        check(cut.acknowledged == (k >= 4 ? 1 : 0) && chip.core[0x220] == (k >= 4 ? 0x40 : 0x41) &&
              (k != 6 || cut.miso.back() == 1), "FASTREAD fetch starts after length, before dummy");
    }
    chip.core[0x220] = 1;
    chip.fault(chip.log.size() + 1).stopAfter = 3;
    check(send(chip, {3, 0x41, 0x20, 255}, Error::Short, 3).acknowledged == 1,
          "READ fetch precedes first data byte");
    chip.core[0x220] = 1;
    check(send(chip, {3, 0x41, 0x20, 0}, Error::Si).acknowledged == 1,
          "bad SI cannot undo the AL read");
    const Bytes padded{11,0x50,3,2,0,0,0,0,0,0};
    for (std::size_t n : {5u,6u}) {
        chip.fault(chip.log.size()+1).stopAfter = n;
        const auto cut = send(chip, padded, n == 5 ? Error::Short : Error::Length, n);
        check(cut.directUnits == (n == 5 ? Bytes{1} : Bytes{1,1}),
              "first pad starts next fetch before valid data");
    }
}

void directWrites(Map map) {
    ChipModel chip(map);
    // BYTE buffering commits even when a subsequent address is unmapped.
    const Bytes status{2, 0x41, 0x34, 0xAB, 0xCD, 0xEF};
    for (std::size_t k = 3; k <= status.size(); ++k) {
        chip.core[0x134] = chip.core[0x135] = 0;
        chip.fault(chip.log.size() + 1).stopAfter = k;
        const auto disposition = k == 3 ? Error::Short : k == 6 ? Error::Rights : Error::None;
        const auto s = send(chip, status, disposition, k);
        check(s.clocked == k && s.coreWrite == (k >= 4) && s.coreBytesWritten == (k < 5 ? k - 3 : 2) &&
              chip.core[0x134] == (k >= 4 ? 0xAB : 0) &&
              chip.core[0x135] == (k >= 5 ? 0xCD : 0) && !chip.core[0x136],
              "earlier status bytes survive a rejected suffix");
    }
    const Bytes repeat{2, 0x0F, 0x82, 0xAA, 0xBB};
    const auto neighbor = chip.core[0xF83];
    chip.fault(chip.log.size() + 1).loseAfter = 0;
    const auto lost = send(chip, repeat, Error::None, 5, 0);
    check(lost.coreBytesWritten == 2 && !lost.reported.received && chip.core[0xF82] == 0xBB &&
          chip.core[0xF83] == neighbor, "constant address writes both bytes to the same location");
    chip.fault(chip.log.size()+1).stopAfter = 6;
    const auto cut = send(chip, {2,0xD0,3,1,2,4,8}, Error::None, 6);
    check(cut.directUnits == Bytes{1,2} && cut.coreBytesWritten == 3 &&
          chip.ram[3] == 1 && chip.ram[4] == 2 && chip.ram[5] == 4,
          "early release commits a partial final write");
    const auto reverse = send(chip, {3,0x90,5,0,0,255});
    check(reverse.miso == Bytes{0xDE,0xDE,0xDE,4,2,1}, "descending READ refetches each byte");
    chip.ram[4] = 0;
    chip.fault(chip.log.size()+1).releaseAfter = 5;
    const auto held = send(chip, {2,0xD0,3,7,9});
    check(held.reported.cleanupError && !held.released && held.directUnits == Bytes{1} &&
          chip.ram[3] == 7 && chip.ram[4] == 0, "tail buffered while CS remains low");
    chip.release();
    check(chip.ram[4] == 9 && chip.log.back().directUnits == Bytes{1,1},
          "restoring CS flushes the tail");
    chip.ram[4] = 0;
    chip.release();
    check(chip.ram[4] == 0, "already flushed tail cannot repeat");

    chip.fault(chip.log.size()+1).releaseAfter = 5;
    const auto pending = send(chip, {2,0xD0,4,0xAA,0xBB});
    check(pending.reported.cleanupError && !pending.released && pending.directUnits.empty() &&
          !pending.coreBytesWritten, "partial DWORD waits for CS rise");
    chip.reset();
    const auto afterReset = chip.ram;
    check(chip.bus.selected == &chip, "reset leaves CS asserted");
    chip.release();
    check(!chip.bus.selected && chip.ram == afterReset && chip.log.back().directUnits.empty() &&
          !chip.log.back().coreBytesWritten, "release after reset discards the old partial DWORD");
}

void systemWrites(Map map, Byte high, bool direct) {
    // Use INT_EN as an opaque hook to count complete DWORD writes.
    const Bytes frame{2, high, 0x5C, 1, 2, 3, 4};
    for (std::size_t k = 3; k <= frame.size(); ++k) {
        ChipModel chip(map);
        unsigned writes{};
        chip.hooks.system = [&](std::uint16_t address, std::size_t width, bool write, Word& word) {
            if (address != (direct ? 0x305C : 0x5C) || width != 4 || !write) return false;
            ++writes;
            return word == 0x04030201;
        };
        chip.fault(1).stopAfter = k;
        const auto s = send(chip, frame, k == 7 ? Error::None : Error::Short, k);
        const bool uncertain = direct && k > 3 && k < 7;
        check(s.released && s.systemWriteUncertain == uncertain && writes == (k == 7 ? 1u : 0u),
              "only direct system writes risk corruption on a partial DWORD");
        if (!uncertain) continue;
        chip.fault(2).stopAfter = chip.fault(2).releaseAfter = k;
        const auto held = send(chip, frame, Error::Short, k);
        check(!held.released && held.reported.cleanupError && chip.bus.selected == &chip &&
              held.systemWriteUncertain, "partial DWORD still at risk on delayed CS rise");
        chip.release();
        check(!chip.bus.selected && chip.log.back().systemWriteUncertain && !writes,
              "restoring CS cannot establish the corrupted value");
    }
}

void resetControl(Map map) {
    const Byte end = map.part == 0x9252 ? 0 : 255;
    const Bytes ctl{3,1,0xF8,0,0,0,end}, signature{3,0,0x64,0,0,0,end};
    for (Byte bit : {Byte{2}, Byte{4}}) {
        ChipModel chip(map);
        chip.elapsed = 0;
        chip.phyNasrModified = {true,true};
        chip.core[0x134] = 9;
        send(chip, readPdi);
        const Bytes reset{2,1,0xF8,bit,0,0,0};
        send(chip, reset);
        chip.bus.advance(101);
        check(send(chip, ctl).miso[3] == bit, "PHY reset still held");
        send(chip, reset); // Writes to an asserted request are ignored.
        chip.bus.advance(1);
        check(send(chip, ctl).miso[3] == 0 && chip.phyNasrModified[0] == (bit != 2) &&
              chip.phyNasrModified[1] == (bit != 4) && chip.busy() && chip.core[0x134] == 9 &&
              chip.generation == 4 && !chip.drivingReset(), "PHY reset isolated and self-clearing");
    }

    for (Byte bit : {Byte{1}, Byte{0x40}}) {
        ChipModel chip(map);
        unsigned systemResets{};
        chip.hooks.reset = [&](bool) { ++systemResets; };
        chip.phyNasrModified = {true,true};
        chip.core[0x140] = 0;
        chip.setStrapInputs(2);
        send(chip, readPdi);
        const Bytes reset{2,1,0xF8,bit,0,0,0};
        chip.fault(2).stopAfter = 6;
        check(!send(chip, reset, Error::Short, 6).reset && chip.busy(), "partial RESET_CTL ignored");
        chip.fault(3).loseAfter = 0;
        check(send(chip, reset, Error::None, 7, 0).reset && !chip.busy() &&
              chip.core[0x140] == 0x80 && !(chip.core[0xE04] & 2) && !chip.drivingReset() &&
              chip.phyNasrModified[0] && chip.phyNasrModified[1] && chip.generation == 4 &&
              systemResets == (bit == 1 ? 1u : 0u), "EEPROM reload without strap or PHY reset");
        chip.readyLowReads = 1;
        const Bytes ready{3,0,0x74,0,0,0,end};
        check(send(chip, signature).miso == Bytes(7,0) && send(chip, signature).miso.back() == 0x87 &&
              send(chip, ctl).miso[3] == bit && !send(chip, ready).miso.back() &&
              send(chip, ready).miso.back() == 8 && !send(chip, ctl).miso[3],
              "host reinitialization and module reset release");
    }
}

void systemReset(Map map) {
    const bool first = map.part == 0x9252;
    ChipModel pins(map);
    for (Byte inputs : Bytes{0,0x40,0x80,0xFF}) {
        pins.setStrapInputs(inputs);
        pins.reset();
        const auto low = first ? (inputs & 0x3F) : inputs == 0xFF ? 0xFB : inputs | 4;
        check(pins.core[0xE04] == low && pins.core[7] == (inputs == 0xFF ? 63 : 31),
              "Product ID and port descriptor after RST#");
    }
    const Byte end = first ? 0 : 255;
    const Bytes cmd{3,3,4,0,0,0,end}, launch{2,3,4,0x41,0,1,0x80};
    const auto key = [&](ChipModel& chip, Byte byte) {
        send(chip, {2,3,0,byte,0,0,0});
        send(chip, launch);
        check(send(chip, cmd).coreWrite, "key completes before next byte");
    };
    ChipModel interrupted(map);
    key(interrupted, 0x52);
    send(interrupted, {2,3,4,0x41,0,1,0xC0});
    send(interrupted, cmd);
    check(send(interrupted, {3,3,0,0,0,0,end}).miso[3] == 1, "read prior reset progress");
    key(interrupted, 0x45);
    key(interrupted, 0x53);
    check(!interrupted.drivingReset() && !interrupted.core[0x41], "intervening core command breaks key");
    send(interrupted, {2,3,4,0x40,0,1,0x80});
    check(!send(interrupted, cmd, Error::Rights).coreWrite, "network reset is read-only");

    for (std::size_t cut = 0; cut < launch.size(); ++cut) {
        ChipModel stuck(map);
        key(stuck, 0x52);
        key(stuck, 0x45);
        send(stuck, {2,3,0,0x53,0,0,0});
        stuck.fault(8).stickAfter = cut;
        const auto last = send(stuck, launch);
        check(last.launched && !last.coreWrite && stuck.busy() && !stuck.drivingReset() &&
              stuck.core[0x41] == 2, "stuck before final launch prevents reset");
    }

    for (unsigned stop = 1; stop <= 3; ++stop) {
        ChipModel chip(map);
        chip.elapsed = 0;
        chip.phyNasrModified = {true,true};
        chip.core[0x140] = 0;
        chip.core[0xE05] = first ? 0 : 0x20;
        if (stop > 1) key(chip, 0x52);
        if (stop > 2) key(chip, 0x45);
        check(chip.core[0x41] == stop - 1, "consecutive key progress");
        const Byte keys[]{0x52,0x45,0x53};
        send(chip, {2,3,0,keys[stop - 1],0,0,0});
        chip.fault(chip.log.size() + 1).loseAfter = 0;
        const auto lost = send(chip, launch, Error::None, 7, 0);
        check(lost.launched && !lost.completed && chip.bus.sessions == 3 * stop - 1 &&
              lost.reset == (stop == 3), "lost launch with no completion poll");
        if (stop < 3) {
            Session accepted;
            chip.advanceCsr(accepted);
            check(accepted.coreWrite && chip.core[0x41] == stop && !chip.drivingReset(),
                  "lost intermediate launch can still advance");
            continue;
        }
        check(lost.coreWrite && !chip.busy() && chip.generation == 4 && chip.core[0x140] == 0x80 &&
              !chip.phyNasrModified[0] && !chip.phyNasrModified[1], "chip reset reaches both PHYs");
        const Bytes signature{3,0,0x64,0,0,0,end};
        chip.bus.advance(79'999);
        chip.setStrapInputs(first ? 0xC2 : 0x51C6);
        check(chip.drivingReset() && send(chip, signature).miso == Bytes(7,0), "RST# minimum hold");
        chip.bus.advance(1);
        chip.setStrapInputs(0);
        check(chip.core[0xE04] == (first ? 2 : 0xC2) && chip.core[0xE05] == (first ? 0 : 0x31) &&
              chip.core[7] == 63,
              "latch at reset release except for POR clocks");
        check(!chip.drivingReset() && send(chip, signature).miso == Bytes(7,0) &&
              send(chip, signature).miso.back() == 0x87, "post-reset CS rise before host recovery");
        for (Byte bit : Bytes{1,0x40}) {
            check(send(chip, {2,1,0xF8,bit,0,0,0}).reset && chip.core[7] == 63,
                  "module reset keeps three ports despite changed strap inputs");
            send(chip, signature); // First CS rise after reload.
            send(chip, {3,0,0x74,0,0,0,end});
        }
    }
}

void wakeEdges() {
    ChipModel chip(compat53);
    const Bytes signature{3, 0, 0x64, 0, 0, 0, 255};
    chip.asleep = true;
    chip.fault(1).stopAfter = 0;
    check(!send(chip, signature, Error::None, 0).wake && chip.asleep, "manual wake requires a clock");
    chip.fault(2).releaseAfter = 7;
    const auto wake = send(chip, signature);
    check(wake.wake && !wake.released && chip.waitingForRise, "wake still needs rising CS");
    send(chip, signature, Error::Refused);
    chip.release();
    check(!chip.waitingForRise && send(chip, signature).miso.back() == 0x87, "restored CS");
    chip.reset();
    chip.fault(5).stopAfter = 0;
    check(send(chip, signature, Error::None, 0).released && !chip.waitingForRise &&
          send(chip, signature).miso.back() == 0x87, "CS pulse after initialization");
}

void sharing() {
    Bus bus;
    ChipModel first(compat52, bus), second(direct54, bus);
    const Bytes read{3, 0x30, 0x64, 0, 0, 0, 255};
    first.hooks.selected = [&] {
        const auto port = second.port();
        Bytes rx(read.size());
        const auto op = port.exchange(port.context, read.data(), rx.data(), read.size(), 1000);
        check(op.clocks == lan925x::ClockActivity::NotStarted, "shared bus excludes nested CS");
    };
    send(first, readPdi);
    check(send(second, read).miso.back() == 0x87 && first.busy() && !second.busy() &&
          bus.sessions == 2 && bus.nowUs == 16, "shared clock, distinct chips");
    first.hooks.selected = {};
    first.fault(2).releaseAfter = 7;
    send(first, {3, 3, 4, 0, 0, 0, 0});
    send(second, read, Error::Refused);
    first.reset();
    check(bus.selected && second.generation == 4, "chip reset cannot repair bus release");
    second.release();
    check(bus.selected == &first, "other chip cannot release the bus");
    first.release();
    send(second, read);
}

void processRam(Map map) {
    ChipModel chip(map);
    const Byte end = map.part == 0x9252 ? 0 : 255;
    chip.ram[1] = 0xAA;
    send(chip,{2,3,8,1,16,64,0});
    chip.fault(2).loseAfter = 0;
    check(send(chip,{2,3,12,0,0,0,128},Error::None,7,0).coreRead &&
          chip.reader.coreBytes == 63 && !chip.reader.hostWords, "prefill up to the lane limit");
    check(send(chip,{3,3,8,0,0,0,end}).miso == Bytes{222,222,222,64,16,1,0},
          "advancing read fields");
    send(chip,{2,3,8,1,16,64,0},Error::Busy);
    chip.fault(5).stopAfter = 5;
    check(send(chip,{3,0,28,0,0,0,end},Error::Short,5).miso.back() == 0xAA &&
          chip.reader.hostWords == 1 && chip.reader.coreBytes == 64, "alias pop permits refill");
    send(chip,{2,3,16,3,16,2,0});
    send(chip,{2,3,20,0,0,0,128});
    send(chip,{2,0,60,0,0,0,91});
    check(chip.writer.coreBytes == 1 && chip.ram[3] == 91 && chip.ram[4] == 4,
          "one valid lane at the first push");
    send(chip,{2,3,20,0,0,0,64});
    check(!chip.writer.busy && chip.ram[3] == 91 && chip.reader.busy &&
          chip.reader.words.size() == 16, "directional abort preserves core effects");
    chip.reset();
    check(!chip.reader.busy && chip.reader.words.empty() && !chip.writer.remaining,
          "reset discards both commands");
}

void writeBurst(Map map) {
    const Bytes burst{2,0,32,0,0,0,91,92,93,94,95,96,0,0,0};
    for (std::size_t cut = 0; cut <= burst.size(); ++cut) {
        ChipModel chip(map);
        send(chip,{2,3,16,3,16,6,0});
        send(chip,{2,3,20,0,0,0,128});
        chip.fault(3).stopAfter = cut;
        const auto s = send(chip,burst,cut == 15 ? Error::None : Error::Short,cut);
        const auto valid = cut < 7 ? 0u : cut < 11 ? 1u : cut < 15 ? 5u : 6u;
        check(s.coreBytesWritten == valid && chip.writer.coreBytes == valid &&
              chip.writer.busy == (cut < 15) && s.completed == (cut == 15),
              "only whole FIFO words take effect");
        for (unsigned i = 2; i < 10; ++i)
            check(chip.ram[i] == (i >= 3 && i < 3+valid ? 88+i : 4), "unaligned burst guards");
    }
}

void clockLatches(Map map) {
    ChipModel chip(map);
    const Byte end = map.part == 0x9252 ? 0 : 255;
    const auto readByte = [&](Byte lo) {
        send(chip,{2,3,4,lo,9,1,0xC0});
        check(send(chip,{3,3,4,0,0,0,end}).coreRead, "clock latch read");
        return send(chip,{3,3,0,0,0,0,end}).miso[3];
    };
    chip.systemNs = 0xAABBCCDD11223344ULL;
    check(readByte(0x10) == 0x44, "low byte latches time");
    chip.systemNs = 0;
    check(readByte(0x17) == 0xAA && readByte(0x11) == 0x33 && chip.systemLatches == 1,
          "upper bytes hold without relatching");
    check(chip.activateManager(0,0xC1), "select buffer capture");
    using Event = ChipModel::BufferEvent;
    chip.bufferEvent(0,Event::EcatChange,0xAABBCC01);
    chip.bufferEvent(0,Event::PdiStart,0xDDEEFF02);
    chip.bufferEvent(0,Event::PdiChange,0x11223303);
    check(readByte(0xF0) == 1 && readByte(0xF8) == 2 && readByte(0xFC) == 3, "buffer low bytes");
    chip.bufferEvent(0,Event::EcatChange,0);
    chip.bufferEvent(0,Event::PdiStart,0);
    chip.bufferEvent(0,Event::PdiChange,0);
    check(readByte(0xF3) == 0xAA && readByte(0xFB) == 0xDD && readByte(0xFF) == 0x11,
          "each buffer retains its own upper bytes");

    chip.core[0x9A8] = chip.core[0x9A9] = 3;
    chip.core[0x980] = 0x20;
    chip.latchLevel(0,true,9);
    chip.latchLevel(1,true,0xCC11223344556677ULL);
    check(readByte(0xB0) == 9 && readByte(0xAE) == 5 && chip.core[0x210] == 1,
          "PDI reads cannot consume ECAT events");
    check(readByte(0xC0) == 0x77 && readByte(0xAF) == 4 && chip.core[0x220] == 0x10,
          "first byte releases the assigned unit and preserves Activate");
    chip.latchLevel(1,false,10);
    chip.latchLevel(1,true,11);
    check(readByte(0xC7) == 0xCC && readByte(0xC1) == 0x66 && readByte(0xAF) == 7 &&
          chip.core[0x220] == 0x12, "upper bytes hold and cannot consume another event");
    for (Byte low : {Byte(0xA8),Byte(0xA9),Byte(0xAE),Byte(0xAF),Byte(0xB0),Byte(0xC8)}) {
        send(chip,{2,3,0,Byte(low == 0xA9 ? 4 : 0),0,0,0});
        send(chip,{2,3,4,low,9,1,128});
        send(chip,{3,3,4,0,0,0,end},Error::Rights);
    }
    check(readByte(0xA8) == 3 && readByte(0xA9) == 3 && readByte(0xAF) == 7,
          "ownership, reserved bits and read-only fields");
}

void activationEvents(Map map) {
    ChipModel chip(map);
    check(chip.activateManager(0,1) && chip.activateManager(2,1),"two activation changes");
    const Bytes poll{3,3,4,0,0,0,Byte(map.part == 0x9252 ? 0 : 255)};
    for (Byte low : Bytes{6,6,22}) {
        const auto before = chip.changedManagers;
        send(chip,{2,3,4,low,8,1,192});
        const auto& s = send(chip,poll);
        check(s.activationCleared == (before == 5 ? 1 : low == 6 ? 0 : 4) &&
              s.acknowledged == (low == 6 ? 0 : 16),"last changed manager clears shared event");
    }
}

void diagnosticRights(Map map) {
    ChipModel chip(map);
    const bool first = map.part == 0x9252;
    const Bytes poll{3,3,4,0,0,0,Byte(first ? 0 : 255)};
    for (unsigned i = 0; i < 256; ++i) chip.pdiError(0x10);
    chip.pdiError(0x38);
    check(chip.core[0x30D] == 255 && chip.core[0x30E] == (first ? 0 : 0x38),
          "saturated count and latest conditions");
    const auto before = chip.core;
    send(chip,{2,3,4,14,3,1,192});
    send(chip,poll,first ? Error::Rights : Error::None);
    for (unsigned a : {8u,0x300u,0x308u,0x30Cu,0x30Du,0x30Eu,0x310u,0xE00u,0xE04u,0xE08u}) {
        const Byte width = a >= 0xE00 ? 4 : a == 8 || a == 0x300 ? 2 : 1;
        send(chip,{2,3,0,1,2,3,4});
        send(chip,{2,3,4,Byte(a),Byte(a >> 8),width,128});
        send(chip,poll,Error::Rights);
    }
    check(chip.core == before,"diagnostic writes denied");
    chip.networkClearPdiErrors();
    check(!chip.core[0x30D] && !chip.core[0x30E],"network clear also clears code");
}

void eepromRights(Map map) {
    ChipModel chip(map);
    const Byte end = map.part == 0x9252 ? 0 : 255;
    auto write = [&](Byte low, Byte width, Byte data, Error expected = Error::Rights) {
        send(chip,{2,3,0,data,0,0,0});
        send(chip,{2,3,4,low,5,width,128});
        send(chip,{3,3,4,0,0,0,end},expected);
    };
    write(0,1,1);
    write(1,1,1);
    write(4,4,3);
    chip.core[0x500] = 3;
    write(1,1,1);
    chip.core[0x500] = 1;
    write(1,1,1,Error::None);
    write(8,4,9); // Only the low word is writable.
    write(10,2,9);
    write(12,2,9);
    auto command = [&](Byte high, Error expected) {
        send(chip,{2,3,0,0,high,0,0});
        send(chip,{2,3,4,2,5,2,128});
        send(chip,{3,3,4,0,0,0,end},expected);
    };
    command(3,Error::Rights);
    check(!chip.eepromReloads && !chip.eepromWrites,"011 is reserved");
    command(2,Error::None);
    check(chip.core[0x503] == 64 && !chip.eepromWrites && !(chip.core[0x502] & 1),
          "PDI cannot grant itself write enable");
    command(0,Error::None);
    check(chip.core[0x503] == 0,"000 clears the command errors");
    chip.eeprom.resize(128);
    chip.core[0x502] |= 1;
    chip.storeUs = 5000;
    write(8,2,17,Error::None);
    command(2,Error::None);
    chip.finishEeprom();
    write(8,2,0,Error::None);
    command(1,Error::None);
    chip.finishEeprom();
    check(chip.core[0x503] == 32 && !chip.core[0x508],"no read data while storing");
    command(2,Error::None);
    check(chip.eepromWrites == 1,"pending acknowledge error blocks a new command");
    command(0,Error::None);
    command(2,Error::None);
    chip.finishEeprom();
    check(chip.core[0x503] == 32 && chip.eepromWrites == 2,"no write while storing");
    chip.bus.advance(5000);
    command(0,Error::None);
    command(1,Error::None);
    chip.finishEeprom();
    check(!chip.core[0x503] && chip.core[0x508] == 17,"only the first word was stored");
    chip.core[0x508] = 0;
    chip.core[0x500] = 0;
    write(1,1,0);
    // Either owner bit grants address access in the silicon notes.
    write(4,4,3,Error::None);
    chip.core[0x503] = 0x81;
    write(4,4,7);
    write(8,4,9);
    write(8,2,9);
    check(chip.core[0x501] == 1 && chip.core[0x504] == 3 && !chip.core[0x508],
          "network-only assignment, forced access, claim and busy protection");
}

void writeMi(ChipModel& chip, Byte low, Byte width, unsigned data, Error expected = Error::None) {
    const Byte end = chip.map.part == 0x9252 ? 0 : 255;
    send(chip,{2,3,0,Byte(data),Byte(data>>8),0,0});
    send(chip,{2,3,4,low,5,width,128});
    send(chip,{3,3,4,0,0,0,end},expected);
}

void powerStates(Map map) {
    IrqModel chip(map);
    const Byte end = map.part == 0x9252 ? 0 : 255;
    const Bytes signature{3,0,0x64,0,0,0,end}, pm{3,0,0x84,0,0,0,end};
    auto select = [&](Byte high, Error expected = Error::None) {
        send(chip,{2,0,0x84,0,0xC0,0,high},expected);
    };
    chip.power = 0x30000;
    chip.ram[3] = 77;
    chip.core[0xF84] = 68;
    chip.phys[0][30] = 0x82;
    const Bytes gate{2,0,0x84,0,0xC0,32,0};
    send(chip,gate);
    check(send(chip,pm).miso[5] == 3,"one ECAT_DIS write leaves clocks running");
    select(0);
    send(chip,gate);
    check(!(chip.power & 0x200000),"zero resets disable count");
    send(chip,gate);
    check(send(chip,pm).miso[5] == 35,"second disable stops core");
    send(chip,{3,3,4,0,0,0,end},Error::NotReady);
    select(0);
    check(chip.core[0xF84] == 68,"clock enable does not reset core");
    select(0x80,Error::Rights);
    select(0x30);
    check(!chip.asleep && chip.power == 0x3C000,"changed mode cannot enter sleep");
    select(0x60);
    select(0x70,Error::Command);
    writeMi(chip,0x17,1,1);
    auto basic = [&](unsigned target, unsigned value) {
        writeMi(chip,0x12,1,target);
        writeMi(chip,0x13,1,0);
        writeMi(chip,0x14,2,value);
        writeMi(chip,0x10,2,0x200);
        chip.finishMi();
    };
    basic(0,0x3900);
    select(0x70,Error::Command);
    basic(1,0x3900);
    writeMi(chip,0x17,1,0);
    for (Byte mode : Bytes{0x28,0x48,0x60}) {
        chip.latched = 0;
        select(mode);
        check(!chip.asleep,"selection never sleeps");
        chip.writer.busy = true;
        select(Byte(mode+16),Error::Command);
        chip.writer.busy = false;
        select(Byte(mode+16));
        check(chip.asleep && chip.clockOutputStopped() == (mode == 0x60 && end != 0),
              "only D3 stops a fitted CLK_25");
        chip.wakeDelay = 2;
        chip.wakeEvent();
        check(chip.asleep == (mode == 0x60),"automatic wake only for D1/D2");
        const auto first = send(chip,signature);
        check(first.wake == (mode == 0x60) && first.miso == Bytes(7,0) &&
              send(chip,signature).miso.back() == 0x87,"ignored cycle then signature");
        send(chip,{3,0,0x50,0,0,0,end},Error::NotReady);
        select(0,Error::NotReady);
        check(!send(chip,{3,0,0x74,0,0,0,end}).miso.back() &&
              send(chip,{3,1,0xF8,0,0,0,end}).miso[3] == 0 &&
              send(chip,pm).miso[6] == mode+16 && send(chip,pm).miso[3] == 1 &&
              chip.power == (mode == 0x60 ? 0x3C000u : 0x0803C000u) && (chip.latched & (1u<<30)),
              "READY edge, mode and sleep clear, wake and events retained");
        check(chip.ram[3] == 77 && chip.core[0xF84] == 68 && chip.phys[1][0] == 0x3900 &&
              chip.phys[0][30] == 0x82,"retention through sleep");
    }
    writeMi(chip,0x17,1,1);
    basic(0,0x3100);
    basic(0,0x3100);
    check(chip.powerDownResets[0] == 1 && !chip.powerDownResets[1] &&
          chip.phys[0][30] == 0x82 && chip.phys[1][0] == 0x3900,"only exiting PHY resets");
    writeMi(chip,0x17,1,0);
    select(0x20);
    select(0x30);
    chip.spiWake = false;
    chip.wakeEvent();
    check(!send(chip,signature).wake && chip.asleep,"manual-only mode and SPI conflict");
    chip.reset();
    check(!chip.asleep && !chip.power && !chip.disableArmed,"external reset to D0");
}

void miRights(Map map) {
    ChipModel chip(map);
    for (unsigned address : {0u,1u})
        check(chip.phys[address][17] == 2 && chip.phys[address][29] == 0x80 &&
              !chip.phys[address][30],"power-up ENERGYON and INT7 precede mask programming");
    auto write = [&](Byte low, Byte width, unsigned data, Error expected = Error::Rights) {
        writeMi(chip,low,width,data,expected);
    };
    chip.core[0x518] = 0x3F;
    chip.core[0x519] = 0x29;
    write(0x18,1,0);
    write(0x16,1,1);
    write(0x12,1,1);
    write(0x10,2,0x100);
    chip.core[0x516] = 1;
    write(0x17,1,1);
    chip.core[0x516] = 0;
    chip.core[0x517] = 2;
    write(0x17,1,1);
    chip.core[0x517] = 0;
    write(0x17,1,3);
    write(0x17,1,1,Error::None);
    write(0x18,2,0);
    write(0x1A,1,0);
    check(chip.core[0x518] == 0x3F && chip.core[0x519] == 0x29,"unowned or invalid clear");
    write(0x19,1,0x08,Error::None);
    check(chip.core[0x518] == 0x17 && chip.core[0x519] == 1,"one byte clears both latches bank-wide");
    write(0x12,1,32);
    write(0x12,2,1);
    write(0x10,2,0x300);
    write(0x10,2,0x100,Error::None);
    write(0x12,1,1);
    write(0x14,2,0x1234);
    write(0x10,2,0x200);
    check(chip.miReads == 1 && !chip.miWrites && chip.core[0x511] == 0x81 &&
          !chip.core[0x512] && !chip.core[0x514],"MI assignment, widths and busy protection");
    chip.finishMi();
    auto put = [&](Byte reg, unsigned data, bool valid) {
        write(0x13,1,reg,Error::None);
        write(0x14,2,data,Error::None);
        write(0x10,2,0x200,Error::None);
        chip.finishMi();
        check(chip.core[0x511] == (valid ? 0 : 32),"raw PHY command rights");
    };
    put(13,0x8003,false);
    put(13,7,true);
    put(14,60,true);
    put(13,0x4007,true);
    put(14,2,false);
    put(16,0x8000,false);
    put(16,5,map.part != 0x9252);
    put(14,2,map.part != 0x9252);
    put(14,3,false);
    put(13,3,true);
    put(14,20,true);
    put(13,0x4003,true);
    put(14,2,false);
    check(chip.extended[0].advertisement == (map.part == 0x9252 ? 0 : 2) &&
          chip.phys[0][14] == 20,"model enforces EEE and fixed index");
}

void signalQuality(Map map) {
    ChipModel chip(map);
    chip.testWriteRegister = 21; // Synthetic fixture only, independent of MMD 30.21.
    writeMi(chip,0x17,1,1);
    auto transfer = [&](Byte reg, std::optional<unsigned> data, bool valid = true) {
        writeMi(chip,0x13,1,reg);
        if (data) writeMi(chip,0x14,2,*data);
        writeMi(chip,0x10,2,data ? 0x200 : 0x100);
        chip.finishMi();
        check(chip.core[0x511] == (valid ? 0 : 32),"signal quality command rights");
        return unsigned(chip.core[0x514]) | (unsigned(chip.core[0x515]) << 8);
    };
    auto dcq = [&](unsigned index, std::optional<unsigned> value = {}, bool valid = true) {
        transfer(13,30);
        transfer(14,index);
        transfer(13,0x401E);
        return transfer(14,value,valid);
    };
    auto& a = chip.extended[0].dcq;
    auto& b = chip.extended[1].dcq;
    if (map.part == 0x9252) {
        transfer(20,0x400,false);
        dcq(22,{},false);
        dcq(21,0x8000,false);
        check(!a.step && !a.captures,"no LAN9252 signal quality");
        return;
    }

    for (unsigned address : {0u,1u}) {
        auto& state = chip.extended[address].dcq;
        writeMi(chip,0x12,1,address);
        transfer(20,0x400);
        transfer(20,0x400,false);
        transfer(20,0);
        check(!state.testMode(),"test mode requires the second rising edge");
        transfer(20,0x400);
        transfer(20,0x4401,false);
        check(state.testMode() && !state.prepared(),"test mode precedes test bus mapping");
        transfer(21,0x7200);
        transfer(20,0x4401);
        check(state.prepared(),"ordered test bus sequence");
        if (!address) {
            chip.signalSample(0,5,4,3);
            check(!a.fresh,"both PHYs required");
        }
    }
    writeMi(chip,0x12,1,0);
    for (unsigned i = 16; i <= 20; ++i) dcq(i,0x400,false);
    dcq(21,0x8001,false);
    dcq(23,512,false);
    check(dcq(22) == 0x146E && !a.captures,"enabled after reset, reserved bits refused");
    for (unsigned i = 0; i < 7; ++i) {
        dcq(23+i,70-10*i);
        check(dcq(23+i) == 70-10*i,"programmed threshold");
    }
    dcq(22,0xAB25);
    chip.signalSample(0,0x1234,11,63);
    check(dcq(22) == 0xAB25 && a.activeConfig == 0x146E && a.sqi == 7 &&
          dcq(16) == 0 && !a.captures,"no enable edge or capture from writing configuration");
    dcq(22,0xAB45);
    chip.signalSample(0,1,1,1);
    check(a.mse == 11,"disabled logic ignores stimulus");
    dcq(22,0xAB65);
    check(a.activeConfig == 0xAB65 && b.activeConfig == 0x146E && dcq(21) == 0,
          "enable edge latches selected PHY settings");
    chip.signalSample(0,0,511,63);
    chip.signalSample(0,0x4567,11,2);
    dcq(21,0x8000);
    check(dcq(21) == 0 && a.captures == 1 && dcq(16) == 0x4567 && dcq(17) == 11 &&
          dcq(18) == 511 && dcq(19) == 12 && dcq(20) == 0x3F02,"frozen current and worst fields");
    chip.signalSample(0,0,20,7);
    check(dcq(17) == 11 && dcq(18) == 511 && dcq(19) == 12 && dcq(20) == 0x3F02,
          "reads leave the next interval intact");
    chip.signalSample(0,0,10,3);
    dcq(21,0x8000);
    check(dcq(17) == 10 && dcq(18) == 20 && dcq(19) == 0xCE && dcq(20) == 0x703,
          "capture restarts worst values and threshold equality counts");
    chip.signalSample(0,0,500,60);
    dcq(21,0x8000);
    chip.signalSample(0,0,1,0);
    dcq(21,0x8000);
    check(dcq(18) == 1 && dcq(19) == 0xEE && dcq(20) == 0,
          "unread capture still starts a fresh interval");
    writeMi(chip,0x12,1,1);
    for (Byte raw : {Byte{64},Byte{254},Byte{255}}) {
        chip.signalSample(1,0,0x201,raw);
        dcq(21,0x8000);
        check(dcq(17) == 0x201 && dcq(18) == 0x201 && dcq(20) == 257u*raw,
              "preserve invalid and not-ready raw codes");
    }
    dcq(22,0x14EE);
    chip.signalSample(1,0,1,1);
    check(dcq(22) == 0x14EE && !b.fresh,"SQI reset stays asserted");
    send(chip,{2,1,0xF8,2,0,0,0});
    chip.bus.advance(102);
    send(chip,{3,1,0xF8,0,0,0,255});
    check(!a.step && !a.captures && a.config == 0x146E && b.prepared() && b.captures == 3,
          "assumed test exit on selected PHY reset only");
}

void extensions() {
    ChipModel chip(compat52);
    unsigned reads{};
    chip.hooks.system = [&](std::uint16_t address, std::size_t width, bool write, Word& word) {
        if (address != 0x5C || width != 4 || write) return false;
        ++reads;
        word = 0xAABBCCDD;
        return true;
    };
    chip.hooks.core = [](std::uint16_t address, std::size_t width, bool write, Word& word) {
        // A synthetic extension outside the modeled clock registers.
        if (address != 0xD00 || width != 4 || write) return false;
        word = 0x11223344;
        return true;
    };
    chip.hooks.reset = [&](bool) { reads = 0; };
    chip.fault(1).stopAfter = 4;
    check(send(chip, {3, 0, 0x5C, 0, 0, 0, 0}, Error::Short, 4).miso.back() == 0xDD && reads == 1,
          "system hook consumes once when output starts");
    send(chip, {2, 3, 4, 0, 0x0D, 4, 0xC0});
    check(send(chip, {3, 3, 4, 0, 0, 0, 0}).coreRead &&
          send(chip, {3, 3, 0, 0, 0, 0, 0}).miso ==
          Bytes{0xDE, 0xDE, 0xDE, 0x44, 0x33, 0x22, 0x11}, "core hook via CSR");
    chip.reset();
    check(!reads, "reset reaches extensions");
}

} // namespace

int main() {
    framing();
    for (auto map : {compat52, compat53, compat54}) {
        commands(map);
        activationEvents(map);
        diagnosticRights(map);
        eepromRights(map);
        miRights(map);
        powerStates(map);
        signalQuality(map);
        syncRights(map);
        clockRights(map);
        pinRights(map);
        clockLatches(map);
        processRam(map);
        writeBurst(map);
        resetControl(map);
        systemReset(map);
        pollFaults(map);
        systemWrites(map, 0, false);
    }
    for (auto map : {direct53, direct54}) {
        directAccess(map);
        directWrites(map);
        systemWrites(map, 0x30, true);
    }
    interruptions();
    wakeEdges();
    sharing();
    extensions();
    return failures ? 1 : 0;
}
