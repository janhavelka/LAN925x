#pragma once

#include "IrqModel.h"

namespace fixture {

// Decode the captured wire stream independently of the library encoder.
// Keep register rights and RAM handoffs in the existing direct-map model.
struct BeckhoffModel {
    IrqModel chip;
    Byte config;
    std::vector<Session> trace;
    Fault next{};
    unsigned extraBits{};

    explicit BeckhoffModel(Map map, Byte settings = 0) : chip(map), config(settings) {
        chip.core[0x140] = 5;
        chip.core[0x150] = config;
    }

    lan925x::SpiPort port(std::size_t capacity = 64) {
        using namespace lan925x;
        return {this, capacity, [](void* p) {
                    const auto& chip = static_cast<BeckhoffModel*>(p)->chip;
                    return SpiObservation{chip.bus.nowUs, chip.generation};
                },
                [](void* p, const Byte* tx, Byte* rx, std::size_t n, std::int64_t end) {
                    return static_cast<BeckhoffModel*>(p)->exchange(tx, rx, n, end);
                },
                BeckhoffPortSettings{static_cast<Byte>(config & 3), bool(config & 32), bool(config & 16), 240}};
    }

    lan925x::SpiTransfer exchange(const Byte* tx, Byte* rx, std::size_t size, std::int64_t end) {
        using namespace lan925x;
        const auto f = next;
        next = {};
        if (f.refuse || chip.bus.selected) return {0, 0, -31, 0, ClockActivity::NotStarted};
        auto& s = trace.emplace_back();
        chip.bus.selected = &chip;
        ++chip.bus.sessions;
        s.deadline = end;
        s.requested.assign(tx, tx + size);
        s.miso.resize(size);
        s.clocked = (std::min)(size, f.stopAfter.value_or(size));
        if (chip.asleep && s.clocked && chip.spiWake) {
            chip.wake();
            s.wake = true;
        }
        if (!chip.asleep && !chip.drivingReset() && !chip.waitingForRise) s.error = decode(s, f);
        std::copy(s.miso.begin(), s.miso.end(), rx);
        chip.bus.advance(static_cast<std::int64_t>(1 + (s.clocked + 1) / 2));
        if (f.resetAfter) ++chip.generation;
        if (f.lateAfter) chip.bus.nowUs = end;
        if (!f.releaseAfter) chip.release();
        s.released = !f.releaseAfter;
        s.reported = f.report.value_or(SpiTransfer{s.clocked, (std::min)(s.clocked, f.loseAfter.value_or(size)),
                                                  s.error == Error::None ? 0 : -32,
                                                  s.released ? 0 : -33, ClockActivity::Possible});
        return s.reported;
    }

    Error decode(Session& s, const Fault& fault) {
        const auto count = s.clocked;
        if (count < 2) return Error::Short;
        const auto& tx = s.requested;
        unsigned address = unsigned(tx[0]) * 32 + tx[1] / 8;
        unsigned command = tx[1] % 8;
        unsigned phase = 2;
        if (command == 6) {
            if (count < 3) return Error::Short;
            if (tx[2] % 4) return Error::Address;
            address += unsigned(tx[2] / 32) * 8192;
            command = (tx[2] / 4) % 8;
            phase = 3;
        }
        for (unsigned i = 0; i < phase; ++i) s.miso[i] = chip.core[0x220 + i];
        if (!command) return Error::None;
        const bool write = command == 4;
        if (!write && command != 2 && command != 3) return Error::Opcode;
        if (command == 3 && (count <= phase || tx[phase++] != 255)) return Error::Dummy;
        const auto length = count - phase;
        if (!length || address > 0x3FFF || length > 0x4000u - address) return Error::Length;
        unsigned error = extraBits % 8;
        extraBits = 0;
        if (!write) {
            const auto* end = tx.data() + count;
            const auto* term = std::find(tx.data() + phase, end, 255);
            if (term == end) error |= 16;
            else if (term != end - 1) error |= 32;
            if (fault.busyAtCommand) error |= 8;
        }
        if (error) chip.pdiError(static_cast<Byte>((command / 2) * 64 + error));

        const bool ram = address >= 0x1000 && address < 0x3000;
        if (error && write && !ram) return Error::None;
        for (std::size_t offset = 0; offset < length;) {
            const auto current = address + offset;
            const auto width = ram ? 1u : (std::min)(length - offset, std::size_t{4} - (current % 4));
            Word data{};
            if (write)
                for (unsigned i = 0; i < width; ++i) data |= Word{tx[phase + offset + i]} << (8 * i);
            const auto accessed = chip.access(static_cast<std::uint16_t>(current), width, write, data, s);
            if (accessed != Error::None) return accessed;
            if (!write)
                for (unsigned i = 0; i < width; ++i) s.miso[phase + offset + i] = static_cast<Byte>(data >> (8 * i));
            offset += width;
        }
        if (s.reset) {
            chip.core[0x140] = 5;
            chip.core[0x150] = config;
        }
        return Error::None;
    }
};

} // namespace fixture
