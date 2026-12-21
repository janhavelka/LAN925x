#include <LAN925x/FifoPlan.h>

#include <array>
#include <cstdio>
#include <limits>

namespace {
using namespace lan925x;
constexpr auto read = FifoDirection::Read;
constexpr auto write = FifoDirection::Write;
constexpr SpiProfile base{Device::Lan9252, SpiPdi::Compatibility, 0x1234, 0,
                          40'000'000, 40'000'000, true};

bool guardedImage(SpiProfile profile, FifoDirection direction, std::size_t start, std::size_t length) {
    std::array<std::uint8_t, 4104> source{}, destination{};
    for (std::size_t i = 0; i < length; ++i)
        source[4 + i] = static_cast<std::uint8_t>((i + i / 256) & 255);
    destination.fill(0x5A);
    std::size_t done = 0, pos = 0;
    for (std::size_t i = 0; i < 1024 && pos < length; ++i) {
        const auto credits = 1 + (7 * i) % 16;
        const auto b = planFifoBurst(profile, direction, start, length, done, credits, 64);
        if (!b || !b->words || b->words > credits || b->wireBytes > 64 ||
            b->imageOffset != pos || !b->imageBytes || b->imageBytes > length - pos ||
            b->firstLane + b->imageBytes > 4 * b->words) return false;
        for (std::size_t lane = 0; lane < 4 * b->words; ++lane) {
            // Independent oracle from the aligned word address, without the planner's offsets.
            const auto physical = (start & ~std::size_t{3}) + 4 * done + lane;
            const auto valid = physical >= start && physical - start < length;
            if (valid != (lane >= b->firstLane && lane < b->firstLane + b->imageBytes)) return false;
            if (valid) {
                const auto ram = 4 + physical - start;
                const auto image = 4 + b->imageOffset + lane - b->firstLane;
                if (direction == read) destination[image] = source[ram];
                else destination[ram] = source[image];
            }
        }
        pos += b->imageBytes;
        done += b->words;
    }
    if (pos != length || planFifoBurst(profile, direction, start, length, done, 1, 64)) return false;
    for (std::size_t i = 0; i < destination.size(); ++i)
        if (destination[i] != (i < 4 || i >= 4 + length ? 0x5A : source[i])) return false;
    return true;
}

bool examples() {
    const auto a = planFifoBurst(base, write, 0x1130, 112, 0, 16, 64);
    const auto b = planFifoBurst(base, write, 0x1130, 112, 15, 16, 64);
    if (!a || a->words != 15 || a->wireBytes != 63 || a->imageBytes != 60 ||
        !b || b->words != 13 || b->wireBytes != 55 || b->imageOffset != 60) return false;
    auto p = base;
    for (auto device : {Device::Lan9252, Device::Lan9253, Device::Lan9254}) {
        p.device = device;
        const auto burst = planFifoBurst(p, read, 0x1000, 400, 0, 16, 64);
        if (!burst || burst->words != (device == Device::Lan9252 ? 15u : 14u) ||
            burst->wireBytes != (device == Device::Lan9252 ? 64u : 61u)) return false;
        for (auto direction : {read, write}) {
            if (!guardedImage(p, direction, 0x1000, 4096)) return false;
            for (std::size_t lane = 0; lane < 4; ++lane)
                for (std::size_t n : {1u, 2u, 3u, 4u, 5u, 112u, 255u, 256u, 257u, 400u})
                    if (!guardedImage(p, direction, 0x1000 + lane, n)) return false;
        }
    }
    p.clockHz = 20'000'000;
    const auto slow = planFifoBurst(p, read, 0x1000, 400, 0, 16, 64);
    if (!slow || slow->words != 15 || slow->wireBytes != 63) return false;
    p.pdi = SpiPdi::Direct;
    constexpr auto big = (std::numeric_limits<std::size_t>::max)();
    return !planFifoBurst(p, read, 0x1000, 4, 0, 1, 64) &&
           !planFifoBurst(base, read, 0x0FFF, 1, 0, 1, 64) &&
           !planFifoBurst(base, read, 0x1FFF, 2, 0, 1, 64) &&
            planFifoBurst(base, read, 0x1FFF, 1, 0, 1, 8).has_value() &&
           !planFifoBurst(base, read, 0x1000, 0, 0, 1, 64) &&
           !planFifoBurst(base, read, 0x1000, big, 0, 1, 64) &&
           !planFifoBurst(base, read, big, 1, 0, 1, 64) &&
           !planFifoBurst(base, read, 0x1000, 4, big, 1, 64) &&
           !planFifoBurst(base, read, 0x1000, 4, 0, 0, 64) &&
           !planFifoBurst(base, read, 0x1000, 4, 0, 17, 64) &&
           !planFifoBurst(base, read, 0x1000, 4, 0, 1, 7);
}
} // namespace

int main() {
    if (examples()) return 0;
    std::fputs("FIFO sizing or guarded image mismatch\n", stderr);
    return 1;
}
