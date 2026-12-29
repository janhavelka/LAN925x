#pragma once

#include "IrqModel.h"
#include <LAN925x/ParallelBus.h>

namespace fixture {

// HBI pin decoding and trailing-edge counts are independent of planParallel.
// The existing ChipModel owns mapped register, CSR and FIFO effects.
struct ParallelModel {
    using Result = lan925x::OperationResult;
    using Code = lan925x::OperationCode;
    using Clock = lan925x::ClockActivity;
    using Cycle = lan925x::ParallelCycle;
    using Profile = lan925x::ParallelProfile;
    using Pin = lan925x::ParallelAddressPin;

    IrqModel chip;
    Byte mode, electrical; // Active pin settings can change at an emulated load boundary.
    Byte loadedMode, loadedConfig, extended{}, order{};
    bool byteEnablesConnected{true}, pendingWrite{};
    enum class WaitFault { None, StuckActive, StuckInactive };
    WaitFault waitFault{};
    bool endSel{}, readSinceWake{};
    bool selected{}, strobe{};
    unsigned errors{}, address{}, high{}, highEdges{};
    std::array<Word, 3> index{0x1234, 0x1234, 0x1234};
    struct Counter { unsigned count{}; Word word{}; };
    std::array<Counter, 4> reads{}, writes{};
    struct Edge {
        unsigned pins{}, internal{};
        bool read{}, local{}, fifo{};
        unsigned recoveryNs{};
        unsigned activeNs{}, output{}, enabled{};
        bool ack{};
        unsigned waitReleaseNs{};
    };
    std::vector<Edge> edges;
    std::vector<Session> effects;
    struct Cut {
        unsigned address{}, after{};
        bool read{}, lose{}, release{}, late{}, reset{};
    };
    std::optional<Cut> cut;
    bool releaseFault{}, refuseAddress{};

    ParallelModel(Map map, Byte pdi, Byte config = 0)
        : chip(map), mode(pdi), electrical(config), loadedMode(pdi), loadedConfig(config) {
        load();
    }

    bool indexed() const { return (mode & 6u) == 4; }
    bool direct() const { return mode >= 0x90; }
    bool separate() const { return (mode & 6u) == 6; }
    bool dual() const { return (mode & 6u) == 2; }
    unsigned width() const { return (mode & 1u) + 1u; }
    void load() {
        chip.core[0x140] = loadedMode;
        chip.core[0x150] = loadedConfig;
        chip.core[0x152] = extended;
    }
    void reset() {
        chip.reset();
        chip.waitingForRise = false;
        readSinceWake = false;
        pendingWrite = false;
        reads = {};
        writes = {};
        index.fill(0x1234);
        load();
    }
    void isolate() {
        selected = false;
        if (chip.bus.selected == &chip) chip.bus.selected = nullptr;
    }
    static Result outcome(Code code, Clock activity) {
        Result result{};
        result.code = code;
        result.attempt.clocks = activity;
        result.deviceEffectPossible = activity != Clock::NotStarted;
        if (code != Code::Success) result.nativeError = -51;
        return result;
    }
    Result bad() {
        ++errors;
        return outcome(Code::TransferError, Clock::NotStarted);
    }

    Result latch(const Cycle& c, std::int64_t deadline) {
        if (refuseAddress) {
            refuseAddress = false;
            return outcome(Code::TransferError, Clock::NotStarted);
        }
        if (selected || chip.bus.selected || chip.bus.nowUs >= deadline ||
            c.selectHigh != bool(electrical & 32) || c.dataBytes != width()) return bad();
        const auto& first = c.address[0];
        if (indexed() || separate()) {
            if (c.addressCount != 1 || first.pin != Pin::Address ||
                c.selectDuringAddress || (width() == 2 && (first.mask & 1u))) return bad();
            address = first.value;
            endSel = c.endSelHigh;
        } else {
            if (c.selectDuringAddress != bool(electrical & 128) || !c.addressCount)
                return bad();
            if (dual()) {
                if (c.addressCount == 2 && first.pin == Pin::AleHigh && c.address[1].pin == Pin::AleLow) {
                    high = first.value;
                    if ((high * width()) & 8u) ++highEdges;
                    address = (high << 8) | c.address[1].value;
                } else if (c.addressCount == 1 && first.pin == Pin::AleLow) {
                    address = (high << 8) | first.value;
                } else return bad();
            } else {
                if (c.addressCount != 1 || first.pin != Pin::AleLow) return bad();
                address = first.value;
            }
        }
        selected = true;
        strobe = false;
        chip.bus.selected = &chip;
        ++chip.bus.sessions;
        return outcome(Code::Success, Clock::Possible);
    }

    struct Target {
        unsigned base{}, lane{}, counter{};
        bool local{}, fifo{}, big{}, core{};
        unsigned enables{3};
    };
    Target decode(bool read) const {
        if (indexed()) {
            const auto group = address / 8;
            const auto upper = (address & 4u) != 0;
            const bool local = group == 3 ? upper : !upper;
            const auto fifo = group == 3 && !upper;
            if (direct() && group != 3 && !local && (index[group] & 0xFFFFu) < 0x3000u) {
                const auto pointer = index[group];
                const unsigned enables = width() == 1 ? 1u :
                    ((pointer & 1u) ? 0u : 1u) | ((pointer & 0x10000u) ? 0u : 2u);
                return {(pointer & (width() == 1 ? 0xFFFFu : 0xFFFEu)) + (address & 3u), 0,
                        group, false, false, ((order >> group) & 1u) != 0, true, enables};
            }
            const auto base = local ? address & ~3u :
                              fifo ? (read ? 0u : 0x20u) : index[group] & (direct() ? 0xFFFCu : 0x3FCu);
            return {base, address & 3u, group, local, fifo, !(local && group == 3) && ((order >> group) & 1u)};
        }
        if (direct()) {
            const unsigned pins = separate() ? address : address * width();
            const unsigned location = pins & 0x3FFFu;
            const bool big = separate() ? endSel : (pins & 0x4000u) != 0;
            if (location < 0x3000u) return {location, 0, 0, false, false, big, true};
            return {location & ~3u, location & 3u, 0, false, false, big};
        }
        if (separate())
            return {address & ~3u, address & 3u, 0, false, address < 0x40, endSel};
        const unsigned pins = address * width();
        const auto fifo = (pins & 0x800u) != 0;
        return {fifo ? (read ? 0u : 0x20u) : pins & 0x3FCu, pins & 3u, 0, false, fifo,
                (pins & 0x400u) != 0};
    }

    Word preview(unsigned a) const {
        if (direct()) a -= 0x3000;
        switch (a) {
        case 0x50: return Word{chip.map.part} << 16 | chip.revision;
        case 0x54: return chip.config | (chip.active() ? 8192u : 0u) |
                          ((chip.enabled & chip.status()) ? 4096u : 0u);
        case 0x58: return chip.status();
        case 0x5C: return chip.enabled;
        case 0x64: return 0x87654321;
        case 0x74: return chip.readyLowReads ? 0u : 0x08000000u | chip.polarity;
        case 0x84: return chip.power | (chip.readyLowReads ? 0u : 1u);
        case 0x9C: return chip.freeRun;
        case 0x1F8: {
            auto reset = chip.moduleReset;
            for (unsigned i = 0; i < 2; ++i)
                if (chip.held(chip.phyStart[i],102)) reset |= 2u << i;
            return reset;
        }
        case 0x300: return (chip.command & 0x40000000u) ? chip.result : chip.staged;
        case 0x304: return chip.command;
        case 0x30C: case 0x314: {
            const auto& fifo = a == 0x30C ? chip.reader : chip.writer;
            const auto count = static_cast<Word>(a == 0x30C ? fifo.words.size() : 16 - fifo.words.size());
            return (fifo.busy ? 0x80000000u : 0u) | (fifo.aborting ? 0x40000000u : 0u) |
                   (count << 8) | (count ? 1u : 0u);
        }
        default: return a < 0x20 && !chip.reader.words.empty() ? chip.reader.words.front() : 0;
        }
    }
    unsigned pinUnit(Word value, unsigned lane, bool big) const {
        const unsigned low = big ? 3 - lane : lane;
        const unsigned high = big ? low - 1 : low + 1;
        return ((value >> (8 * low)) & 255u) |
               (width() == 2 ? ((value >> (8 * high)) & 255u) << 8 : 0u);
    }
    Word store(Word word, const Target& t, unsigned output) const {
        for (unsigned b = 0; b < width(); ++b) {
            const unsigned lane = t.lane + b;
            const unsigned shift = 8 * (t.big ? 3 - lane : lane);
            word = (word & ~(Word{255} << shift)) | (Word{(output >> (8 * b)) & 255u} << shift);
        }
        return word;
    }

    Error coreUnit(const Target& t, unsigned enabled, bool read, std::uint16_t& sample, const Cycle& c) {
        const unsigned logical = width() == 2 && t.big ?
            ((enabled & 1u) << 1) | ((enabled & 2u) >> 1) : enabled;
        if (!logical) return Error::Address;
        const auto first = t.base + (logical == 2 ? 1u : 0u);
        const unsigned bytes = logical == 3 && width() == 2 ? 2 : 1;
        const auto data = t.big && width() == 2 ? (unsigned(c.output) << 8) | (c.output >> 8) : c.output;
        Word value = (data >> (logical == 2 ? 8 : 0)) & (bytes == 2 ? 0xFFFFu : 0xFFu);
        auto& effect = effects.emplace_back();
        const auto access = [&](unsigned a, unsigned n, Word& word) {
            return chip.access(static_cast<std::uint16_t>(a), n, !read, word, effect);
        };
        // Adjacent passive startup fields and native slices of the SM
        // and FMMU banks. The SPI model requires whole fields there.
        if (read && bytes == 2 && (first == 0 || first == 4 || first == 6 ||
                                   first == 0x140 || first == 0x150)) {
            value = chip.core[first] | (Word{chip.core[first + 1]} << 8);
            effect.recordCore(false, 2);
        } else if (read && ((first >= 0x600 && first < 0x680 && first % 16 + bytes <= 13) ||
                            (first >= 0x800 && first < 0x840 && first % 8 < 4))) {
            value = chip.core[first];
            if (bytes == 2) value |= Word{chip.core[first + 1]} << 8;
            effect.recordCore(false, bytes);
        } else if (read && bytes == 1 && (first == 0x502 || first == 0x503)) {
            if (first == 0x502) effect.error = access(first, 2, eepromStatus);
            value = (eepromStatus >> (8 * (first & 1u))) & 0xFFu;
        } else if (bytes == 1 && (first == 0x510 || first == 0x511 ||
                                 first == 0x514 || first == 0x515)) {
            // Sample MI control once per status poll. Its command is in
            // the high byte. MI data writes change just the selected lane.
            const auto base = first & ~1u;
            if (read) {
                if (first == base) effect.error = access(base, 2, miWord);
                value = (miWord >> (8 * (first & 1u))) & 0xFFu;
            } else if (first == 0x510) {
                if (value) return Error::Rights;
                effect.recordCore(true, 1);
            } else {
                Word word = first == 0x511 ? value << 8 :
                            first == 0x514 ? value | (Word{chip.core[0x515]} << 8) :
                                             chip.core[0x514] | (value << 8);
                effect.error = access(base, 2, word);
            }
        } else {
            effect.error = access(first, bytes, value);
        }
        if (read) {
            value <<= logical == 2 ? 8 : 0;
            sample = static_cast<std::uint16_t>(t.big && width() == 2 ?
                                               (value << 8) | (value >> 8) : value);
        }
        if (effect.reset) {
            chip.waitingForRise = false;
            readSinceWake = false;
            pendingWrite = false;
            index.fill(0x1234);
            load();
        }
        return effect.error;
    }

    Result data(const Cycle& c, bool read, std::uint16_t& sample, std::int64_t deadline) {
        const bool enb = (electrical & 64) != 0;
        const bool rd = (electrical & 16) != 0;
        const bool wr = (electrical & 8) != 0;
        if (!selected || strobe || c.rdLevel != (read == (enb ? !rd : rd)) ||
            c.wrLevel != (read && !enb ? !wr : wr) || chip.bus.nowUs >= deadline) return bad();
        strobe = true;
        const auto t = decode(read);
        unsigned enabled = width() == 1 ? 1u : t.enables;
        if (t.core && width() == 2 && !indexed() && byteEnablesConnected)
            enabled = ((extended & 4) ? c.beLevels : c.beLevels ^ 3u) & c.beMask;
        const auto location = t.base + t.lane +
                              (t.core && width() == 2 && enabled == (t.big ? 1u : 2u) ? 1u : 0u);
        const bool fault = cut && !t.local && (t.core ? location : t.base) == cut->address && read == cut->read;
        const bool inject = fault && cut->after == 0;
        if (fault && !inject) --cut->after;
        if (inject && !cut->lose && !cut->release && !cut->late && !cut->reset)
            return outcome(Code::TransferError, Clock::NotStarted);

        edges.push_back({address, location, read, t.local, t.fifo, c.timing.recoveryNs,
                         c.timing.fixedActiveNs, c.output, enabled, c.waitForAck, c.timing.waitReleaseNs});
        if (direct()) {
            const bool nonPosted = (extended & 2) != 0;
            const unsigned minRead = (width() == 1 ? 240u : 320u) +
                                     (pendingWrite ? (width() == 1 ? 200u : 260u) : 0u);
            const unsigned minWrite = nonPosted || pendingWrite ? (width() == 1 ? 200u : 280u) : 32u;
            const bool badWait = c.waitForAck && ((electrical & 3) == 0 ||
                c.waitHigh != bool(electrical & 2) || c.requireWait != (read || nonPosted) ||
                (read && c.timing.ackToDataNs != ((extended & 1) ? 0 : 5)) ||
                c.timing.ackSampleAfterNs < 10 || c.timing.waitReleaseNs < 9);
            const bool shortCycle = c.timing.fixedActiveNs < (read ? minRead : minWrite);
            if (badWait || (!read && nonPosted && !c.dataBeforeStrobe)) return bad();
            if (c.waitForAck && (waitFault == WaitFault::StuckActive ||
                (c.requireWait && waitFault == WaitFault::StuckInactive)))
                return outcome(Code::Deadline, Clock::Possible);
            if (shortCycle) {
                chip.pdiError(read ? 1 : 2);
                return outcome(Code::TransferError, Clock::Possible);
            }
            pendingWrite = !read && !nonPosted;
        }
        auto result = outcome(Code::Success, Clock::Possible);
        result.sent = read ? 0 : width();
        result.received = read ? width() : 0;
        if (chip.drivingReset() || chip.waitingForRise || chip.asleep) {
            // Chapter 6, pp. 46/55/55. A read cannot wake HBI. The
            // ignored write must already address BYTE_TEST while asleep.
            if (chip.asleep && !read) {
                if (t.local || t.base != chip.map.byteTest) return bad();
                chip.wake();
            }
            chip.waitingForRise = false;
            readSinceWake = false;
            sample = 0;
        } else if (!read && !t.local && t.base == chip.map.byteTest) {
            // A wake event may already have returned the part to D0.
            // BYTE_TEST is read-only and exempt from DWORD counting.
        } else if (t.local) {
            auto local = t.counter == 3 ? Word{order} * 0x01010101u : index[t.counter];
            if (read) sample = static_cast<std::uint16_t>(pinUnit(local, t.lane, t.big));
            else if (readSinceWake && t.counter < 3) index[t.counter] = store(local, t, c.output);
        } else if (direct() && !t.local && !t.core && t.base < 0x3050) {
            pendingWrite = false;
            chip.pdiError(read ? 4 : 8);
            return outcome(Code::TransferError, Clock::Possible);
        } else if (t.core && (read || readSinceWake)) {
            if (coreUnit(t, enabled, read, sample, c) != Error::None) {
                chip.pdiError(read ? 4 : 8);
                return outcome(Code::TransferError, Clock::Possible);
            }
        } else if (read && (t.base == chip.map.byteTest || t.base == chip.map.hwCfg ||
                            t.base == (direct() ? 0x3084u : 0x84u) ||
                            t.base == (direct() ? 0x31F8u : 0x1F8u))) {
            // These poll registers provide independent units without
            // contributing any trailing edges to the system read counter.
            Word polled{};
            Session observation{};
            if (chip.access(static_cast<std::uint16_t>(t.base), 4, false, polled, observation) != Error::None)
                return bad();
            sample = static_cast<std::uint16_t>(pinUnit(polled, t.lane, t.big));
        } else if (read || readSinceWake) {
            auto& counter = (read ? reads : writes)[t.counter];
            if (!counter.count) counter.word = read ? preview(t.base) : 0;
            if (read) sample = static_cast<std::uint16_t>(pinUnit(counter.word, t.lane, t.big));
            else counter.word = store(counter.word, t, c.output);
            if (++counter.count == 4 / width()) {
                auto& effect = effects.emplace_back();
                effect.error = chip.access(static_cast<std::uint16_t>(t.base), 4, !read, counter.word, effect);
                counter = {};
                if (effect.error != Error::None) return bad();
                if (chip.asleep) {
                    reads = {};
                    writes = {};
                    readSinceWake = false;
                } else if (effect.reset) {
                    // HBI can respond as soon as initialization finishes.
                    // Waiting for SCS# to rise is specific to SPI/SQI.
                    chip.waitingForRise = false;
                    readSinceWake = false;
                    index.fill(0x1234);
                    load();
                }
            }
        } else return bad();
        if (read) readSinceWake = true;
        if (inject) {
            if (cut->lose) {
                result = outcome(Code::LengthMismatch, Clock::Possible);
                result.sent = read ? 0 : width();
            }
            if (cut->release) releaseFault = true;
            if (cut->late) chip.bus.nowUs = deadline;
            if (cut->reset) ++chip.generation;
            cut.reset();
        }
        return result;
    }

    Word eepromStatus{}, miWord{};

    lan925x::ParallelPort port() {
        return {this,
            [](void* ctx, const Profile&, const Cycle& c, std::int64_t d) {
                return static_cast<ParallelModel*>(ctx)->latch(c, d);
            },
            [](void* ctx, const Profile&, const Cycle& c, std::uint16_t& sample, std::int64_t d) {
                return static_cast<ParallelModel*>(ctx)->data(c, true, sample, d);
            },
            [](void* ctx, const Profile&, const Cycle& c, std::int64_t d) {
                std::uint16_t ignored{};
                return static_cast<ParallelModel*>(ctx)->data(c, false, ignored, d);
            },
            [](void* ctx, const Profile&, const Cycle&, std::int64_t) {
                auto& model = *static_cast<ParallelModel*>(ctx);
                model.chip.bus.advance(1);
                if (model.releaseFault) {
                    model.releaseFault = false;
                    auto result = outcome(Code::CleanupError, Clock::Possible);
                    result.cleanupError = -52;
                    result.open.busNotReleased = true;
                    return result;
                }
                model.isolate();
                return outcome(Code::Success, Clock::Possible);
            },
            [](void* ctx) {
                auto& chip = static_cast<ParallelModel*>(ctx)->chip;
                return lan925x::SpiObservation{chip.bus.nowUs, chip.generation};
            }, 1};
    }
};

} // namespace fixture
