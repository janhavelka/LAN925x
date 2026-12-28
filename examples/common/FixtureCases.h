#pragma once

#include <LAN925x/Controller.h>

#include <array>
#include <cstdint>
#include <iterator>
#include <limits>
#include <optional>
#include <string_view>

namespace lan925x::examples {

enum class Effect { Cached, Passive, Consuming, Reversible, Disruptive, ManagedRead };
enum class Parts { All, Lan9253And54 };
enum class Equipment { None, Spi, TestPeer, ExclusiveRam, ResetIsolation };
enum class CaseId { Resources, Startup, Irq, Timer, FreeRun, Link, Diagnostics, PdiError,
                    ConsumeAl, Scratch, DigitalReset, Probe, Field, Phy, Events, Clock, Eeprom };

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
    unsigned maxCalls; // Per sample, including failed attempts. See Record for a batch.
    std::int64_t budgetUs;
    std::string_view expected;
    SpiPdi pdi{SpiPdi::Compatibility};
};

// Allow multiple busy observations before idle. Each additional status
// poll costs one direct frame or four exchanges with a single CMD poll.
inline constexpr std::uint16_t miPolls = 32, eepromPolls = 256;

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
     true, {}, 7, 4000, "One digital reset, BYTE_TEST and READY return, access closes"},
    {CaseId::Probe, "probe", Parts::All, Effect::Passive, Equipment::Spi, false, {}, 5, 2000,
     "Host ID and exact design revision, no access grant"},
    {CaseId::Field, "field", Parts::All, Effect::Passive, Equipment::Spi, true, {}, 4, 2000,
     "Masked SM Status at the selected manager index"},
    {CaseId::Phy, "phy", Parts::All, Effect::ManagedRead, Equipment::TestPeer, true, {},
     (39u + miPolls) * 4, 4000,
     "Integrated PHY identifier MSB, restored MI selectors and data, claim released"},
    {CaseId::Events, "events", Parts::All, Effect::Passive, Equipment::Spi, true, {}, 8, 2000,
     "AL event request after mask sample, no acknowledgement"},
    {CaseId::Clock, "clock", Parts::All, Effect::Passive, Equipment::Spi, true, {}, 8, 2000,
     "Latched 64-bit copy of System Time in ns"},
    {CaseId::Eeprom, "eeprom", Parts::All, Effect::ManagedRead, Equipment::TestPeer, true, {},
     (22u + eepromPolls) * 4, 4000,
     "External EEPROM window at a word address after verified release"}
};

// Keep the names, ownership and budgets shared. On 82h each core
// field takes one frame. Discovery and diagnostics also read host words.
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
inline constexpr auto directCases = [] {
    std::array<Case, std::size(cases)> result{};
    for (std::size_t i = 0; i < result.size(); ++i) {
        auto& c = result[i];
        c = cases[i];
        c.parts = Parts::Lan9253And54;
        c.pdi = SpiPdi::Direct;
        switch (c.id) {
        case CaseId::Startup: c.maxCalls = 5 + 13; break;
        case CaseId::Diagnostics:
        case CaseId::PdiError: c.maxCalls = 2 + 32; break;
        case CaseId::Link: case CaseId::ConsumeAl: case CaseId::Scratch:
        case CaseId::Field: case CaseId::Phy: case CaseId::Events:
        case CaseId::Clock: case CaseId::Eeprom: c.maxCalls /= 4; break;
        case CaseId::Resources: case CaseId::Probe: case CaseId::Irq:
        case CaseId::Timer: case CaseId::FreeRun: case CaseId::DigitalReset: break;
        }
    }
    return result;
}();
#endif

inline const Case* findCase(std::string_view name, SpiPdi pdi = SpiPdi::Compatibility) noexcept {
    for (std::size_t i = 0; i < std::size(cases); ++i) {
        if (cases[i].name != name) continue;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
        if (pdi == SpiPdi::Direct) return &directCases[i];
#endif
        if (pdi == SpiPdi::Compatibility) return &cases[i];
    }
    return nullptr;
}

enum class Source { Model, Fixture, Console };
enum class Outcome { Blocked, Skipped, Cached, Simulated, Measured, Cancelled, Failed, Console };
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
    bool miiAssigned{}, eepromAssigned{};
    std::uint32_t eepromWords{};
};

// A batch shares one deadline. Publish samples only on complete success.
using Samples = std::array<std::uint32_t, 8>;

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
    std::optional<std::uint16_t> escAddress{}; // Core target, distinct from host registers.
    std::optional<std::uint32_t> lastCommand{};
    CoreEffect controlRead{};
    Restore restore{};
    std::optional<std::uint32_t> original{}, value{};
    bool advanceGeneration{};
    std::uint32_t maxCalls{}; // Total over the entire request, including a batch.
    std::uint32_t index{}, high{};
    std::uint8_t bytes{};
    CoreEffect claim{}, command{}, release{}, addressWrite{};
    bool selectorsRestored{};
};

class FixtureCases {
public:
    FixtureCases(CaseBus& bus, Source source, SpiPort port, Setup setup) noexcept
        : bus_(bus), source_(source), port_(port), setup_(setup),
          chip_(casePort(), setup.profile, setup.board) {}

    // Same owner only. Cancellation takes effect between complete operations.
    void cancel() noexcept { cancelled_ = true; }
    const Setup& setup() const noexcept { return setup_; }
    Source source() const noexcept { return source_; }

    // Declare initialized, exclusive scratch anew for this run. Reset leaves RAM undefined.
    [[nodiscard]] Record run(std::string_view name, Effect requested, Range exclusiveUserRam = {},
                             std::uint32_t index = 0, unsigned count = 1, Samples* samples = nullptr) noexcept {
        Record r{};
        r.index = index;
        r.test = findCase(name, setup_.profile.pdi);
        r.part = setup_.profile.device;
        if (!r.test) return findCase(name) ? block(r, Reason::Declaration) : skip(r, Reason::UnknownCase);
        if (bus_.active) return block(r, Reason::Busy);
        if (source_ != Source::Model && source_ != Source::Fixture && source_ != Source::Console)
            return block(r, Reason::Declaration);
        const auto& c = *r.test;
        if (requested != c.effect) return block(r, Reason::EffectMismatch);
        const auto* part = capabilities(r.part);
        if (!part || (c.pdi == SpiPdi::Direct && r.part == Device::Lan9252))
            return block(r, Reason::Declaration);
        if (!count || count > Samples{}.size() ||
            (count > 1 && (c.id != CaseId::FreeRun && c.id != CaseId::Field)))
            return block(r, Reason::Range);
        r.maxCalls = count * c.maxCalls;
        if (c.id == CaseId::Field) {
            if (index >= part->syncManagers) return block(r, Reason::Range);
        } else if (c.id == CaseId::Phy) {
            if (index >= part->integratedPhys) return block(r, Reason::Range);
            if (!setup_.miiAssigned) return block(r, Reason::Equipment);
        } else if (c.id == CaseId::Eeprom) {
            if (!setup_.eepromAssigned) return block(r, Reason::Equipment);
            const auto words = setup_.eepromWords;
            const auto bytes = setup_.board.addressBytes;
            if (!((bytes == 1 && words >= 64 && words <= 1024) ||
                  (bytes == 2 && words >= 2048 && words <= 262144)))
                return block(r, Reason::Declaration);
            if (index >= words || words - index < (r.part == Device::Lan9252 ? 2u : 4u))
                return block(r, Reason::Range);
        } else if (index) return block(r, Reason::Range);
        if (c.parts == Parts::Lan9253And54 && r.part == Device::Lan9252)
            return skip(r, Reason::Unsupported);
        if (c.id == CaseId::Resources) {
            r.value = part->processRamBytes;
            r.outcome = Outcome::Cached;
            return r;
        }
        if (bus_.stopped) return block(r, Reason::Stopped);
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
        if (setup_.profile.lanes != LaneFormat::Serial) return block(r, Reason::Declaration);
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        // The passive startup case has no authorization to write SETCFG.
        if (setup_.profile.setConfig || setup_.profile.segments) return block(r, Reason::Declaration);
#endif
        if (!port_.observe || !port_.exchange || port_.maxBytes < (c.pdi == SpiPdi::Direct ? 9u : hostReadBytes(setup_.profile)) ||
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
        execute(r, c, count, samples);
        bus_.active = false;
        return r;
    }

private:
    CaseBus& bus_;
    Source source_;
    bool observed_{}, entryPending_{}, cancelled_{};
    SpiPort port_;
    Setup setup_;
    SpiObservation last_{};
    Controller chip_;

    // Share the entry sample with state() or discovery. The controller takes
    // a fresh admission sample before CS. Keep its final sample for the
    // monotonicity check when publishing the case, including after cleanup.
    SpiPort casePort() noexcept {
        SpiPort wrapped{this, port_.maxBytes, [](void* context) {
            auto& self = *static_cast<FixtureCases*>(context);
            if (self.entryPending_) self.entryPending_ = false;
            else self.last_ = self.port_.observe(self.port_.context);
            return self.last_;
        }, [](void* context, const std::uint8_t* tx, std::uint8_t* rx, std::size_t n, std::int64_t until) {
            const auto& port = static_cast<FixtureCases*>(context)->port_;
            return port.exchange(port.context, tx, rx, n, until);
        }};
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
        wrapped.beckhoff = port_.beckhoff;
#endif
        return wrapped;
    }

    static Record block(Record& r, Reason reason) noexcept {
        r.reason = reason;
        return r;
    }

    static Record skip(Record& r, Reason reason) noexcept {
        r.outcome = Outcome::Skipped;
        return block(r, reason);
    }

    void execute(Record& r, const Case& c, unsigned count, Samples* samples) noexcept {
        const auto start = port_.observe(port_.context);
        r.generation = start.generation;
        // Startup can recover chip access, but cannot renew a peer assignment.
        if (observed_ && start.generation != last_.generation)
            setup_.miiAssigned = setup_.eepromAssigned = false;
        observed_ = true;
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
        Samples batch{};
        for (unsigned i = 0; i < count && !cancelled_; ++i) {
            r.value.reset();
            perform(r, c);
            if (r.reason != Reason::None || cancelled_) break;
            if (!r.value) { r.reason = Reason::Mismatch; break; }
            batch[i] = *r.value;
        }
        const auto end = port_.observe(port_.context);
        if (end.generation != start.generation || r.detail.attempt.generationChanged)
            r.reason = Reason::Generation;
        else if (r.detail.attempt.invalidTime || end.nowUs < last_.nowUs || end.nowUs >= r.deadlineUs)
            r.reason = Reason::Clock;
        if (r.advanceGeneration || r.reason == Reason::Generation)
            setup_.miiAssigned = setup_.eepromAssigned = false;
        last_ = end;
        if (r.reason != Reason::None) {
            r.value.reset();
            r.high = r.bytes = 0;
            if (r.restore == Restore::Verified) r.restore = Restore::Unverified;
            r.outcome = Outcome::Failed;
            // A positive refusal of the very first exchange leaves the bus usable.
            const auto& d = r.detail;
            const bool refused = r.reason == Reason::Operation && r.calls == 1 &&
                d.code == OperationCode::TransferError && d.attempt.clocks == ClockActivity::NotStarted &&
                !d.deviceEffectPossible && !d.open.busNotReleased && !d.open.transferNotRetired &&
                !d.attempt.invalidTime && !d.attempt.generationChanged;
            if (!refused) bus_.stopped = true;
        } else if (cancelled_) {
            if (count > 1) r.value.reset();
            r.outcome = Outcome::Cancelled;
        } else {
            if (samples) *samples = batch;
            r.outcome = source_ == Source::Fixture ? Outcome::Measured :
                        source_ == Source::Console ? Outcome::Console : Outcome::Simulated;
        }
    }

    static bool record(Record& r, const OperationResult& detail) noexcept {
        r.detail = detail;
        r.calls += detail.attempts;
        if (detail.code == OperationCode::Success && detail.attempts <= r.test->maxCalls &&
            r.calls <= r.maxCalls) return true;
        r.reason = Reason::Operation;
        return false;
    }

    void perform(Record& r, const Case& c) noexcept {
        const auto until = r.deadlineUs;
        switch (c.id) {
        case CaseId::Resources: break; // Served without a clock sample.
        case CaseId::Probe: {
            const auto result = chip_.probeHost(until, 2);
            if (record(r, result.detail)) r.value = result.value;
            break;
        }
        case CaseId::Field: {
            const auto result = chip_.readField(EscRegister::SmStatus, until, 1, r.index);
            if (result.target) r.escAddress = result.target->address;
            r.lastCommand = result.lastCommand;
            if (record(r, result.detail)) r.value = result.value;
            break;
        }
        case CaseId::Events: {
            Controller::EventRegisters work(chip_);
            auto result = work.startPoll(until, 1);
            while (result.detail.code == OperationCode::Pending) result = work.check();
            const auto target = registerInfo(r.part, c.pdi, result.target);
            if (target) r.escAddress = target->address;
            r.lastCommand = result.lastCommand;
            if (record(r, result.detail) && result.al) r.value = result.al->request;
            break;
        }
        case CaseId::Clock: {
            Controller::DcRead work(chip_);
            auto result = work.start(DcSource::System, until, 1);
            while (result.detail.code == OperationCode::Pending) result = work.check();
            r.escAddress = result.address;
            r.lastCommand = result.lastCommand;
            r.command = result.snapshotRead;
            if (record(r, result.detail) && result.sample) {
                if (auto t = std::get_if<SystemTime<std::uint64_t>>(&result.sample->value)) {
                    r.value = static_cast<std::uint32_t>(t->ns);
                    r.high = static_cast<std::uint32_t>(t->ns >> 32);
                    r.bytes = 8;
                }
            }
            break;
        }
        case CaseId::Phy: {
            Controller::Mii work(chip_);
            auto result = work.startRead(r.index ? MiiPhy::B : MiiPhy::A, 2, until, miPolls, 1);
            while (result.detail.code == OperationCode::Pending) result = work.check();
            r.escAddress = result.address;
            r.lastCommand = result.lastCommand;
            r.claim = result.claim;
            r.command = result.read;
            r.release = result.release;
            r.selectorsRestored = result.restored;
            if (record(r, result.detail)) r.value = result.data;
            break;
        }
        case CaseId::Eeprom: {
            Controller::EepromRead work(chip_);
            auto result = work.start(r.index, setup_.eepromWords, until, eepromPolls, 1);
            while (result.detail.code == OperationCode::Pending) result = work.check();
            r.escAddress = result.address;
            r.lastCommand = result.lastCommand;
            r.claim = result.claim;
            r.command = result.command;
            r.release = result.release;
            r.addressWrite = result.addressWrite;
            if (record(r, result.detail) && result.data) {
                r.bytes = result.windowBytes;
                std::uint64_t window{};
                for (unsigned i = 0; i < r.bytes; ++i)
                    window |= std::uint64_t{(*result.data)[i]} << (8 * i);
                r.value = static_cast<std::uint32_t>(window);
                r.high = static_cast<std::uint32_t>(window >> 32);
            }
            break;
        }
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
            const auto path = c.pdi == SpiPdi::Direct ? RegisterPath::EscDirect : RegisterPath::EscCsr;
            if (target.path == path) r.escAddress = target.address;
            r.lastCommand = result.lastCommand;
            if (!record(r, result.detail)) return;
            if (c.id == CaseId::PdiError) {
                if (auto error = result.snapshot.pdiError()) r.value = error->raw;
            } else {
                for (const auto& sample : result.snapshot.samples)
                    if (sample.path == path && sample.address == 0x220 &&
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
        // Reserve all remaining clocks before modifying RAM. On 82h
        // allow nine bytes per read, seven per write and two ticks per
        // posted write. Both checks precede both writes.
        const auto room = [&](unsigned frames) {
            const auto hz = setup_.profile.clockHz;
            const bool direct = r.test->pdi == SpiPdi::Direct;
            const auto bytes = direct ? 9 * (frames - 2) + 2 * 7 :
                static_cast<std::int64_t>(hostReadBytes(setup_.profile)) * frames;
            const auto wireUs = (bytes * 8'000'000 + hz - 1) / hz + (direct ? 4 : 0);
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
