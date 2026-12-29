#include <LAN925x/DirectPlan.h>
#include <LAN925x/StartupRecipe.h>
#include "support/ChipModel.h"

#include <algorithm>
#include <cstdio>

namespace {
using namespace fixture;
using namespace lan925x;
unsigned failures{};
void check(bool ok, const char* label) {
    if (!ok) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", label);
    }
}

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
using C = DirectCommand;
using A = DirectAddress;
using S = DirectStatus;

void refuse(SpiProfile spi, DirectRequest request, S reason, std::size_t capacity = 135) {
    const auto p = planDirect(spi, request, capacity);
    check(p.status == reason && !p.ready() && !p.wireBytes && !p.headerBytes &&
          p.header == std::array<Byte,4>{}, "refusal supplies no frame");
}

void declarations(SpiProfile spi) {
    const DirectRequest r{C::FastRead, 0x140, 1};
    for (auto part : {Device{}, Device::Lan9252, Device(255)}) {
        auto bad = spi;
        bad.device = part;
        refuse(bad, r, S::InvalidProfile);
    }
    auto bad = spi;
    bad.pdi = SpiPdi::Compatibility;
    refuse(bad, r, S::InvalidProfile);
    bad = spi;
    bad.externalEepromDefaults = false;
    refuse(bad, r, S::InvalidProfile);
    bad = spi;
    bad.revision.reset();
    refuse(bad, r, S::InvalidProfile);
    bad.revision = 0xFFFF;
    refuse(bad, r, S::InvalidProfile);
    bad = spi;
    bad.mode = 1;
    refuse(bad, r, S::InvalidProfile);
    bad = spi;
    bad.boardLimitHz = spi.clockHz - 1;
    refuse(bad, r, S::InvalidProfile);
    for (unsigned hz : {0u, 80'000'001u, UINT32_MAX}) {
        bad = spi;
        bad.clockHz = bad.boardLimitHz = hz;
        refuse(bad, r, S::InvalidProfile);
    }
    for (auto method : {DirectWait::WaitAck, DirectWait::Pause, DirectWait(255)})
        refuse(spi, {C::FastRead, 0x140, 1, A::Increment, method}, S::UnsupportedWait);
    for (auto counts : {DirectDummies{}, DirectDummies{2,0,0}, DirectDummies{1,1,0},
                        DirectDummies{1,0,1}}) {
        auto changed = r;
        changed.dummies = counts;
        refuse(spi, changed, S::UnsupportedDummies);
    }
    refuse(spi, {C(255), 0, 1}, S::InvalidCommand);
    refuse(spi, {C::FastRead, 0, 1, A(3)}, S::InvalidCommand);
    refuse(spi, {C::DwordWrite, 0, 1, A::Fixed}, S::InvalidCommand);
    refuse(spi, {C::DwordWrite, 0, 1, A::Decrement}, S::InvalidCommand);
    for (const auto cmd : {C::Read, C::FastRead, C::ByteWrite, C::DwordWrite}) {
        for (std::size_t length : std::array<std::size_t,3>{0,128,SIZE_MAX})
            refuse(spi, {cmd, 0x1000, length}, S::InvalidLength);
        for (std::size_t a : std::array<std::size_t,6>{0xFFF,0x2FFF,0x3000,0x3064,0x4000,SIZE_MAX})
            refuse(spi, {cmd, a, 2}, S::InvalidWindow);
    }
    for (auto mode : {A::Fixed, A::Decrement}) {
        refuse(spi, {C::FastRead, 0x1001, 4, mode}, S::InvalidWindow);
        refuse(spi, {C::FastRead, 0x1004, 7, mode}, S::InvalidWindow);
    }
    for (unsigned base : {0u, 0x1000u}) {
        refuse(spi, {C::FastRead, base, 8, A::Decrement}, S::InvalidWindow);
        refuse(spi, {C::ByteWrite, base, 2, A::Decrement}, S::InvalidWindow);
        refuse(spi, {C::Read, base, 2, A::Decrement}, S::InvalidWindow);
        check(planDirect(spi, {C::FastRead, base+4, 8, A::Decrement}, 13).ready(),
              "descending ends on first DWORD");
    }
    refuse(spi, r, S::FrameTooLarge, 0);
    refuse(spi, {C::FastRead, 0x1003, 127}, S::FrameTooLarge, 134);
    refuse(spi, {C::ByteWrite, 0x1000, 62}, S::FrameTooLarge, 64);
    check(planDirect(spi, {C::FastRead, 0x1003, 56}, 64).wireBytes == 64 &&
          planDirect(spi, {C::ByteWrite, 0x1000, 61}, 64).wireBytes == 64,
          "whole command fills port");
}

// Independently divided integer-Hz boundaries from figures 9-19 to 9-21.
void boundary(DirectInterval i, unsigned clocks, unsigned ns, unsigned limit) {
    check(i.clocks == clocks && i.requiredNs == ns && i.fits(limit) && !i.fits(limit+1) &&
          !i.fits(0), "last Hz that meets the interval");
    // At 1 GHz each synthetic clock is exactly one ns.
    i.clocks = ns-1;
    check(!i.fits(1'000'000'000), "one ns short");
    i.clocks = ns;
    check(i.fits(1'000'000'000), "exact ns boundary");
    i.clocks = ns+1;
    check(i.fits(1'000'000'000), "one ns spare");
}

void timing(SpiProfile spi) {
    const DirectRequest read{C::Read, 0x140, 2}, fast{C::FastRead, 0x1003, 2};
    const auto slow = planDirect(spi, read, 64);
    boundary(slow.first, 1, 370, 2'702'702);
    boundary(slow.following, 8, 370, 21'621'621);
    const auto padded = planDirect(spi, fast, 64);
    boundary(padded.first, 9, 610, 14'754'098);
    boundary(padded.following, 32, 610, 52'459'016);
    boundary(planDirect(spi, {C::ByteWrite, 0, 2}, 64).following, 8, 250, 32'000'000);
    constexpr unsigned limits[]{16'326'530,32'653'061,48'979'591,65'306'122};
    for (unsigned tail = 1; tail <= 4; ++tail) {
        const DirectRequest write{C::DwordWrite, 0x1003, 5+tail};
        const auto p = planDirect(spi, write, 64);
        boundary(p.following, 32, 490, limits[3]);
        if (tail < 4) boundary(p.finalPartial, 8*tail, 490, limits[tail-1]);
        spi.clockHz = limits[tail-1];
        refuse(spi, write, S::OutsideStaticProfile);
        ++spi.clockHz;
        refuse(spi, write, S::InsufficientClocks);
    }
    spi.clockHz = 32'000'000;
    refuse(spi, {C::ByteWrite, 0, 2}, S::OutsideStaticProfile);
    ++spi.clockHz;
    refuse(spi, {C::ByteWrite, 0, 2}, S::InsufficientClocks);
    spi.clockHz = 2'702'702;
    refuse(spi, read, S::OutsideStaticProfile);
    ++spi.clockHz;
    refuse(spi, read, S::InsufficientClocks);
    for (unsigned hz : {9'999'999u, 12'000'001u, 14'750'000u, 14'754'098u}) {
        spi.clockHz = hz;
        refuse(spi, fast, S::OutsideStaticProfile);
    }
    spi.clockHz = 14'754'099;
    refuse(spi, fast, S::InsufficientClocks);
}

// Send the proposed layout to the model only. The planner owns no port.
void frames(SpiProfile spi, Map map) {
    ChipModel chip(map);
    auto port = chip.port(135);
    const auto send = [&](DirectRequest r, const Bytes& expected, const Bytes& units,
                          unsigned idle, Bytes data = {}) {
        const auto p = planDirect(spi, r, port.maxBytes);
        check(p.ready() && p.wireBytes == expected.size() && p.idleNs == idle, "wire and idle");
        if (!p.ready() || p.wireBytes != expected.size()) return;
        check(p.headerBytes <= p.header.size() && data.size() == r.length, "frame inputs");
        if (p.headerBytes > p.header.size() || data.size() != r.length) return;
        Bytes tx(p.wireBytes), rx(p.wireBytes);
        std::copy_n(p.header.begin(), p.headerBytes, tx.begin());
        const auto offset = p.headerBytes + p.dummyBytes + p.padBytes;
        check(offset + r.length == tx.size(), "exact data offset");
        if (offset + r.length != tx.size()) return;
        if (r.command != C::FastRead) std::copy(data.begin(), data.end(), tx.data()+offset);
        check(tx == expected, "literal MOSI");
        const auto count = chip.bus.sessions;
        auto reply = port.exchange(port.context, tx.data(), rx.data(), tx.size(), 100'000);
        check(chip.bus.sessions == count + 1 && chip.log.size() == count + 1 &&
              chip.log.back().directUnits == units && !reply.nativeError && !reply.cleanupError &&
              reply.sent == tx.size() && reply.received == tx.size(), "one model transaction");
        if (r.command == C::FastRead)
            check(std::equal(data.begin(), data.end(), rx.data()+offset), "MISO payload");
    };
    send({C::DwordWrite, 0x1001, 5}, {2,0xD0,1,1,2,3,4,5}, {3,2}, 330, {1,2,3,4,5});
    send({C::FastRead, 0x1001, 5}, {11,0x50,1,5,0,0,0,0,0,0,0}, {3,2}, 50, {1,2,3,4,5});
    send({C::ByteWrite, 0x1001, 2, A::Decrement}, {2,0x90,1,8,7}, {1,1}, 250, {8,7});
    send({C::ByteWrite, 0x1002, 2, A::Fixed}, {2,0x10,2,9,10}, {1,1}, 250, {9,10});
    send({C::FastRead, 0x1004, 8, A::Decrement}, {11,0x90,4,8,0,0,0,0,0,0,0,0,0},
         {4,4}, 50, {4,5,chip.ram[6],chip.ram[7],7,8,10,3});
    send({C::FastRead, 0x140, 1}, {11,0x41,0x40,1,0,0}, {1}, 50, {0x82});
    send({C::DwordWrite, 0x1FFF, 2}, {2,0xDF,0xFF,1,2}, {1,1}, 250, {1,2});
    send({C::FastRead, 0x1FFF, 2}, {11,0x5F,0xFF,2,0,0,0,0,0,0}, {1,1}, 50, {1,2});
    send({C::ByteWrite, 0x2FFE, 2}, {2,0x6F,0xFE,1,2}, {1,1}, 250, {1,2});
    send({C::FastRead, 0x2FFE, 2}, {11,0x6F,0xFE,2,0,0,0,0,0}, {2}, 50, {1,2});
    send({C::FastRead, 0x2FFC, 8, A::Fixed}, {11,0x2F,0xFC,8,0,0,0,0,0,0,0,0,0},
         {4,4}, 50, {chip.ram[8188],chip.ram[8189],1,2,chip.ram[8188],chip.ram[8189],1,2});
}

// Walk the byte addresses independently of the planner. Compare every
// internal unit with the model, including partial first and last writes.
void lengths(SpiProfile spi, Map map) {
    ChipModel chip(map);
    auto port = chip.port(135);
    constexpr unsigned busy[]{0,250,330,410,490};
    for (unsigned lane = 0; lane < 4; ++lane) {
        Bytes widths;
        for (unsigned n = 1; n <= 127; ++n) {
            if (n == 1 || (lane+n-1)%4 == 0) widths.push_back(0);
            ++widths.back();
            for (auto cmd : {C::ByteWrite, C::DwordWrite, C::FastRead}) {
                const bool fast = cmd == C::FastRead;
                const bool byte = cmd == C::ByteWrite;
                DirectRequest r{cmd, 0x1000+lane, n};
                r.dummies = DirectDummies{Byte(fast),0,0};
                const auto p = planDirect(spi, r, port.maxBytes);
                const unsigned start = fast ? 5+lane : 3;
                check(p.ready() && p.wireBytes == start+n && p.headerBytes == (fast ? 4u : 3u) &&
                      p.dummyBytes == unsigned(fast) && p.padBytes == (fast ? lane : 0) &&
                      p.header[0] == (fast ? 11 : 2) && p.header[1] == (cmd == C::DwordWrite ? 0xD0 : 0x50) &&
                      p.header[2] == lane && p.header[3] == (fast ? n : 0), "reset count layout");
                if (!p.ready() || p.wireBytes != start+n) return;
                Bytes tx(start+n), rx(start+n);
                std::copy_n(p.header.begin(), fast ? 4 : 3, tx.begin());
                if (!fast) for (unsigned i = 0; i < n; ++i) tx[start+i] = Byte(i+1);
                const auto reply = port.exchange(port.context, tx.data(), rx.data(), tx.size(), 100'000);
                const auto& units = chip.log.back().directUnits;
                check(reply.received == tx.size() && reply.sent == tx.size() && !reply.nativeError &&
                      units == (byte ? Bytes(n,1) : widths), "model unit widths");
                if (units.empty() || units.back() > 4) return;
                if (fast) for (unsigned i = 0; i < n; ++i) check(rx[start+i] == i+1, "readback");
                check(p.idleNs == (fast ? 50 : busy[units.back()]), "final internal write idle");
                const bool partial = cmd == C::DwordWrite && units.size() > 1 && units.back() < 4;
                check(p.finalPartial.clocks == (partial ? 8u*units.back() : 0u) &&
                      p.finalPartial.requiredNs == (partial ? 490u : 0u), "last CS edge");
                const bool repeat = units.size() > (partial ? 2u : 1u);
                check(p.following.clocks == (repeat ? (byte ? 8u : 32u) : 0u) &&
                      p.following.requiredNs == (repeat ? (byte ? 250u : fast ? 610u : 490u) : 0u),
                      "only charge intervals present");
            }
        }
    }
    check(chip.bus.sessions == 4*127*3, "one session per test vector");
}
#endif

void hostOnly(Map map, Device device, Byte mode) {
    ChipModel chip(map);
    SpiProfile spi{device, SpiPdi::Direct, 0x1234, mode, 20'000'000, 80'000'000, true};
    check(probeHost(spi, chip.port(), 10'000, 1).matched() && chip.bus.sessions == 3 &&
          chip.log.back().requested == Bytes{3,0x30,0x50,0,0,0,255}, "system ID at 20 MHz");
    StartupRecipe recipe(spi, {0x5678,0,1,0}, 1);
    check(recipe.result().status == StartupStatus::InvalidDeclaration, "compatibility recipe stays closed");
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (unsigned address : {0x140u,0x1100u}) {
        refuse(spi, {C::Read, address, 1}, S::InsufficientClocks);
        refuse(spi, {C::FastRead, address, 1}, S::InsufficientClocks);
        auto slower = spi;
        slower.clockHz = 12'000'000;
        const auto fast = planDirect(slower, {C::FastRead, address, 1}, 64);
        check(fast.ready() && fast.first.clocks == 9 && fast.first.requiredNs == 610,
              "reset FASTREAD covers the first sample at 12 MHz");
    }
    spi.clockHz = mode ? 12'000'000 : 10'000'000;
    declarations(spi);
    timing(spi);
    frames(spi, map);
    lengths(spi, map);
#endif
    check(chip.bus.sessions == 3, "no discovery or fallback");
}
} // namespace

int main() {
    hostOnly(direct53, Device::Lan9253, 0);
    hostOnly(direct54, Device::Lan9254, 3);
    return failures ? 1 : 0;
}
