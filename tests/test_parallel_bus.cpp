#include <LAN925x/ParallelBus.h>

#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS

#include <cstdio>

namespace {
using namespace lan925x;
using Address = ParallelAddressPin;
using Direction = ParallelDirection;
using Status = ParallelStatus;
using Target = ParallelTarget;

unsigned failures{};
void check(bool pass, const char* message, unsigned pdi = 0) {
    if (!pass) {
        std::fprintf(stderr, "PDI %02X: %s\n", pdi, message);
        ++failures;
    }
}

ParallelProfile profile(Device part, unsigned pdi) {
    ParallelProfile p;
    p.device = part;
    p.pdi = static_cast<std::uint8_t>(pdi);
    p.dataBits = (pdi & 1u) ? 16 : 8;
    p.addressing = static_cast<ParallelAddressing>((pdi & 7u) / 2);
    return p;
}

// Independently drawn from the addressing figures and pin tables in each
// HBI chapter. Each row describes the highest DWORD in the selected map.
// The first and last data cycles show the live or latched pin values.
struct Wire {
    unsigned pdi;
    unsigned address;
    unsigned first;
    unsigned last;
    int high; // -1 when there is no ALEHI strobe.
    unsigned firstData;
    unsigned lastData;
};
constexpr Wire compatible[] = {
    {0x88, 0x03FC, 0x07FC, 0x07FF, -1, 0x87, 0x21},
    {0x89, 0x03FC, 0x03FE, 0x03FF, -1, 0x6587, 0x2143},
    {0x8A, 0x03FC, 0x00FC, 0x00FF,  7, 0x87, 0x21},
    {0x8B, 0x03FC, 0x00FE, 0x00FF,  3, 0x6587, 0x2143},
    {0x8C, 0x03FC, 0x0014, 0x0017, -1, 0x87, 0x21},
    {0x8D, 0x03FC, 0x0014, 0x0016, -1, 0x6587, 0x2143},
    {0x8E, 0x03FC, 0x03FC, 0x03FF, -1, 0x87, 0x21},
    {0x8F, 0x03FC, 0x03FC, 0x03FE, -1, 0x6587, 0x2143},
};
constexpr Wire direct[] = {
    {0x90, 0x3FFC, 0x7FFC, 0x7FFF, -1, 0x87, 0x21},
    {0x91, 0x3FFC, 0x3FFE, 0x3FFF, -1, 0x6587, 0x2143},
    {0x92, 0x3FFC, 0x00FC, 0x00FF, 127, 0x87, 0x21},
    {0x93, 0x3FFC, 0x00FE, 0x00FF,  63, 0x6587, 0x2143},
    {0x94, 0x3FFC, 0x0014, 0x0017, -1, 0x87, 0x21},
    {0x95, 0x3FFC, 0x0014, 0x0016, -1, 0x6587, 0x2143},
    {0x96, 0x3FFC, 0x3FFC, 0x3FFF, -1, 0x87, 0x21},
    {0x97, 0x3FFC, 0x3FFC, 0x3FFE, -1, 0x6587, 0x2143},
};

void trace(Device part, const Wire& wire, bool supported, unsigned writeSetup) {
    const unsigned pdi = wire.pdi;
    auto p = profile(part, pdi);
    const bool mux = pdi == 0x88 || pdi == 0x89 || pdi == 0x8A || pdi == 0x8B ||
                     pdi == 0x90 || pdi == 0x91 || pdi == 0x92 || pdi == 0x93;
    const bool indexed = pdi == 0x8C || pdi == 0x8D || pdi == 0x94 || pdi == 0x95;
    const auto count = static_cast<std::uint8_t>((pdi & 1u) ? 2 : 4);
    p.order = ParallelOrder::Big;
    p.selectHigh = p.writeHigh = true;
    p.qualifyAle = p.aleHigh = mux;
    ParallelAccess a;
    a.address = static_cast<std::uint16_t>(wire.address);
    a.value = 0x87654321;
    a.pair = indexed ? 2 : 0;
    a.unitCount = count;
    for (auto style : {ParallelStrobes::ReadWrite, ParallelStrobes::DirectionEnable}) {
        p.strobes = style;
        for (auto direction : {Direction::Read, Direction::Write}) {
            a.direction = direction;
            const auto plan = planParallel(p, a, {true, 13, false});
            if (!supported) {
                check(plan.status == Status::InvalidProfile && !plan.count, "unsupported part", pdi);
                continue;
            }
            const unsigned data = indexed ? count : 0u;
            const unsigned muxMask = pdi >= 0x90 ? (count == 2 ? 0x3FFFu : 0x7FFFu) :
                                                  (count == 2 ? 0x07FFu : 0x0FFFu);
            const unsigned liveMask = indexed ? (count == 2 ? 0x1Eu : 0x1Fu) :
                                                (count == 2 ? 0xFFFEu : 0xFFFFu);
            check(plan.status == Status::Ready && plan.count == data + count &&
                  plan.postedWritePending == (pdi >= 0x90 && direction == Direction::Write),
                  "cycle count and trailing write", pdi);
            for (unsigned i = 0; i < count; ++i) {
                const auto& c = plan.cycles[data + i];
                const unsigned step = count == 2 && !mux ? 2u : 1u;
                check(c.addressCount == (wire.high < 0 ? 1 : 2), "address phase count", pdi);
                if (wire.high >= 0)
                    check(c.address[0].pin == Address::AleHigh &&
                          c.address[0].mask == (muxMask >> 8) &&
                          c.address[0].value == unsigned(wire.high), "ALEHI then ALELO", pdi);
                const auto& low = c.address[wire.high < 0 ? 0u : 1u];
                check(low.pin == (mux ? Address::AleLow : Address::Address) &&
                      low.mask == (wire.high >= 0 ? 0xFFu : mux ? muxMask : liveMask) &&
                      low.value == wire.first + step * i &&
                      (i + 1u != count || low.value == wire.last), "ALELO or live address", pdi);
                check((mux || count == 4 || !(low.mask & 1)) && c.selectDuringAddress == mux &&
                      c.endSelHigh == (!mux && !indexed), "address qualification and END_SEL", pdi);
                const bool read = direction == Direction::Read;
                check(c.direction == direction && c.selectHigh && c.rdLevel == !read &&
                      c.wrLevel == (!read || style == ParallelStrobes::DirectionEnable),
                      "CS/RD/WR or CS/RD_WR/ENB levels", pdi);
                check(c.timing.alePulseNs == (mux ? 10 : 0) &&
                      c.timing.addressSetupNs == (mux ? 10 : 0) &&
                      c.timing.addressHoldNs == (mux ? 5 : 0) &&
                      c.timing.aleToStrobeNs == (mux ? 5 : 0) &&
                      c.timing.directionSetupHoldNs == (style == ParallelStrobes::DirectionEnable ? 5 : 0) &&
                      c.timing.recoveryNs == 13 && c.timing.dataReleaseNs == (read ? 9 : 0) &&
                      c.timing.dataSetupNs == (read ? 0 : writeSetup), "board timing", pdi);
                const bool directRead = read && pdi >= 0x90;
                const bool pending = data + i > 0 && (i == 0 || !read) && pdi >= 0x90;
                unsigned active = 32;
                if (directRead) active = count == 2 ? (pending ? 580 : 320) : (pending ? 440 : 240);
                else if (pending) active = count == 2 ? 280 : 200;
                check(c.timing.fixedActiveNs == active && c.timing.strobeMinNs == (directRead ? 0 : 32) &&
                      c.timing.cycleMinNs == (directRead ? 0 : 45), "data strobe timing", pdi);
                const unsigned expected = i == 0 ? wire.firstData : i + 1 == count ? wire.lastData :
                                          i == 1 ? 0x65u : 0x43u;
                check(c.dataBytes == 4 / count && c.swapDataBytes == (count == 2) &&
                      c.payloadBytes == c.dataBytes && c.valueByte == (count - 1 - i) * c.dataBytes &&
                      (read || c.output == expected) &&
                      c.completesDword == (i + 1u == count), "DWORD wire units and commit edge", pdi);
            }
            if (indexed) {
                const auto& first = plan.cycles[0];
                const auto& last = plan.cycles[count - 1];
                check(first.indexSetup && last.indexSetup && !first.completesDword &&
                      first.address[0].value == 0x10 && first.output == 0 &&
                      last.address[0].value == (count == 2 ? 0x12 : 0x13) &&
                      last.output == (count == 2 ? (pdi < 0x90 ? 0xFC03 : 0xFC3F) : 0xFC),
                      "native index writes in configured byte order", pdi);
                if (count == 4)
                    check(plan.cycles[1].address[0].value == 0x11 && plan.cycles[1].output == 0 &&
                          plan.cycles[2].address[0].value == 0x12 &&
                          plan.cycles[2].output == (pdi < 0x90 ? 0x03 : 0x3F),
                          "middle bytes of big-endian index 2", pdi);
            }
        }
    }
}

// HBI counter model derived from trailing-edge behavior. Hardware counts
// each strobe, including repeats, and has no check for unique addresses.
struct DwordCounter {
    unsigned strobes{};
    unsigned effects{};
    unsigned seen{};
    void sample(unsigned unit, unsigned bytes) {
        seen |= 1u << unit;
        if (++strobes == 4 / bytes) {
            ++effects;
            strobes = 0;
        }
    }
};

void reject(const ParallelProfile& p, const ParallelAccess& a, const ParallelHistory& h, Status why) {
    const auto plan = planParallel(p, a, h);
    check(plan.status == why && !plan.count && !plan.cycles[0].addressCount, "refusal emits no pins", p.pdi);
}

void dwordRules() {
    for (unsigned pdi : {0x88u, 0x89u}) {
        auto p = profile(Device::Lan9252, pdi);
        const unsigned bytes = p.dataBits / 8;
        ParallelAccess a{Target::SystemDword, Direction::Read, 0x200};
        a.unitCount = static_cast<std::uint8_t>(4 / bytes);
        a.units = bytes == 1 ? std::array<std::uint8_t, 4>{3, 0, 2, 1} :
                              std::array<std::uint8_t, 4>{1, 0, 2, 3};
        for (auto direction : {Direction::Read, Direction::Write}) {
            a.direction = direction;
            const auto plan = planParallel(p, a, {true, 13, false});
            DwordCounter chip;
            DwordCounter second;
            for (unsigned i = 0; i < plan.count; ++i) {
                const auto& c = plan.cycles[i];
                chip.sample(c.address[0].value & (bytes == 1 ? 3u : 1u), bytes);
                check(c.completesDword == (chip.effects == 1), "model effect agrees with completion", pdi);
            }
            check(chip.effects == 1 && chip.seen == (bytes == 1 ? 15u : 3u) &&
                  second.effects == 0 && second.strobes == 0, "controller-local counter", pdi);
            auto invalid = a;
            --invalid.unitCount;
            reject(p, invalid, {true, {}, false}, Status::InvalidAccess);
            invalid = a;
            invalid.units[1] = invalid.units[0];
            reject(p, invalid, {true, {}, false}, Status::InvalidAccess);
            for (unsigned i = 0; i < a.unitCount; ++i) second.sample(0, bytes);
            check(second.effects == 1 && second.seen == 1, "silicon would accept repeated unit", pdi);
        }
        reject(p, a, {}, Status::FirstReadRequired);
        reject(p, a, {true, 0, false}, Status::RecoveryRequired);
        reject(p, a, {true, 12, false}, Status::RecoveryRequired);
        check(planParallel(p, a, {true, 13, false}).status == Status::Ready, "recovery equality", pdi);
        for (auto reg : {0x64, 0x74, 0x84, 0x1F8}) {
            ParallelAccess poll{Target::SystemPoll, Direction::Read, static_cast<std::uint16_t>(reg + 2)};
            const auto plan = planParallel(p, poll, {});
            check(plan.count == 1 && !plan.cycles[0].completesDword, "single-unit polling", pdi);
        }
        reject(p, {Target::SystemPoll, Direction::Read, 0x50}, {}, Status::InvalidAccess);
    }
}

void indexedAndFifo() {
    auto p = profile(Device::Lan9253, 0x8D);
    const auto boot = planParallel(p, {Target::IndexedLocal, Direction::Read, 0}, {});
    check(boot.count == 1 && !boot.cycles[0].indexSetup && boot.cycles[0].address[0].value == 0,
          "indexed startup can read index zero before any write");
    reject(p, {Target::SystemPoll, Direction::Read, 0x64}, {}, Status::FirstReadRequired);
    p.order = ParallelOrder::Big;
    const auto config = planParallel(p, {Target::IndexedLocal, Direction::Write, 0x1C, 0x0F0F},
                                     {true, {}, false});
    check(config.count == 1 && config.cycles[0].address[0].value == 0x1C &&
          config.cycles[0].output == 0x0F0F && !config.cycles[0].swapDataBytes, "HBI_CFG shadow");
    for (unsigned pair = 0; pair < 3; ++pair) {
        ParallelAccess a{Target::SystemDword, Direction::Read, 0x50};
        a.pair = static_cast<std::uint8_t>(pair);
        a.unitCount = 2;
        const auto plan = planParallel(p, a, {true, {}, false});
        check(plan.count == 4 && plan.cycles[0].address[0].value == pair * 8 &&
              plan.cycles[2].address[0].value == pair * 8 + 4, "all three index/data pairs");
    }
    ParallelAccess fifo{Target::FifoDword, Direction::Write};
    fifo.unitCount = 2;
    auto plan = planParallel(p, fifo, {true, {}, false});
    check(plan.count == 2 && plan.cycles[0].address[0].value == 0x18 &&
          plan.cycles[1].address[0].value == 0x1A, "indexed FIFO bypass");
    p = profile(Device::Lan9252, 0x8B);
    p.order = ParallelOrder::Big;
    plan = planParallel(p, fifo, {true, {}, false});
    check(plan.count == 2 && plan.cycles[0].address[0].value == 6 &&
          plan.cycles[1].address[1].value == 1, "16-bit FIFO and endian select above address");
    p = profile(Device::Lan9254, 0x8F);
    plan = planParallel(p, fifo, {true, {}, false});
    check(plan.count == 2 && plan.cycles[0].address[0].value == 0x20 &&
          plan.cycles[1].address[0].value == 0x22, "demultiplexed FIFO uses system aliases");

    p = profile(Device::Lan9254, 0x95);
    ParallelAccess odd{Target::CoreUnit, Direction::Read, 0x1201};
    odd.coreBytes = 1;
    plan = planParallel(p, odd, {true, 13, true});
    check(plan.count == 3 && plan.cycles[0].output == 0x1201 && plan.cycles[1].output == 0 &&
          plan.cycles[0].timing.fixedActiveNs == 280 && plan.cycles[1].timing.fixedActiveNs == 280 &&
          plan.cycles[2].timing.fixedActiveNs == 580 &&
          plan.cycles[2].address[0].value == 0x04 && plan.cycles[2].payloadBytes == 1 &&
          plan.cycles[2].readShift == 8, "indexed BE0 disables the low byte on an odd access");
    p.order = ParallelOrder::Big;
    plan = planParallel(p, odd, {true, {}, false});
    check(plan.count == 3 && plan.cycles[0].output == 0x0100 && plan.cycles[1].output == 0x0012 &&
          plan.cycles[2].swapDataBytes && plan.cycles[2].beMask == 0,
          "indexed big endian swaps the byte enables via the index register");
}

void indexedTiming(Device part) {
    // Figures for indexed direct access show WAIT asserting on the trailing
    // edge of a posted index write. The next strobe can encounter that write.
    auto p = profile(part, 0x94);
    ParallelAccess poll{Target::SystemPoll, Direction::Read, 0x3067};
    poll.pair = 1;
    reject(p, poll, {}, Status::FirstReadRequired);
    const auto plan = planParallel(p, poll, {true, 13, false});
    constexpr unsigned pin[]{8, 9, 10, 11, 15};
    constexpr unsigned data[]{0x64, 0x30, 0, 0};
    constexpr unsigned active[]{32, 200, 200, 200, 440};
    check(plan.count == 5 && !plan.postedWritePending, "index 1 followed by BYTE_TEST byte 3", p.pdi);
    for (unsigned i = 0; i < 5; ++i) {
        const auto& c = plan.cycles[i];
        check(c.address[0].value == pin[i] && c.address[0].mask == 31 &&
              c.indexSetup == (i < 4) && (i == 4 || c.output == data[i]) &&
              c.direction == (i == 4 ? Direction::Read : Direction::Write) &&
              c.timing.fixedActiveNs == active[i] && !c.completesDword, "posted pointer sequence", p.pdi);
    }
    p.nonPostedWrite = true;
    const auto sync = planParallel(p, poll, {true, {}, false});
    check(sync.count == 5 && sync.cycles[0].timing.fixedActiveNs == 200 &&
          sync.cycles[3].timing.fixedActiveNs == 200 && sync.cycles[4].timing.fixedActiveNs == 240,
          "non-posted pointer retires before data", p.pdi);
}

void refusalsAndTurnaround() {
    auto p = profile(Device::Lan9254, 0x91);
    ParallelAccess poll{Target::SystemPoll, Direction::Read, 0x3064};
    ParallelAccess write{Target::SystemDword, Direction::Write, 0x3054};
    write.unitCount = 2;
    const auto read = planParallel(p, poll, {});
    check(read.count == 1 && read.cycles[0].direction == Direction::Read, "initial read");
    reject(p, write, {true, 0, false}, Status::RecoveryRequired);
    const auto next = planParallel(p, write, {true, 13, false});
    check(next.count == 2 && next.cycles[1].timing.fixedActiveNs == 280, "second posted word");
    reject(p, poll, {true, 12, true}, Status::RecoveryRequired);
    // Entering low power discards both prior read and posted-write history.
    reject(p, write, {}, Status::FirstReadRequired);
    reject(p, {Target::SystemPoll, Direction::Read, 0x64}, {}, Status::InvalidAccess);
    reject(p, {Target::SystemPoll, Direction::Read, 0x3065}, {}, Status::InvalidAccess);
    reject(p, {Target::SystemPoll, Direction::Write, 0x3064}, {}, Status::InvalidAccess);
    write.address = 0x4000;
    reject(p, write, {true, {}, false}, Status::InvalidAccess);
    write.address = 0x3054;
    write.units[1] = 255;
    reject(p, write, {true, {}, false}, Status::InvalidAccess);
    p.addressing = ParallelAddressing::DualLatch;
    reject(p, poll, {}, Status::InvalidProfile);
    p = profile(Device::Lan9252, 0x89);
    p.wait = ParallelWait::OpenDrain;
    reject(p, {}, {}, Status::InvalidProfile);
    p = profile(Device::Lan9253, 0x8B);
    p.nonPostedWrite = true;
    reject(p, {}, {}, Status::InvalidProfile);
    p = profile(Device::Lan9253, 0x95);
    p.byteEnablesConnected = true;
    reject(p, {}, {}, Status::InvalidProfile);
}

void coreRecovery() {
    for (auto part : {Device::Lan9253, Device::Lan9254}) {
        auto p = profile(part, 0x91);
        p.nonPostedWrite = true;
        ParallelAccess word{Target::CoreUnit, Direction::Write, 0x0120, 0x4321};
        word.coreBytes = 2;
        auto plan = planParallel(p, word, {true, {}, false});
        const auto recovery = plan.cycles[0].timing.recoveryNs;
        check(plan.count == 1 && recovery == 160 && !plan.postedWritePending,
              "AN3764 Table 7 core register recovery", p.pdi);
        reject(p, word, {true, 159, false, recovery}, Status::RecoveryRequired);
        check(planParallel(p, word, {true, 160, false, recovery}).count == 1,
              "core recovery boundary", p.pdi);
        word.address = 0x1000;
        plan = planParallel(p, word, {true, 13, false});
        check(plan.count == 1 && plan.cycles[0].timing.recoveryNs == 13,
              "RAM uses standard recovery", p.pdi);
        word.value = 0x10000;
        reject(p, word, {true, {}, false}, Status::InvalidAccess);
        p.byteEnablesConnected = true;
        word.coreBytes = 1;
        word.value = 0x100;
        reject(p, word, {true, {}, false}, Status::InvalidAccess);
    }
}

void directCycles(Device part, unsigned pdi) {
    auto p = profile(part, pdi);
    const bool wide = p.dataBits == 16;
    ParallelAccess a{Target::CoreUnit, Direction::Read, 0x1200};
    a.coreBytes = wide ? 2 : 1;
    const ParallelHistory pending{true, 13, true};
    auto plan = planParallel(p, a, pending);
    check(plan.count == 1 && plan.cycles[0].timing.fixedActiveNs == (wide ? 580 : 440) &&
          !plan.cycles[0].waitForAck && plan.cycles[0].timing.waitReleaseNs == 0,
          "pending write read delay", pdi);
    p.wait = ParallelWait::PushPull; // Polarity and buffer bits both clear disable the pin.
    reject(p, a, pending, Status::InvalidProfile);
    p.wait = ParallelWait::OpenDrain;
    plan = planParallel(p, a, pending);
    check(plan.count == 1 && plan.cycles[0].waitForAck && !plan.cycles[0].waitHigh &&
          plan.cycles[0].timing.ackToDataNs == 5 && plan.cycles[0].timing.waitReleaseNs == 9,
          "open-drain ACK and pin release", pdi);
    p.delayReadAck = true;
    plan = planParallel(p, a, pending);
    check(plan.count == 1 && plan.cycles[0].waitForAck && plan.cycles[0].timing.ackSampleAfterNs == 10 &&
          plan.cycles[0].timing.ackToDataNs == 0 && plan.cycles[0].timing.fixedActiveNs == (wide ? 600 : 460),
          "delayed ACK timing", pdi);
    p.waitHigh = true;
    reject(p, a, pending, Status::InvalidProfile);
    p.wait = ParallelWait::PushPull;
    p.nonPostedWrite = true;
    a.direction = Direction::Write;
    plan = planParallel(p, a, {true, {}, false});
    check(plan.count == 1 && plan.cycles[0].waitHigh &&
          plan.cycles[0].timing.fixedActiveNs == (wide ? 280 : 200) &&
          plan.cycles[0].timing.dataSetupNs == 0, "non-posted write starts with data valid", pdi);
    if (wide) {
        a.coreBytes = 1;
        a.address = 0x1201;
        a.value = 0x97;
        reject(p, a, pending, Status::InvalidAccess);
        p.byteEnablesConnected = true;
        p.order = ParallelOrder::Big;
        plan = planParallel(p, a, {true, {}, false});
        check(plan.count == 1 && plan.cycles[0].beMask == 3 && plan.cycles[0].beLevels == 2 &&
              plan.cycles[0].output == 0x97, "BE follows swapped physical data lanes", pdi);
    }
}
} // namespace

int main() {
    for (const auto& w : compatible) {
        trace(Device::Lan9252, w, w.pdi <= 0x8D, 7);
        trace(Device::Lan9253, w, w.pdi <= 0x8D, 10);
        trace(Device::Lan9254, w, true, 10);
    }
    for (const auto& w : direct) {
        trace(Device::Lan9252, w, false, 7);
        trace(Device::Lan9253, w, w.pdi <= 0x95, 10);
        trace(Device::Lan9254, w, true, 10);
    }
    for (unsigned pdi = 0x88; pdi <= 0x97; ++pdi) {
        for (Device part : {Device::Lan9252, Device::Lan9253, Device::Lan9254}) {
            auto p = profile(part, pdi);
            for (unsigned chipMode : {2u, 3u}) {
                p.chipMode = static_cast<std::uint8_t>(chipMode);
                reject(p, {}, {}, Status::InvalidProfile);
            }
        }
    }
    dwordRules();
    indexedAndFifo();
    indexedTiming(Device::Lan9253);
    indexedTiming(Device::Lan9254);
    refusalsAndTurnaround();
    coreRecovery();
    auto invalid = profile(Device::Lan9254, 0x8B);
    invalid.dataBits = 8;
    reject(invalid, {}, {}, Status::InvalidProfile);
    invalid = profile(Device::Lan9254, 0x8F);
    invalid.qualifyAle = true;
    reject(invalid, {}, {}, Status::InvalidProfile);
    invalid = profile(Device::Lan9252, 0x88);
    invalid.chipMode = 1;
    reject(invalid, {}, {}, Status::InvalidProfile);
    directCycles(Device::Lan9253, 0x92);
    directCycles(Device::Lan9253, 0x93);
    directCycles(Device::Lan9254, 0x96);
    directCycles(Device::Lan9254, 0x97);
    return failures ? 1 : 0;
}

#else

// A default build leaves the optional public declarations absent.
namespace lan925x {
struct ParallelProfile {};
struct ParallelPort {};
}
int main() {}

#endif
