#pragma once

#include <LAN925x/Controller.h>

#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>

namespace lan925x::examples {

enum class Effect { Cached, Passive, Consuming, Reversible, Disruptive };
enum class Parts { All, Lan9253And54 };
enum class Equipment { None, Spi, TestPeer, ExclusiveRam, ResetIsolation };
enum class CaseId { Resources, Startup, Irq, Timer, FreeRun, Link, Diagnostics, PdiError,
                    ConsumeAl, Scratch, DigitalReset };

struct Range {
    std::uint32_t address{}, bytes{};
};

struct Case {
    CaseId id;
    std::string_view name;
    Parts parts;
    Effect effect;
    Equipment equipment;
    bool needsStartup;
    Range scratch;
    unsigned maxCalls; // Exchange callbacks, including failed attempts.
    std::int64_t budgetUs;
    std::string_view expected;
    SpiPdi pdi{SpiPdi::Compatibility};
};

// All live cases need verified four-wire routing and external EEPROM.
// Passive permits CSR read commands, a wake cycle and PDI watchdog reload.
inline constexpr Case cases[]{
    {CaseId::Resources, "resources", Parts::All, Effect::Cached, Equipment::None, false, {}, 0, 0,
     "Declared part's process RAM capacity in bytes"},
    {CaseId::Startup, "startup", Parts::All, Effect::Passive, Equipment::Spi, false, {}, 57, 2000,
     "Host, straps, loaded configuration and resources match, EEPROM idle"},
    {CaseId::Irq, "irq", Parts::All, Effect::Passive, Equipment::Spi, true, {}, 3, 2000,
     "IRQ configuration, enable and raw status sampled without clearing"},
    {CaseId::Timer, "timer", Parts::All, Effect::Passive, Equipment::Spi, true, {}, 3, 2000,
     "Timer load, count and pending state sampled without clearing"},
    {CaseId::FreeRun, "free-run", Parts::All, Effect::Passive, Equipment::Spi, true, {}, 1, 2000,
     "One free-running counter sample in ticks"},
    {CaseId::Link, "link", Parts::All, Effect::Passive, Equipment::Spi, true, {}, 20, 2000,
     "Station, alias and link status for the declared port layout"},
    {CaseId::Diagnostics, "diagnostics", Parts::All, Effect::Passive, Equipment::Spi, true, {}, 130, 4000,
     "Complete passive snapshot with raw AL request, no acknowledgements"},
    {CaseId::PdiError, "pdi-error", Parts::Lan9253And54, Effect::Passive, Equipment::Spi, true, {}, 130, 4000,
     "Raw PDI error byte from a complete snapshot"},
    {CaseId::ConsumeAl, "consume-al", Parts::All, Effect::Consuming, Equipment::TestPeer, true, {}, 4, 2000,
     "One AL Control word. May release a pending request with Device Emulation off"},
    {CaseId::Scratch, "scratch", Parts::All, Effect::Reversible, Equipment::ExclusiveRam, true,
     {0x0FFC, 4}, 20, 2000, "Inverted User RAM word and original both read back"},
    {CaseId::DigitalReset, "digital-reset", Parts::All, Effect::Disruptive, Equipment::ResetIsolation,
     true, {}, 7, 4000, "One digital reset, BYTE_TEST and READY return, access closes"}
};

inline const Case* findCase(std::string_view name) noexcept {
    for (const auto& c : cases) if (name == c.name) return &c;
    return nullptr;
}

enum class Source { Model, Fixture };
enum class Outcome { Blocked, Skipped, Cached, Simulated, Measured, Cancelled, Failed };
enum class Reason { None, UnknownCase, Unsupported, Busy, Stopped, Declaration, Pins, Equipment,
                    Range, EffectMismatch, NotReady, Generation, Clock, Operation, Mismatch };
enum class Restore { None, Unverified, Verified };

// One serialized owner shares this state across all chips on the bus.
struct CaseBus {
    bool active{}, stopped{};
};

struct Setup {
    SpiProfile profile{};
    StartupBoard board{};
    bool pinsVerified{}, pinConflict{};
    bool isolatedPeer{}, resetIsolated{};
};

// Keep the returned record even after cancellation. A lost write or consume
// cannot be reconstructed by starting the case again.
struct Record {
    const Case* test{};
    Device part{};
    Outcome outcome{Outcome::Blocked};
    Reason reason{};
    std::uint32_t generation{}, calls{};
    std::int64_t deadlineUs{};
    OperationResult detail{}; // Terminal operation, including native errors and all open flags.
    std::optional<std::uint16_t> escAddress{}; // Indirect target, distinct from CMD/DATA.
    std::optional<std::uint32_t> lastCommand{};
    CoreEffect controlRead{};
    Restore restore{};
    std::optional<std::uint32_t> original{}, value{};
    bool advanceGeneration{};
};

class FixtureCases {
public:
    FixtureCases(CaseBus& bus, Source source, SpiPort port, Setup setup) noexcept
        : bus_(bus), source_(source), port_(port), setup_(setup),
          chip_(casePort(), setup.profile, setup.board) {}

    // Same owner only. Cancellation takes effect between complete operations.
    void cancel() noexcept { cancelled_ = true; }

    // Declare initialized, exclusive scratch anew for this run. Reset leaves RAM undefined.
    [[nodiscard]] Record run(std::string_view name, Effect requested, Range exclusiveUserRam = {}) noexcept {
        Record r{};
        r.test = findCase(name);
        r.part = setup_.profile.device;
        if (!r.test) return skip(r, Reason::UnknownCase);
        if (bus_.active) return block(r, Reason::Busy);
        if (source_ != Source::Model && source_ != Source::Fixture) return block(r, Reason::Declaration);
        const auto& c = *r.test;
        if (requested != c.effect) return block(r, Reason::EffectMismatch);
        const auto* part = capabilities(r.part);
        if (!part || setup_.profile.pdi != c.pdi) return block(r, Reason::Declaration);
        if (c.parts == Parts::Lan9253And54 && r.part == Device::Lan9252)
            return skip(r, Reason::Unsupported);
        if (c.id == CaseId::Resources) {
            r.value = part->processRamBytes;
            r.outcome = Outcome::Cached;
            return r;
        }
        if (bus_.stopped) return block(r, Reason::Stopped);
        if (!port_.observe || !port_.exchange || port_.maxBytes < hostReadBytes(setup_.profile) ||
            !StartupRecipe(setup_.profile, setup_.board, 1).next())
            return block(r, Reason::Declaration);
        if (!setup_.pinsVerified || setup_.pinConflict) return block(r, Reason::Pins);
        if ((c.equipment == Equipment::TestPeer && !setup_.isolatedPeer) ||
            (c.equipment == Equipment::ResetIsolation && !setup_.resetIsolated))
            return block(r, Reason::Equipment);
        if (c.equipment == Equipment::ExclusiveRam &&
            (exclusiveUserRam.address != c.scratch.address ||
             exclusiveUserRam.bytes != c.scratch.bytes)) return block(r, Reason::Range);

        bus_.active = true;
        cancelled_ = false;
        execute(r, c);
        bus_.active = false;
        return r;
    }

private:
    CaseBus& bus_;
    Source source_;
    SpiPort port_;
    Setup setup_;
    SpiObservation last_{};
    bool entryPending_{};
    Controller chip_;
    bool cancelled_{};

    // Share the entry sample with state() or discovery. The controller takes
    // a fresh admission sample before CS. Keep its final sample for the
    // monotonicity check when publishing the case, including after cleanup.
    SpiPort casePort() noexcept {
        return {this, port_.maxBytes, [](void* context) {
            auto& self = *static_cast<FixtureCases*>(context);
            if (self.entryPending_) self.entryPending_ = false;
            else self.last_ = self.port_.observe(self.port_.context);
            return self.last_;
        }, [](void* context, const std::uint8_t* tx, std::uint8_t* rx, std::size_t n, std::int64_t until) {
            const auto& port = static_cast<FixtureCases*>(context)->port_;
            return port.exchange(port.context, tx, rx, n, until);
        }};
    }

    static Record block(Record& r, Reason reason) noexcept {
        r.reason = reason;
        return r;
    }

    static Record skip(Record& r, Reason reason) noexcept {
        r.outcome = Outcome::Skipped;
        return block(r, reason);
    }

    void execute(Record& r, const Case& c) noexcept {
        const auto start = port_.observe(port_.context);
        r.generation = start.generation;
        if (start.nowUs < last_.nowUs || start.nowUs > (std::numeric_limits<std::int64_t>::max)() - c.budgetUs) {
            r.reason = Reason::Clock;
            bus_.stopped = true;
            return;
        }
        last_ = start;
        entryPending_ = true;
        r.deadlineUs = start.nowUs + c.budgetUs;
        if (c.needsStartup && chip_.state() != AccessState::Ready) {
            r.reason = Reason::NotReady;
            return;
        }
        if (!cancelled_) perform(r, c);
        const auto end = port_.observe(port_.context);
        if (end.generation != start.generation || r.detail.attempt.generationChanged)
            r.reason = Reason::Generation;
        else if (r.detail.attempt.invalidTime || end.nowUs < last_.nowUs || end.nowUs >= r.deadlineUs)
            r.reason = Reason::Clock;
        last_ = end;
        if (r.reason != Reason::None) {
            r.value.reset();
            if (r.restore == Restore::Verified) r.restore = Restore::Unverified;
            r.outcome = Outcome::Failed;
            // A positive refusal of the very first exchange leaves the bus usable.
            const auto& d = r.detail;
            const bool refused = r.reason == Reason::Operation && r.calls == 1 &&
                d.code == OperationCode::TransferError && d.attempt.clocks == ClockActivity::NotStarted &&
                !d.deviceEffectPossible && !d.open.busNotReleased && !d.open.transferNotRetired &&
                !d.attempt.invalidTime && !d.attempt.generationChanged;
            if (!refused) bus_.stopped = true;
        } else if (cancelled_) r.outcome = Outcome::Cancelled;
        else r.outcome = source_ == Source::Fixture ? Outcome::Measured : Outcome::Simulated;
    }

    static bool record(Record& r, const OperationResult& detail) noexcept {
        r.detail = detail;
        r.calls += detail.attempts;
        if (detail.code == OperationCode::Success && r.calls <= r.test->maxCalls) return true;
        r.reason = Reason::Operation;
        return false;
    }

    void perform(Record& r, const Case& c) noexcept {
        const auto until = r.deadlineUs;
        switch (c.id) {
        case CaseId::Resources: break; // Served without a clock sample.
        case CaseId::Startup: {
            const auto result = chip_.startup(until, {2, 1, 1});
            if (result.target) r.escAddress = result.target->address;
            r.lastCommand = result.lastCommand;
            if (record(r, result.detail)) r.value = result.validation.eepromStatus;
            break;
        }
        case CaseId::Irq: {
            const auto result = chip_.readIrq(until);
            if (record(r, result.detail) && result.snapshot) r.value = result.snapshot->status;
            break;
        }
        case CaseId::Timer: {
            const auto result = chip_.readTimer(until);
            if (record(r, result.detail) && result.snapshot) r.value = result.snapshot->count;
            break;
        }
        case CaseId::FreeRun: {
            const auto result = chip_.readFreeRun(until);
            if (record(r, result.detail) && result.sample) r.value = result.sample->ticks;
            break;
        }
        case CaseId::Link: {
            const auto result = chip_.readLink(until, 1);
            recordAlDl(r, result);
            if (record(r, result.detail) && result.link) r.value = result.link->dlStatus;
            break;
        }
        case CaseId::Diagnostics:
        case CaseId::PdiError: {
            Controller::Diagnostics work(chip_);
            auto result = work.startSnapshot(until, 1);
            while (result.detail.code == OperationCode::Pending) result = work.check();
            const auto& target = result.snapshot.samples[result.index];
            if (target.path == RegisterPath::EscCsr) r.escAddress = target.address;
            r.lastCommand = result.lastCommand;
            if (!record(r, result.detail)) return;
            if (c.id == CaseId::PdiError) {
                if (auto error = result.snapshot.pdiError()) r.value = error->raw;
            } else {
                for (const auto& sample : result.snapshot.samples)
                    if (sample.path == RegisterPath::EscCsr && sample.address == 0x220 &&
                        sample.state == DiagnosticState::Observed) r.value = sample.raw;
            }
            break;
        }
        case CaseId::ConsumeAl: {
            const auto result = chip_.consumeAlControl(until, 1);
            recordAlDl(r, result);
            if (record(r, result.detail)) r.value = result.control;
            break;
        }
        case CaseId::Scratch: return scratch(r, c.scratch.address - 0xF80u);
        case CaseId::DigitalReset: {
            Controller::Reset work(chip_);
            auto result = work.start(ResetScope::Digital, until, 2);
            while (result.detail.code == OperationCode::Pending) result = work.check();
            r.advanceGeneration = result.detail.code == OperationCode::Success ||
                                  result.detail.deviceEffectPossible;
            if (record(r, result.detail)) r.value = result.sample;
            break;
        }
        }
        if (r.reason == Reason::None && !r.value) r.reason = Reason::Mismatch;
    }

    static void recordAlDl(Record& r, const AlDlResult& result) noexcept {
        const auto target = registerInfo(r.part, r.test->pdi, result.target);
        if (target) r.escAddress = target->address;
        r.lastCommand = result.lastCommand;
        r.controlRead = result.controlRead;
    }

    void scratch(Record& r, std::size_t index) noexcept {
        // All writes fit in one host read frame. Reserve wire time for the
        // full sequence, then check again before risking a modified word.
        const auto room = [&](unsigned frames) {
            const auto hz = setup_.profile.clockHz;
            const auto bytes = static_cast<std::int64_t>(hostReadBytes(setup_.profile)) * frames;
            const auto wireUs = (bytes * 8'000'000 + hz - 1) / hz;
            if (r.deadlineUs - last_.nowUs > wireUs) return true;
            r.reason = Reason::Clock;
            return false;
        };
        if (!room(r.test->maxCalls)) return;
        r.escAddress = static_cast<std::uint16_t>(r.test->scratch.address);
        const auto read = [&]() -> std::optional<std::uint32_t> {
            const auto result = chip_.readUserRam(index, 4, r.deadlineUs, 1);
            r.lastCommand = result.lastCommand;
            if (!record(r, result.detail)) return std::nullopt;
            if (!result.value) r.reason = Reason::Mismatch;
            return result.value;
        };
        const auto write = [&](std::uint32_t word) {
            const auto result = chip_.writeUserRam(index, 4, word, r.deadlineUs, 1);
            r.lastCommand = result.lastCommand;
            return record(r, result.detail);
        };
        r.original = read();
        if (!r.original || cancelled_ || !room(r.test->maxCalls - r.calls)) return;
        r.restore = Restore::Unverified;
        const auto pattern = ~*r.original;
        if (!write(pattern)) return;
        if (!cancelled_) {
            r.value = read();
            if (!r.value) return;
            if (*r.value != pattern) {
                r.reason = Reason::Mismatch;
                return; // Cannot assume exclusive ownership any more.
            }
        }
        // A confirmed change still needs cleanup on cooperative cancellation.
        if (!write(*r.original)) return;
        const auto restored = read();
        if (restored == r.original) r.restore = Restore::Verified;
        else if (restored) r.reason = Reason::Mismatch;
    }
};

} // namespace lan925x::examples
