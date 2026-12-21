#include "../examples/consumer/src/Measurement.h"

#include <cstdio>
#include <limits>

namespace {
using lan925x::Device;
using example::Measurement;

struct Recorder : example::SampleSource {
    std::size_t calls = 0;
    std::size_t bytes = 0;
    std::size_t limit = 64;
    std::size_t shortAt = 0;
    std::size_t changeAt = 0;

    std::size_t read(std::size_t offset, std::uint8_t* out, std::size_t count) {
        ++calls;
        if (offset != bytes || offset >= 112 || count == 0 || count > limit ||
            count > 112 - offset) {
            return 0;
        }
        if (calls == changeAt) {
            ++generation;
        }
        if (calls == shortAt) {
            --count;
        }
        bytes += count;
        return SampleSource::read(offset, out, count);
    }
};

int failures = 0;
void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}
} // namespace

int main() {
    check(example::runExample(), "offline example");
    const std::size_t limits[] = {1, 63, 64, 65, 112, (std::numeric_limits<std::size_t>::max)()};
    for (const auto limit : limits) {
        Recorder source{};
        source.limit = limit;
        Measurement active{};
        check(prepareInput(Device::Lan9252, source, limit, active), "complete measurement");
        check(source.calls == 1 + 111 / limit && source.bytes == 112 && active.generation == 1,
              "bounded calls and complete publication");
        for (std::size_t i = 0; i < active.bytes.size(); ++i) {
            check(active.bytes[i] == i, "measurement byte order");
        }
        const auto calls = source.calls;
        check(!prepareInput(Device::Lan9252, source, limit, active) && source.calls == calls,
              "repeat does not republish a measurement");
    }

    Measurement active{};
    active.generation = 4;
    active.bytes.fill(0xA5);
    const auto previous = active;
    Recorder source{};
    check(!prepareInput(Device::Lan9253, source, 64, active), "older measurement rejected");
    source.generation = 5;
    check(!prepareInput(Device{}, source, 64, active) &&
          !prepareInput(Device::Lan9253, source, 0, active) && source.calls == 0,
          "invalid profile and zero transfer limit rejected before copy");
    for (std::size_t call = 1; call <= 2; ++call) {
        for (int fault = 0; fault < 2; ++fault) {
            Recorder failing{};
            failing.generation = 5;
            (fault == 0 ? failing.shortAt : failing.changeAt) = call;
            check(!prepareInput(Device::Lan9253, failing, 64, active) &&
                  failing.calls == call && active.generation == previous.generation &&
                  active.bytes == previous.bytes, "incomplete or mixed image discarded");
        }
    }
    check(prepareInput(Device::Lan9254, source, 64, active) && active.generation == 5,
          "a complete new generation can replace the old image");
    return failures == 0 ? 0 : 1;
}
