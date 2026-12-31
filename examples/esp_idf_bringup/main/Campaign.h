#pragma once

#include "Exerciser.h"
#include "StartupCapture.h"
#include <cstdio>

namespace bringup {

enum class Action {
    Disabled, Probe, Reject, Startup, UserRam, Fifo, Alias, Range, Al, Manager, Remap,
    Repeat, Launch, Monitor, Refresh, IrqClock, Rollover, Difference, Latch, Pulse, ClockWrite,
    Start, Extension, FreeRun, Timer, Pin, Link, WrongPort, Eeprom, Load, Reset, Fault, Cut, Option
};

struct Trial {
    Action action{};
    unsigned a{}, b{}, c{};
};

struct Settings {
    lan925x::PinPackage package;
    std::uint8_t outputs, drains;
    unsigned samples, periodUs, deadlineUs;
    unsigned busUs{}, cpuUs{};
};

// Only the ordinal selects a compiled request. Never accept addresses,
// pin settings, payloads or opcodes on the console.
template<std::size_t N>
unsigned selectTrial(std::string_view input, std::uint32_t firmware, std::uint64_t boot,
                     const Trial (&table)[N]) {
    if (!boot || !firmware) return 0;
    for (unsigned i = 0; i < N; ++i) {
        if (table[i].action == Action::Disabled) continue;
        char line[64]{};
        std::snprintf(line, sizeof line, "%lu %llu %u CONFIRM", static_cast<unsigned long>(firmware),
                      static_cast<unsigned long long>(boot), i+1);
        if (input == line) return i+1;
    }
    return 0;
}

namespace campaign {
using namespace lan925x;
using Code = OperationCode;
using Byte = std::uint8_t;

template<class Work, class Result>
Result finish(Work& work, Result r) {
    while (r.detail.code == Code::Pending) r = work.check();
    return r;
}

// Refusal controls run on this port. Even an unexpected acceptance can only
// reach these failing callbacks, never the physical bus.
struct SilentPort {
    unsigned calls{};
    static SpiObservation observe(void* p) {
        ++static_cast<SilentPort*>(p)->calls;
        return {};
    }
    SpiPort spi(const Board& board) {
        SpiPort port{this,capacity,observe,
            [](void* p, const std::uint8_t*, std::uint8_t*, std::size_t, std::int64_t) {
                ++static_cast<SilentPort*>(p)->calls;
                return SpiTransfer{0,0,-1,0,ClockActivity::NotStarted};
            }};
#if LAN925X_ENABLE_BECKHOFF_SPI
        port.beckhoff = board.beckhoff;
#else
        (void)board;
#endif
        return port;
    }
#if LAN925X_ENABLE_BECKHOFF_SPI
    OperationResult wrongInterface(const Board& board) {
        auto profile = board.profile;
        profile.pdi = SpiPdi::Compatibility;
        profile.mode = 0;
        return probeHost(profile,spi(board),60000,4).detail;
    }
#endif
#if LAN925X_ENABLE_EEPROM_EMULATION
    EmulationPortSwitch change() {
        return {this,[](void* p, bool, std::int64_t) {
            ++static_cast<SilentPort*>(p)->calls;
            return OperationResult{Code::TransferError};
        }};
    }
#if LAN925X_ENABLE_PARALLEL_BUS
    ParallelPort parallel() {
        const auto fail = [](void* p, const ParallelProfile&, const ParallelCycle&, std::int64_t) {
            ++static_cast<SilentPort*>(p)->calls;
            return OperationResult{Code::TransferError};
        };
        return {this,fail,
            [](void* p, const ParallelProfile&, const ParallelCycle&, std::uint16_t&, std::int64_t) {
                ++static_cast<SilentPort*>(p)->calls;
                return OperationResult{Code::TransferError};
            },fail,fail,observe,200};
    }
#endif
#endif
};

// The mask and bits both name GPIO1, so with output pair 0 enabled and no MII
// only the missing connection of GPIO1 can refuse the request.
inline OperationResult secondGpo(Controller& chip, GpioRouting route, std::int64_t until) {
    Controller::PinFunctions pins(chip);
    return finish(pins,pins.startGpo(route,2,2,until,4)).detail;
}

inline void bytes(const Byte* data, unsigned length) {
    std::printf("data ");
    for (unsigned i = 0; i < length; ++i) std::printf("%02x", unsigned(data[i]));
    std::puts("");
}

inline OperationResult fifo(Controller& chip, unsigned address, unsigned length, bool write,
                            std::int64_t until, bool exportData = true, bool cut = false) {
    Byte data[257]{};
    if (!length || length > sizeof data) return {};
    const auto pattern = [&](unsigned i) { return Byte(address + i * 17 + 31 * (address >> 12)); };
    if (write) for (unsigned i = 0; i < length; ++i) data[i] = pattern(i);
    const auto direction = write ? SmDirection::PdiWrite : SmDirection::PdiRead;
    const auto range = address >= 8192 ? FifoWindow::ExtendedUnverified : FifoWindow::Lower;
    ScratchWindow window{address, length, direction, range};
    RamSpan span{address, length, {write ? nullptr : data, write ? data : nullptr, length}};
    Controller::FifoRead reader(chip);
    Controller::FifoWrite writer(chip);
    auto result = write ? writer.startScratch(window, span, until, 16)
                        : reader.startScratch(window, span, until, 16);
    while (result.detail.code == Code::Pending) {
        // Even a missed supervisor trigger must not let a second burst or
        // a diagnostic through. Abandon the live engine and fail the trial.
        if (cut && result.hostWords) {
            result.detail.code = Code::Invalidated;
            return result.detail;
        }
        result = write ? writer.check() : reader.check();
    }
    if (result.detail.code == Code::Success) {
        if (exportData) bytes(data, length);
        else if (!write) {
            for (unsigned i = 0; i < length; ++i) {
                if (data[i] != pattern(i)) {
                    result.detail.code = Code::ConfigurationMismatch;
                    break;
                }
            }
        }
    }
    return result.detail;
}

template<class Delay>
OperationResult handoff(Controller& chip, Trial trial, std::int64_t until, Delay wait) {
    const auto sm = chip.readManager(0, until, 4);
    if (!sm.manager) return sm.detail;
    const auto map = chip.readFmmu(0, until, 4);
    if (!map.fmmu) return map.detail;
    const auto& f = *map.fmmu;
    const auto& span = sm.manager->span;
    const bool sending = trial.b != 0;
    const bool mailbox = trial.a != 0;
    std::printf("map %lu %u %u %lu %lu %u %u\n", static_cast<unsigned long>(f.logicalStart),
                unsigned(f.physicalStart), unsigned(f.length), static_cast<unsigned long>(span.start),
                static_cast<unsigned long>(span.length), unsigned(span.direction), unsigned(span.mode));
    if (!f.enabled || f.logicalStart != 8192 || f.physicalStart != 4096 || f.length != 16 ||
        f.logicalStartBit || f.logicalStopBit != 7 || f.physicalStartBit ||
        f.ecatRead != sending || f.ecatWrite == sending || span.start != 4096 || span.length != 16 ||
        span.mode != (mailbox ? SmMode::Mailbox : SmMode::Buffered) ||
        span.direction != (sending ? SmDirection::PdiWrite : SmDirection::PdiRead)) return {};
    // The peer must have finished its handoff. Inspect the same passive
    // snapshot used for the map, never reopen the payload to check it.
    const auto& state = *sm.manager;
    if (state.readOpen || state.writeOpen || (mailbox && state.mailboxFull != !sending) ||
        (!mailbox && !sending && trial.action == Action::Manager && !state.lastBuffer)) {
        auto detail = sm.detail;
        detail.code = Code::ConfigurationMismatch;
        return detail;
    }
    if (!mailbox && trial.c) std::printf("status %u\n", unsigned(state.status));
    const auto token = chip.bindMapping(span);
    if (!token) return {};
    Controller::BufferTransfer transfer(chip, *token, span);
    if (trial.action == Action::Remap) {
        if (std::fflush(stdout) || std::ferror(stdout)) return {};
        wait(500000);
        const auto changed = chip.readManager(0, until, 4);
        if (!changed.manager) return changed.detail;
        if (changed.manager->span.start != 0x1100) return {};
        std::puts("remapped 4352");
        chip.revokeMappings();
    }
    Byte data[16]{};
    if (sending) for (unsigned i = 0; i < 16; ++i) data[i] = Byte(31 + 17 * i);
    const auto storage = [&](unsigned offset, unsigned n) {
        return RamBuffer{sending ? nullptr : data + offset, sending ? data + offset : nullptr, n};
    };
    FifoResult result{};
    if (!mailbox) {
        result = finish(transfer, transfer.startProcessImage(storage(0,16), true, until, 8));
    } else {
        unsigned offset{};
        for (const unsigned n : {trial.c ? 6u : 16u, 9u, 1u}) {
            result = finish(transfer, transfer.startMailbox(
                {4096 + offset, n, storage(offset,n)}, true, until, 8));
            if (result.detail.code != Code::Success) return result.detail;
            offset += n;
            if (offset == 16) break;
        }
    }
    if (result.detail.code == Code::Success) bytes(data,16);
    return result.detail;
}

// The caller supplies the target delay and timebase. Every uncertain
// completion returns immediately to the owner, even during restoration.
template<class Delay, class Contention>
OperationResult execute(SpiPort port, const Fixture& fixture, const Settings& settings, Trial t, Delay wait,
                        Contention compete) {
    const auto now = [&] { return port.observe(port.context).nowUs; };
    auto profile = fixture.board.profile;
    auto board = fixture.startup;
    if (t.action == Action::Disabled || !admitted(&fixture) || profile.pdi != SpiPdi::Compatibility)
        return {};
    if (t.action == Action::Reject) profile.boardLimitHz = profile.clockHz - 1;
    if (t.action == Action::Startup) {
        if (t.b) board.siliconRevision = static_cast<std::uint16_t>(*board.siliconRevision ^ 1);
        examples::StartupCapture trace;
        trace.run(port, profile, board, t.a != 0, deadline(now(), 2000));
        for (unsigned i = 0; i < trace.calls; ++i)
            std::printf("call %lld\n", static_cast<long long>(trace.durations[i]));
        for (unsigned i = 0; i < trace.hostCount; ++i) {
            const auto& field = trace.host[i];
            std::printf("host %u %lu\n", unsigned(field.address), static_cast<unsigned long>(field.raw));
        }
        for (unsigned i = 0; i < trace.count; ++i) {
            const auto& field = trace.fields[i];
            std::printf("field %u %u %lu\n", unsigned(field.address), unsigned(field.width),
                        static_cast<unsigned long>(field.raw));
        }
        if (trace.invalid) return {};
        return Fixture::validate(trace.result, fixture.campaignStraps);
    }
    Controller chip(port, profile, board);
    if (t.action == Action::Probe || t.action == Action::Reject)
        return chip.probeHost(deadline(now(), 2000), 2).detail;
    const auto startup = Fixture::validate(chip.startup(deadline(now(), 2000), {2,1,1}),
                                           fixture.campaignStraps);
    if (startup.code != Code::Success) return startup;
    const auto until = deadline(now(), 32000);
    switch (t.action) {
    case Action::Fifo:
        return fifo(chip, t.a, t.b, t.c != 0, until);
    case Action::Cut:
        return fifo(chip, t.a, t.b, true, until, false, true);
    case Action::Range:
        return fifo(chip, t.a, 2, false, until);
    case Action::Alias:
    case Action::UserRam: {
        if (t.action == Action::Alias) {
            for (unsigned address : {8191u,8192u}) {
                const Byte value = address == 8191 ? 17 : 34;
                Controller::FifoWrite write(chip);
                const auto range = address == 8191 ? FifoWindow::Lower : FifoWindow::ExtendedUnverified;
                const auto r = finish(write, write.startScratch({address,1,SmDirection::PdiWrite,range},
                    {address,1,{nullptr,&value,1}},until,8));
                if (r.detail.code != Code::Success) return r.detail;
            }
            return chip.readFreeRun(until).detail;
        }
        auto initial = chip.readUserRam(124,4,until,4);
        if (!initial.value || *initial.value != 0x67452301u) return initial.value ? OperationResult{} : initial.detail;
        const auto modified = chip.writeUserRam(124,4,~*initial.value,until,4);
        if (modified.detail.code != Code::Success) return modified.detail;
        wait(10000);
        return chip.writeUserRam(124,4,*initial.value,until,4).detail;
    }
    case Action::Manager:
        return handoff(chip,t,until,wait);
    case Action::Remap:
        return handoff(chip,t,deadline(now(),600000),wait);
    case Action::Repeat: {
        auto activation = chip.consumeActivation(0,until,4);
        if (!activation.activation) return activation.detail;
        if (!activation.activation->enabled || !activation.activation->repeatRequest) return {};
        auto high = chip.controlManager(0,SmAction::AcknowledgeHigh,until,4);
        if (high.detail.code != Code::Success) return high.detail;
        wait(10000);
        activation = chip.consumeActivation(0,until,4);
        if (!activation.activation) return activation.detail;
        if (!activation.activation->enabled || activation.activation->repeatRequest) return {};
        return chip.controlManager(0,SmAction::AcknowledgeLow,until,4).detail;
    }
    case Action::Al: {
        const auto control = chip.consumeAlControl(until,4);
        if (!control.control) return control.detail;
        if (*control.control != 2) return {};
        const auto alias = chip.readField(EscRegister::StationAlias,until,4);
        if (!alias.value) return alias.detail;
        std::printf("alias %lu\n", static_cast<unsigned long>(*alias.value));
        return chip.writeAlStatus(2,0,until,4).detail;
    }
    case Action::Refresh: {
        const auto end = deadline(now(),150000);
        OperationResult r;
        // PDI expiry starts at this final read. Do not refresh it with diagnostics.
        const unsigned last = t.a ? 0u : 11u;
        const auto origin = now();
        for (unsigned i = 0; i <= last; ++i) {
            const auto delay = origin + i * 10000 - now();
            if (delay > 0) wait(static_cast<unsigned>(delay));
            r = chip.readField(EscRegister::DlStatus,end,4).detail;
            if (r.code != Code::Success) return r;
        }
        return r;
    }
#if LAN925X_ENABLE_IRQ_CLOCK_TEST
    case Action::IrqClock: {
        Controller::IrqClockTest clock(chip);
        const auto start = clock.start(IrqPin::IsolatedClock,until);
        if (start.code != Code::Success) return start;
        wait(1000);
        return clock.restore(IrqPin::IsolatedClock,until);
    }
#endif
    case Action::Rollover:
    case Action::Difference: {
        Controller::DcRead clock(chip);
        if (t.action == Action::Difference) {
            const auto r = finish(clock,clock.start(DcSource::TimeDifference,until,4));
            if (r.sample) std::printf("difference %lu\n",
                static_cast<unsigned long>(std::get<SystemTimeDifference>(r.sample->value).raw));
            return r.detail;
        }
        std::uint64_t system[2]{};
        std::uint32_t local[2]{};
        OperationResult r{};
        for (unsigned i = 0; i < 2; ++i) {
            const auto s = finish(clock,clock.start(DcSource::System,until,4));
            if (!s.sample) return s.detail;
            system[i] = std::get<SystemTime<std::uint64_t>>(s.sample->value).ns;
            const auto l = finish(clock,clock.start(DcSource::Receive0,until,4));
            if (!l.sample) return l.detail;
            local[i] = std::get<LocalTime<std::uint32_t>>(l.sample->value).ns;
            r = l.detail;
            if (!i) wait(1000);
        }
        for (unsigned i = 0; i < 2; ++i)
            std::printf("clock %llu %lu\n", static_cast<unsigned long long>(system[i]),
                        static_cast<unsigned long>(local[i]));
        return r;
    }
    case Action::Pulse: {
        Controller::SyncPulses pulse(chip);
        const auto channel = t.a ? SyncChannel::Sync1 : SyncChannel::Sync0;
        const auto snapshot = finish(pulse,pulse.startSnapshot(until,4));
        if (!snapshot.snapshot) return snapshot.detail;
        const auto& s = *snapshot.snapshot;
        const auto& route = t.a ? s.sync1 : s.sync0;
        std::printf("sync %u %u %lu\n", unsigned(route.outputRouted()), unsigned(s.pulseLength10Ns),
                    static_cast<unsigned long>(s.interval0Ns));
        if (!route.outputRouted() || s.acknowledgeMode() != bool(t.c) || s.interval0Ns != 1000000)
            return {};
        if (!t.c) return snapshot.detail;
        const auto ack = finish(pulse,pulse.startAcknowledge(channel,until,4));
        if (ack.wasAsserted) std::printf("ack %u\n",unsigned(*ack.wasAsserted));
        return ack.detail;
    }
    case Action::Latch: {
        Controller::LatchCapture latch(chip);
        const LatchInput input{t.a ? LatchChannel::Latch1 : LatchChannel::Latch0, LatchRoute::SharedPad, true};
        const auto result = finish(latch,latch.startConsume(input,t.b ? LatchEdge::Falling :
                                                           LatchEdge::Rising,until,4));
        if (result.time && result.status) {
            const bool pending = t.b ? result.status->fallingPending : result.status->risingPending;
            std::printf("latch %llu %u %u\n", static_cast<unsigned long long>(result.time->ns),
                        unsigned(pending), unsigned(result.overwriteRisk()));
        }
        return result.detail;
    }
    case Action::ClockWrite: {
        if (t.a < 6) {
#if LAN925X_ENABLE_CLOCK_CONTROLS
            Controller::ClockControls controls(chip);
            return finish(controls,controls.start(static_cast<ClockSetting>(t.a),t.b,true,until,4)).detail;
#else
            return {};
#endif
        }
        Controller::SyncPulses pulse(chip);
        if (t.a == 8) return finish(pulse,pulse.startActivation(t.b,until,4)).detail;
        return finish(pulse,pulse.startCycle(t.a == 6 ? SyncChannel::Sync0 : SyncChannel::Sync1,t.b,until,4)).detail;
    }
#if LAN925X_ENABLE_SYNC_START
    case Action::Start: {
        Controller::SyncStart start(chip);
        return finish(start,start.start(0x1000003E8ULL,true,until,4)).detail;
    }
#endif
    case Action::FreeRun: {
        const auto first = chip.readFreeRun(until);
        if (!first.sample) return first.detail;
        wait(10000);
        const auto second = chip.readFreeRun(until);
        if (second.sample) std::printf("ticks %lu %lu\n", static_cast<unsigned long>(first.sample->ticks),
                                      static_cast<unsigned long>(second.sample->ticks));
        return second.detail;
    }
    case Action::Timer: {
        const auto end = deadline(now(),7000000);
        auto r = chip.setIrqSources(irq::timer,end);
        if (r.code != Code::Success) return r;
        r = chip.configureIrq(fixture.drive,true,fixture.interval10Us,false,end);
        if (r.code != Code::Success) return r;
        r = chip.loadTimer(99,end);
        if (r.code != Code::Success) return r;
        r = chip.enableTimer(end);
        if (r.code != Code::Success) return r;
        for (unsigned delay : {11000u,6570000u}) {
            wait(delay);
            const auto sample = chip.readTimer(end);
            if (!sample.snapshot) return sample.detail;
            if (!sample.snapshot->pending || !sample.snapshot->enabled) return {};
            r = chip.clearIrq(irq::timer,end);
            if (r.code != Code::Success) return r;
        }
        r = chip.stopTimer(end);
        if (r.code != Code::Success) return r;
        return chip.configureIrq(fixture.drive,false,0,false,end);
    }
    case Action::Pin: {
        const GpioRouting gpio{settings.package,1,settings.outputs,settings.drains};
        if (t.a == 2) {
            // If the driver missed the exclusion, this closed controller would
            // return NotReady and the pad would stay untouched.
            SilentPort none;
            Controller isolated(none.spi(fixture.board),profile,board);
            return secondGpo(isolated,gpio,until);
        }
        Controller::PinFunctions pins(chip);
        const LedRouting led{settings.package,8};
        const auto change = [&](bool on) {
            if (!t.a) return pins.startOverride(led,Indicator::Run,on ? std::optional<unsigned>{15} :
                                                std::nullopt,until,4);
            return pins.startGpo(gpio,1,on ? 1u : 0u,until,4);
        };
        auto r = finish(pins,change(true));
        if (r.detail.code != Code::Success) return r.detail;
        wait(10000);
        return finish(pins,change(false)).detail;
    }
    case Action::WrongPort:
    case Action::Link: {
        Controller::Mii mi(chip);
        if (t.action == Action::WrongPort)
            return finish(mi,mi.startRead(MiiPhy::External,2,until,32,4)).detail;
        const auto end = deadline(now(),6000000);
        Controller::PhyPorts ports(chip);
        const auto initial = finish(ports,ports.startSnapshot(end,4));
        if (!initial.snapshot) return initial.detail;
        // The connector selects the integrated PHY. In CHIP_MODE 11 the
        // receive counter for A belongs to logical port 2 (port 0 is MII).
        const unsigned logical = !t.a && board.chipMode == 3 ? 2u : t.a;
        if (logical >= initial.snapshot->portCount) return {};
        const auto phy = t.a ? MiiPhy::B : MiiPhy::A;
        for (unsigned i = 0; i < 3; ++i) {
            const auto sample = finish(mi,mi.startConsumeLink(phy,end,32,4));
            if (!sample.data) return sample.detail;
            std::printf("link %u %u\n",unsigned(sample.phyAddress),unsigned(*sample.data));
            if (!i) wait(5000000);
        }
        const auto mode = finish(mi,mi.startRead(phy,31,end,32,4));
        if (!mode.data) return mode.detail;
        const auto final = finish(ports,ports.startSnapshot(end,4));
        if (final.snapshot) std::printf("phy %u %u %u\n", unsigned(*mode.data),
            unsigned(initial.snapshot->ports[logical].receive), unsigned(final.snapshot->ports[logical].receive));
        return final.detail;
    }
    case Action::Eeprom: {
        Controller::EepromRead eeprom(chip);
        const auto r = finish(eeprom,eeprom.start(t.a,fixture.words,until,256,4));
        if (r.data) bytes(r.data->data(),r.windowBytes);
        return r.detail;
    }
    case Action::Fault: {
        const auto end = deadline(now(), static_cast<int>(settings.deadlineUs));
        if (!compete(settings.busUs,settings.cpuUs)) return {};
        return fifo(chip,4352,64,true,end,false,true);
    }
    case Action::Load: {
        struct Sample { std::int64_t scheduled, begin, end; };
        Sample samples[256]{};
        const auto count = settings.samples;
        if (!count || count > 256) return {};
        OperationResult last{};
        const auto origin = now();
        for (unsigned i = 0; i < count; ++i) {
            const auto scheduled = origin + static_cast<std::int64_t>(i) * settings.periodUs;
            const auto remaining = scheduled - now();
            if (remaining > 0) wait(static_cast<unsigned>(remaining));
            if (!compete(settings.busUs,settings.cpuUs)) return {};
            const auto begin = now();
            const auto end = deadline(scheduled,static_cast<int>(settings.deadlineUs));
            last = fifo(chip,4352,t.a,t.b != 0,end,false);
            if (last.code != Code::Success) return last;
            samples[i] = {scheduled,begin,now()};
            if (i == count / 2) {
                Controller::Diagnostics diag(chip);
                const auto snap = finish(diag,diag.startSnapshot(deadline(now(),32000),4));
                if (snap.detail.code != Code::Success) return snap.detail;
            }
        }
        for (unsigned i = 0; i < count; ++i)
            std::printf("sample %lld %lld %lld\n", static_cast<long long>(samples[i].scheduled),
                        static_cast<long long>(samples[i].begin),static_cast<long long>(samples[i].end));
        std::printf("verified %u\n",count);
        return last;
    }
    case Action::Reset: {
        if (!compete(settings.busUs,settings.cpuUs)) return {};
        const auto written = fifo(chip,4352,64,true,until,false);
        if (written.code != Code::Success) return written;
        Controller::Reset reset(chip);
        const auto end = deadline(now(),200000);
        auto r = reset.start(static_cast<ResetScope>(t.a),end,16);
        while (r.detail.code == Code::Pending) {
            if (r.checkAfterUs) {
                const auto delay = *r.checkAfterUs - now();
                if (delay > 0) wait(static_cast<unsigned>(delay));
            }
            r = reset.check();
        }
        return r.detail;
    }
    default: return {};
    }
}
} // namespace campaign
} // namespace bringup
