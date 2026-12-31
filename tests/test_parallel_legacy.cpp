#include <LAN925x/Controller.h>

#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
#include "support/ParallelModel.h"
#include "support/SpiVectors.h"

#include <cstdio>

namespace {
using namespace lan925x;
using namespace fixture;
using C = OperationCode;
constexpr std::int64_t deadline = 100'000;
constexpr StartupLimits limits{4, 4, 4};

unsigned failures{};
unsigned currentMode{};
void check(bool pass, const char* text) {
    if (!pass && ++failures <= 35) std::fprintf(stderr, "%02X: %s\n", currentMode, text);
}

ParallelProfile declaration(Device part, Byte mode, Byte config, bool big) {
    ParallelProfile result;
    result.device = part;
    result.pdi = mode;
    result.dataBits = (mode & 1u) ? 16 : 8;
    result.addressing = static_cast<ParallelAddressing>((mode & 7u) / 2);
    result.strobes = (config & 64) ? ParallelStrobes::DirectionEnable : ParallelStrobes::ReadWrite;
    result.order = big ? ParallelOrder::Big : ParallelOrder::Little;
    result.selectHigh = (config & 32) != 0;
    result.readHigh = ((config & 16) != 0) != ((config & 64) != 0);
    result.writeHigh = (config & 8) != 0;
    result.aleHigh = (config & 4) != 0;
    result.qualifyAle = (config & 128) != 0;
    return result;
}

template<class Work, class Result>
Result finish(Work& work, Result r, unsigned maximum = 100) {
    while (maximum-- && r.detail.code == C::Pending) r = work.check();
    check(r.detail.code != C::Pending, "bounded operation");
    return r;
}

struct Effects {
    std::uint32_t ram{}, captured{}, interrupts{}, ticks{};
    std::uint64_t time{};
    Bytes image{}, network{};
    Byte events{}, resets{};
    unsigned reads{}, writes{};
    bool valid{};
};

Effects exercise(Controller& owner, IrqModel& chip) {
    Effects e;
    const auto put = owner.writeUserRam(0, 4, 0xDB024A75, deadline, 4);
    const auto got = owner.readUserRam(0, 4, deadline, 4);
    check(put.detail.code == C::Success && got.detail.code == C::Success, "register suite");
    e.ram = got.value.value_or(0);

    chip.advanceTimers(0x89ABCDEF);
    const auto hostClock = owner.readFreeRun(deadline);
    if (hostClock.sample) e.ticks = hostClock.sample->ticks;
    const auto interrupts = owner.readIrq(deadline);
    if (interrupts.snapshot) e.interrupts = interrupts.snapshot->status;
    check(e.ticks == 0x89ABCDEF && (e.interrupts & irq::ready) &&
          owner.clearIrq(irq::ready, deadline).code == C::Success && !(chip.latched & irq::ready),
          "host clock, IRQ snapshot and clear-on-write effect");

    Controller::EventRegisters events(owner);
    chip.core[0x220] = 1;
    chip.core[0x120] = 2;
    const auto sample = finish(events, events.startPoll(deadline, 4));
    const auto consume = owner.consumeAlControl(deadline, 4);
    check(sample.detail.code == C::Success && consume.detail.code == C::Success, "event suite");
    e.captured = sample.al ? sample.al->request : 0;
    e.events = chip.core[0x220];

    Controller::DcRead clock(owner);
    chip.systemNs = 0xA1B2C3D4E5F60718ULL;
    const auto stamp = finish(clock, clock.start(DcSource::System, deadline, 4));
    check(stamp.detail.code == C::Success && stamp.sample, "clock suite");
    if (stamp.sample) {
        if (const auto* t = std::get_if<SystemTime<std::uint64_t>>(&stamp.sample->value)) e.time = t->ns;
        if (const auto* t = std::get_if<SystemTime<std::uint32_t>>(&stamp.sample->value)) e.time = t->ns;
    }

    constexpr ManagerSpan incoming{2, SmDirection::PdiRead, SmMode::Buffered, 0x1100, 12};
    constexpr ManagerSpan outgoing{3, SmDirection::PdiWrite, SmMode::Mailbox, 0x1200, 12};
    Bytes pattern{0x21,0x32,0x43,0x54,0x65,0x76,0x87,0x98,0xA9,0xBA,0xCB,0xDC};
    check(chip.configureBuffer(2, 0x1100, 12, false, true) &&
          chip.configureBuffer(3, 0x1200, 12, true, false) &&
          chip.networkAccess(2, true, 0, pattern), "setup independent buffers");
    const auto in = owner.bindMapping(incoming);
    const auto out = owner.bindMapping(outgoing);
    if (!in || !out) {
        check(false, "two mappings");
        return e;
    }
    e.image.resize(pattern.size());
    e.network.resize(pattern.size());
    Controller::BufferTransfer reader(owner, *in, incoming);
    Controller::BufferTransfer writer(owner, *out, outgoing);
    auto rd = finish(reader, reader.startProcessImage({e.image.data(), nullptr, e.image.size()},
                                                     true, deadline, 4));
    auto wr = finish(writer, writer.startMailbox({0x1200, pattern.size(),
                          {nullptr, pattern.data(), pattern.size()}}, true, deadline, 4));
    check(rd.detail.code == C::Success && wr.detail.code == C::Success &&
          rd.hostWords == 3 && wr.hostWords == 3 && chip.networkAccess(3, false, 0, e.network) &&
          e.image == pattern && e.network == pattern, "buffer suite and three-DWORD FIFO bursts");
    e.reads = chip.buffers[2].reads;
    e.writes = chip.buffers[3].writes;

    for (auto scope : {ResetScope::PhyA, ResetScope::PhyB, ResetScope::EtherCatCore,
                       ResetScope::Digital, ResetScope::Chip}) {
        const bool phy = scope == ResetScope::PhyA || scope == ResetScope::PhyB;
        Controller::Reset reset(owner);
        auto r = reset.start(scope, chip.bus.nowUs + deadline, 4);
        for (unsigned i = 0; i < 50 && r.detail.code == C::Pending; ++i) {
            if (r.checkAfterUs) chip.bus.nowUs = *r.checkAfterUs;
            if (phy) chip.bus.advance(102);
            r = reset.check();
        }
        if (r.detail.code != C::Success && failures < 12)
            std::fprintf(stderr, "reset scope %u code %u phase %u\n", unsigned(scope),
                         unsigned(r.detail.code), unsigned(r.detail.phase));
        check(r.detail.code == C::Success, "reset suite");
        if (r.detail.code == C::Success) ++e.resets;
        if (!phy) {
            ++chip.generation;
            const auto joined = owner.startup(chip.bus.nowUs + deadline, limits);
            if (joined.detail.code != C::Success && failures < 12)
                std::fprintf(stderr, "startup after %u code %u field %04X value %08lX\n", unsigned(scope),
                    unsigned(joined.detail.code), unsigned(joined.validation.field.address),
                    static_cast<unsigned long>(joined.validation.value.value_or(0)));
            check(joined.detail.code == C::Success, "fresh startup after local reset");
        }
    }
    e.valid = owner.state() == AccessState::Ready;
    return e;
}

void parity(Device device, Map map, Byte pdi, const Effects& expected, bool big) {
    currentMode = pdi;
    const Byte config = pdi < 0x8C ? Byte(0xEC) : Byte(0x48);
    ParallelModel model(map, pdi, config);
    model.order = big ? 0x0F : 0;
    const auto profile = declaration(device, pdi, config, big);
    ParallelBinding bus(model.port(), profile);
    Controller owner(bus, 0x1234, {0x5678, 0, 1});
    check(model.edges.empty(), "construction is silent");
    const auto probe = owner.probeHost(deadline, 4);
    check(probe.matched() && probe.value == ((Word{map.part} << 16) | 0x1234u) &&
          owner.state() == AccessState::Closed, "host probe follows BYTE_TEST, READY and exact ID_REV");
    check(!model.edges.empty() && model.edges.front().read, "first cycle is a read");
    const unsigned localBytes = model.indexed() ? 2 + model.width() : 0;
    const unsigned indexBytes = model.indexed() ? 12 : 0;
    check(probe.detail.sent == indexBytes && probe.detail.received == 12 + localBytes &&
          model.edges.size() == (12 + localBytes + indexBytes) / model.width() &&
          probe.attempts == 3 * model.edges.size(), "exact discovery cycles and directional counts");
    unsigned observed = 0;
    for (const auto& edge : model.edges) {
        if (edge.local) continue;
        const auto base = observed < 4 ? 0x64u : observed < 8 ? 0x74u : 0x50u;
        check(edge.read && edge.internal == base + observed % 4, "ordered, read-only host probe");
        observed += model.width();
    }
    if (model.indexed()) {
        check(model.edges.front().local && model.edges.front().pins < 4 &&
              model.index[0] == 0x1234, "probe reads index zero and reserves a different data pair");
    }
    const auto startup = owner.startup(deadline, limits);
    if (startup.detail.code != C::Success && failures < 12)
        std::fprintf(stderr, "startup code %u field %04X value %08lX\n", unsigned(startup.detail.code),
                     unsigned(startup.validation.field.address),
                     static_cast<unsigned long>(startup.validation.value.value_or(0)));
    check(startup.detail.code == C::Success && startup.validation.pdi == pdiName(device, pdi),
          "startup matches the loaded parallel mode");
    if (startup.detail.code != C::Success) return;
    check(owner.readField(EscRegister::PdiControl, deadline, 4).value == pdi &&
          owner.state() == AccessState::Ready, "passive PDI sample retains the validated binding");
    Byte loaded{};
    check(owner.readSpan({0x140,1,{&loaded,nullptr,1}},deadline,4).detail.code == C::Success &&
          loaded == pdi, "shared span validates the HBI declaration");
    if (owner.state() == AccessState::Ready)
        check(owner.readSpan({0x150,1,{&loaded,nullptr,1}},deadline,4).detail.code == C::Success &&
              loaded == config, "span checks the HBI strobes");
    Byte extended[2]{0xAA,0xBB};
    check(owner.readSpan({0x152,2,{extended,nullptr,2}},deadline,4).detail.code == C::Success &&
          !extended[0] && !extended[1], "span checks the extended HBI word");
    if (owner.state() != AccessState::Ready) return;
    const auto actual = exercise(owner, model.chip);
    check(actual.ram == expected.ram && actual.captured == expected.captured &&
          actual.events == expected.events && actual.time == expected.time &&
          actual.interrupts == expected.interrupts && actual.ticks == expected.ticks &&
          actual.image == expected.image && actual.network == expected.network &&
          actual.reads == expected.reads && actual.writes == expected.writes &&
          actual.resets == 5 && actual.resets == expected.resets && actual.valid && !model.errors,
          "shared register, buffer, event, clock and reset effects match SPI");
    std::vector<unsigned> fifoRead, fifoWrite;
    bool recovery = true;
    for (const auto& edge : model.edges) {
        if (!edge.local && (edge.internal & 3u) + model.width() == 4) {
            if (!edge.read && !edge.fifo) recovery &= edge.recoveryNs >= 45;
            if (!edge.read && (edge.internal & ~3u) == 0x58) recovery &= edge.recoveryNs >= 180;
            if (edge.fifo) recovery &= edge.recoveryNs >= 50;
        }
        if (!edge.fifo) continue;
        (edge.read ? fifoRead : fifoWrite).push_back(edge.pins);
    }
    model.chip.core[0x140] ^= 1;
    loaded = 0xCC;
    check(owner.readSpan({0x140,1,{&loaded,nullptr,1}},model.chip.bus.nowUs + deadline,4)
              .detail.code == C::ConfigurationMismatch && loaded == 0xCC &&
          owner.state() != AccessState::Ready, "span rejects a changed PDI without publishing it");
    check(recovery, "final strobe carries the register and FIFO read recovery interval");
    const unsigned limit = 12 / model.width();
    check(fifoRead.size() == limit && fifoWrite.size() == limit, "exact FIFO strobe count");
    if (model.dual()) check(model.highEdges == 2, "one ALEHI per FIFO burst");
    for (unsigned i = 0; i < limit && i < fifoRead.size() && i < fifoWrite.size(); ++i) {
        const unsigned delta = i % (4 / model.width());
        const unsigned readBase = model.indexed() ? 0x18 : model.separate() ? 0 : big ? 0xC00 : 0x800;
        const unsigned writeBase = model.separate() ? 0x20 : readBase;
        const unsigned step = model.indexed() || model.separate() ? model.width() : 1;
        const unsigned shift = model.indexed() || model.separate() ? 1 : model.width();
        check(fifoRead[i] == readBase / shift + delta * step &&
              fifoWrite[i] == writeBase / shift + delta * step, "FIFO lower address on every strobe");
    }
}

void cuts(Device device, Map map, Byte pdi) {
    currentMode = pdi;
    const auto profile = declaration(device, pdi, 0, false);
    for (bool read : {false,true}) {
        for (unsigned completed = 0; completed < 32u / profile.dataBits; ++completed) {
            ParallelModel model(map, pdi);
            ParallelBinding bus(model.port(), profile);
            Controller c(bus, 0x1234, {0x5678,0,1});
            check(c.startup(deadline, limits).detail.code == C::Success, "fault startup");
            const auto prior = model.edges.size();
            model.cut = ParallelModel::Cut{0x300, completed, read, true, true, true, true};
            const auto result = read ? c.readUserRam(0,4,deadline,4)
                                     : c.writeUserRam(0,4,0x11223344,deadline,4);
            auto& d = result.detail;
            check(d.code == C::LengthMismatch && d.open.parallelResetRequired && d.open.busNotReleased &&
                  d.attempt.generationChanged && d.attempt.lateReturn() && d.cleanupError == -52 &&
                  !result.value && c.state() == AccessState::Uncertain, "partial/lost DWORD and concurrent faults");
            const auto stopped = model.edges.size();
            check(stopped > prior && !model.cut, "injected after requested unit");
            model.isolate();
            ++model.chip.generation;
            check(c.startup(model.chip.bus.nowUs + deadline, limits).detail.open.parallelResetRequired &&
                  model.edges.size() == stopped, "generation alone cannot release unknown HBI counter");
            model.reset();
            check(c.notify(OwnerEvent::ExternalReset) &&
                  c.startup(model.chip.bus.nowUs + deadline, limits).detail.code == C::Success,
                  "external chip reset plus new generation recovers");

            const auto until = model.chip.bus.nowUs + deadline;
            model.cut = ParallelModel::Cut{0x300, completed, read, true};
            const auto lost = read ? c.readUserRam(0,4,until,4)
                                   : c.writeUserRam(0,4,0x44332211,until,4);
            check(lost.detail.code == C::LengthMismatch && lost.detail.open.parallelResetRequired &&
                  !lost.detail.open.busNotReleased && !lost.detail.attempt.generationChanged &&
                  !lost.value && c.state() == AccessState::Uncertain,
                  "lost unit alone requires pin reset");
            const auto blocked = model.edges.size();
            check(c.notify(OwnerEvent::ExternalReset) &&
                  c.probeHost(until, 2).detail.open.parallelResetRequired && model.edges.size() == blocked,
                  "notification alone cannot clear quarantine");
        }
    }
}

void mismatches() {
    currentMode = 0x8C;
    ParallelModel model(compat53, 0x8C);
    auto p = declaration(Device::Lan9253, 0x8C, 0, true);
    ParallelBinding big(model.port(), p);
    Controller endian(big, 0x1234, {0x5678,0,1});
    const auto wrong = endian.probeHost(deadline, 2);
    check(wrong.status == ProbeStatus::ByteOrder && model.edges.size() == 4,
          "wrong endian must fail repeated index signature without pointer writes");
    p.order = ParallelOrder::Little;
    model.loadedMode = 0x8E;
    model.load();
    ParallelBinding little(model.port(), p);
    Controller mode(little, 0x1234, {0x5678,0,1});
    check(mode.startup(deadline, limits).detail.code == C::ConfigurationMismatch &&
          mode.state() == AccessState::Closed, "EEPROM mode mismatch");
    model.loadedMode = 0x8C;
    model.loadedConfig = 8;
    model.load();
    check(mode.startup(deadline, limits).validation.field.address == 0x150, "EEPROM strobe mismatch");
    model.loadedConfig = 0;
    model.extended = 2;
    model.load();
    check(mode.startup(deadline, limits).validation.field.address == 0x152, "EEPROM extended mismatch");
    ParallelBinding otherRevision(model.port(), p);
    Controller revision(otherRevision, 0x1235, {0x5678,0,1});
    check(revision.probeHost(deadline, 2).status == ProbeStatus::WrongRevision, "exact design revision");
    const auto before = model.edges.size();
    Controller unknown(otherRevision, 0xFFFF, {0x5678,0,1});
    check(unknown.probeHost(deadline, 2).status == ProbeStatus::InvalidProfile &&
          model.edges.size() == before, "undeclared revision emits no cycles");
    p.chipMode = 2;
    ParallelBinding threePort(model.port(), p);
    Controller invalid(threePort, 0x1234, {0x5678,2,1});
    check(invalid.probeHost(deadline, 2).status == ProbeStatus::InvalidProfile &&
          model.edges.size() == before, "invalid mode emits no cycles");
    p.chipMode = 0;
    auto port = model.port();
    port.releaseBus = nullptr;
    ParallelBinding incomplete(port, p);
    Controller invalidPort(incomplete, 0x1234, {0x5678,0,1});
    check(invalidPort.probeHost(deadline, 2).status == ProbeStatus::InvalidPort &&
          model.edges.size() == before, "missing port primitive is silent");

    ParallelModel config(compat53, 0x8C);
    config.order = 2; // Pair 0 matches, but the data pointer would be reversed.
    ParallelBinding cfgBus(config.port(), p);
    Controller cfg(cfgBus, 0x1234, {0x5678,0,1});
    const auto mismatch = cfg.probeHost(deadline, 4);
    check(mismatch.status == ProbeStatus::ByteOrder && config.edges.size() == 3 &&
          config.index[1] == 0x1234, "inconsistent HBI_CFG stops without retry or pointer writes");
    config.order = 0;
    config.chip.waitingForRise = true;
    config.edges.clear();
    check(cfg.probeHost(deadline, 2).matched() && config.edges.size() == 29 &&
          config.edges[0].pins == 0 && config.edges[1].pins == 1 &&
          config.edges[2].pins == 0 && config.edges[3].pins == 1,
          "bounded index poll precedes pointer writes even when the first read is ignored");

    ParallelModel reversed(compat54, 0x8F);
    auto port54 = reversed.port();
    port54.readUnit = [](void* ctx, const ParallelProfile&, const ParallelCycle& c,
                         std::uint16_t& sample, std::int64_t d) {
        auto r = static_cast<ParallelModel*>(ctx)->data(c,true,sample,d);
        sample = static_cast<std::uint16_t>((sample >> 8) | (sample << 8));
        return r;
    };
    ParallelBinding swapped(port54, declaration(Device::Lan9254, 0x8F, 0, false));
    Controller miswired(swapped, 0x1234, {0x5678,0,1});
    const auto signature = miswired.probeHost(deadline,2);
    check(signature.status == ProbeStatus::ByteOrder && signature.value == 0x65872143 &&
          signature.detail.sent == 0 && reversed.edges.size() == 4 && !reversed.errors,
          "swapped data pins stop at BYTE_TEST without guessing another order");
}

void resetEvidence() {
    currentMode = 0x88;
    ParallelModel model(compat53, 0x88);
    ParallelBinding bus(model.port(), declaration(Device::Lan9253, 0x88, 0, false));
    Controller owner(bus, 0x1234, {0x5678,0,1});
    check(owner.startup(deadline, limits).detail.code == C::Success, "fault generation setup");
    Controller::PinFunctions pins(owner);
    const auto before = model.edges.size();
    const auto gpio = finish(pins, pins.startGpio({PinPackage::Qfn64,1},deadline,4));
    check(gpio.detail.code == C::InvalidRequest && model.edges.size() == before,
          "HBI cannot use SPI GPIO routing or reinterpret 0152 as GPIO directions");
    model.cut = ParallelModel::Cut{0x9C, 1, true, true, false, false, true};
    const auto lost = owner.readFreeRun(deadline);
    const auto stop = model.edges.size();
    check(lost.detail.open.parallelResetRequired && lost.detail.attempt.generationChanged &&
          !lost.sample && owner.notify(OwnerEvent::ExternalReset) &&
          owner.probeHost(deadline, 2).detail.open.parallelResetRequired && model.edges.size() == stop,
          "a generation already seen during a lost strobe cannot prove a later pin reset");
    model.reset();
    check(owner.notify(OwnerEvent::ExternalReset) &&
          owner.startup(deadline, limits).detail.code == C::Success, "fresh pin reset restores the binding");
}

void pollBudget() {
    currentMode = 0x8C;
    ParallelModel model(compat53, 0x8C);
    ParallelBinding bus(model.port(), declaration(Device::Lan9253, 0x8C, 0, false));
    Controller owner(bus, 0x1234, {0x5678,0,1});
    check(owner.startup(deadline, limits).detail.code == C::Success, "poll limit setup");
    const auto selected = model.chip.bus.sessions;
    Controller::EepromRead eeprom(owner);
    // 5000 * 65535 CSR polls can fit SPI byte counts but exceed
    // UINT32_MAX callbacks at 8 native cycles per indexed register.
    check(eeprom.start(0,64,deadline,5000,65535).detail.code == C::InvalidRequest &&
          model.chip.bus.sessions == selected, "unrepresentable aggregate callback count is silent");
}

#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
void manualWake(Device device, Map map, Byte pdi) {
    currentMode = pdi;
    ParallelModel model(map, pdi);
    model.order = 4; // Independently configured pair 2 needs a big-endian pointer.
    ParallelBinding bus(model.port(), declaration(device, pdi, 0, false));
    Controller owner(bus, 0x1234, {0x5678,0,1});
    Controller::Power power(owner);
    constexpr SleepRequest request{PowerMode::D1};
    check(owner.startup(deadline, limits).detail.code == C::Success &&
          finish(power, power.startSelect(request,deadline)).detail.code == C::Success &&
          finish(power, power.startSleep(request,deadline)).detail.code == C::Success &&
          model.chip.asleep, "manual HBI sleep");
    model.edges.clear();
    const auto wake = finish(power, power.startWake(deadline, 2));
    const auto& d = wake.detail;
    const auto width = model.width();
    const auto sent = width + (model.indexed() ? 8u : 0u);
    const auto received = 8u + (model.indexed() ? 2 + width : 0u);
    check(d.code == C::Success && d.sent == sent && d.received == received &&
          d.attempts == 3 * (sent + received) / width && !model.chip.asleep &&
          !model.errors && model.edges.size() == (sent + received) / width && !model.edges.front().read &&
          !model.edges.front().local && model.edges.front().internal == 0x64 &&
          model.edges[1].read && owner.state() == AccessState::Closed &&
          owner.startup(deadline, limits).detail.code == C::Success,
          "one ignored BYTE_TEST write wakes HBI before fresh read polling and startup");
}
#endif

void portFailures() {
    currentMode = 0x8C;
    const auto p = declaration(Device::Lan9253, 0x8C, 0, false);
    using Model = ParallelModel;
    using Profile = Model::Profile;
    using Cycle = Model::Cycle;
    for (unsigned fault = 0; fault < 7; ++fault) {
        Model model(compat53, 0x8C);
        auto port = model.port();
        if (fault == 0) {
            port.latchAddress = [](void* ctx, const Profile&, const Cycle& c, std::int64_t d) {
                auto& m = *static_cast<Model*>(ctx);
                auto r = m.latch(c,d);
                m.chip.bus.advance(2);
                return r;
            };
        } else if (fault == 1) {
            port.latchAddress = [](void* ctx, const Profile&, const Cycle& c, std::int64_t d) {
                auto r = static_cast<Model*>(ctx)->latch(c,d);
                r.sent = 1;
                return r;
            };
        } else if (fault == 2 || fault == 3) {
            model.releaseFault = fault == 2;
            port.releaseBus = [](void* ctx, const Profile&, const Cycle&, std::int64_t) {
                auto& m = *static_cast<Model*>(ctx);
                m.isolate();
                auto r = Model::outcome(C::Success, ClockActivity::Possible);
                if (m.releaseFault) r.nativeError = -67;
                else r.received = 1;
                return r;
            };
        } else if (fault == 4) {
            port.readUnit = [](void* ctx, const Profile&, const Cycle& c,
                               std::uint16_t& sample, std::int64_t d) {
                auto r = static_cast<Model*>(ctx)->data(c,true,sample,d);
                sample |= 0xFF00;
                return r;
            };
        } else {
            model.releaseFault = fault == 5;
            port.readUnit = [](void* ctx, const Profile&, const Cycle&, std::uint16_t&, std::int64_t) {
                auto& m = *static_cast<Model*>(ctx);
                auto r = Model::outcome(C::Success, ClockActivity::Unknown);
                r.received = 1;
                r.open.transferNotRetired = m.releaseFault;
                r.open.parallelResetRequired = !m.releaseFault;
                return r;
            };
        }
        ParallelBinding bus(port, p);
        Controller owner(bus, 0x1234, {0x5678,0,1});
        const auto probe = owner.probeHost(deadline,2);
        const auto& d = probe.detail;
        if (fault < 2)
            check(d.code == (fault ? C::LengthMismatch : C::Deadline) && !model.selected &&
                  model.edges.empty() && d.attempts == 2, "bad latch releases without a strobe");
        else if (fault < 4)
            check(d.open.busNotReleased && d.open.parallelResetRequired && model.edges.size() == 1 &&
                  (fault == 2 ? d.cleanupError == -67 : d.attempt.lengthMismatch),
                  "release failure cannot hide behind success");
        else if (fault == 4) check(probe.matched(), "only wired sample bits contribute to an 8-bit read");
        else check(d.open.parallelResetRequired && d.open.transferNotRetired == (fault == 5) &&
                   d.open.busNotReleased == (fault == 5) && d.attempts == 3 && !probe.value &&
                   probe.status == (fault == 5 ? ProbeStatus::TransferError : ProbeStatus::Invalidated),
                   "adapter isolation and retirement obligations override reported success");
    }
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
    Model model(compat53, 0x8C, 2);
    auto active = p;
    active.wait = ParallelWait::PushPull;
    active.waitHigh = true;
    ParallelBinding bus(model.port(), active);
    Controller owner(bus, 0x1234, {0x5678,0,1});
    check(owner.startup(deadline, limits).detail.code == C::Success, "startup with WAIT_ACK enabled");
    const auto count = model.edges.size();
    Controller::Wake operation(owner);
    WakeRequest request{MiiPhy::A,wake::broadcast,{WakePin::WaitAck,PinPackage::Qfn64,0}};
    check(operation.startArm(request,deadline,2,1).detail.code == C::InvalidRequest &&
          model.edges.size() == count, "active HBI WAIT_ACK pad cannot be assigned to PME");
#endif
}

void fifoWriteFailure() {
    currentMode = 0x8F;
    for (bool lost : {false,true}) {
        ParallelModel model(compat54, 0x8F);
        ParallelBinding bus(model.port(), declaration(Device::Lan9254, 0x8F, 0, false));
        Controller owner(bus, 0x1234, {0x5678,0,1});
        constexpr ManagerSpan outgoing{3, SmDirection::PdiWrite, SmMode::Mailbox, 0x1200, 12};
        check(owner.startup(deadline,limits).detail.code == C::Success &&
              model.chip.configureBuffer(3,0x1200,12,true,false), "fault model mailbox");
        const auto token = owner.bindMapping(outgoing);
        check(token.has_value(), "fault mailbox mapping");
        if (!token) return;
        Controller::BufferTransfer writer(owner, *token, outgoing);
        Bytes source(12, 0x57);
        // Either refuse before DWORD 1 or lose its final strobe's reply.
        model.cut = ParallelModel::Cut{0x20, lost ? 3u : 2u, false, lost};
        const auto r = finish(writer, writer.startMailbox({0x1200,source.size(),
                              {nullptr,source.data(),source.size()}},true,deadline,4));
        check(r.detail.code == (lost ? C::LengthMismatch : C::TransferError) &&
              r.hostWords == 1 && r.hostBytes == 4 && r.possibleBytes == (lost ? 8u : 4u) &&
              r.closed == CoreEffect::None && r.detail.open.parallelResetRequired == lost &&
              r.detail.open.fifoEngineActive && r.detail.open.bufferPossiblyOpened &&
              r.detail.open.writePossiblyCommitted && model.chip.writer.hostWords == (lost ? 2u : 1u),
              "bound write effects by actual strobes, including a lost reply after acceptance");
    }
}

void fifoFailure() {
    currentMode = 0x8B;
    ParallelModel model(compat54, 0x8B);
    auto p = declaration(Device::Lan9254, 0x8B, 0, false);
    ParallelBinding bus(model.port(), p);
    Controller owner(bus, 0x1234, {0x5678,0,1});
    check(owner.startup(deadline, limits).detail.code == C::Success, "startup for fault checks");
    const auto selected = model.chip.bus.sessions;
    model.refuseAddress = true;
    const auto refusal = owner.readUserRam(0,4,deadline,4);
    check(refusal.detail.code == C::TransferError && refusal.detail.nativeError == -51 &&
          refusal.detail.attempt.clocks == ClockActivity::NotStarted &&
          !refusal.detail.open.parallelResetRequired && !refusal.detail.deviceEffectPossible &&
          model.chip.bus.sessions == selected && owner.state() == AccessState::Ready,
          "pre-CS refusal preserves the binding and performs no recovery traffic");
    const auto expired = owner.readUserRam(0,4,model.chip.bus.nowUs + 1,4);
    check(expired.detail.code == C::Deadline && model.chip.bus.sessions == selected,
          "admit the complete staged operation before the first strobe");

    constexpr ManagerSpan incoming{2, SmDirection::PdiRead, SmMode::Buffered, 0x1100, 12};
    Bytes image(12, 0x19), destination(12, 0xA7);
    check(model.chip.configureBuffer(2, 0x1100, 12, false, true) &&
          model.chip.networkAccess(2, true, 0, image), "fault model buffer");
    const auto token = owner.bindMapping(incoming);
    check(token.has_value(), "fault model mapping");
    if (!token) return;
    Controller::BufferTransfer reader(owner, *token, incoming);
    // Both halves of DWORD 0 and the first half of DWORD 1 are strobed.
    // The fourth callback refuses before the chip can pop the next word.
    model.cut = ParallelModel::Cut{0,3,true};
    const auto r = finish(reader, reader.startProcessImage(
        {destination.data(), nullptr, destination.size()}, true, deadline, 4));
    check(r.detail.code == C::TransferError && r.hostWords == 1 && r.hostBytes == 0 &&
          r.detail.open.parallelResetRequired && r.detail.open.fifoEngineActive &&
          r.detail.open.bufferPossiblyOpened && model.chip.reader.hostWords == 1 &&
          destination == Bytes(12,0xA7), "one retired DWORD and no partial image publication");
    const auto stopped = model.edges.size();
    Controller::FifoAbort abort(owner);
    const auto refused = abort.start(deadline,4);
    check(refused.detail.code != C::Success && model.edges.size() == stopped, "no FIFO abort while counter unknown");
    ParallelModel peer(compat54, 0x8B);
    ParallelBinding peerBus(peer.port(), p);
    Controller second(peerBus, 0x1234, {0x5678,0,1});
    check(second.startup(deadline, limits).detail.code == C::Success &&
          owner.state() == AccessState::Uncertain, "counter quarantine is local to the binding");
}
} // namespace

// The published bounds of one transcript, for storage and schedule sizes.
unsigned transcript(StartupRecipe recipe, unsigned busyPolls) {
    unsigned reads{};
    while (const auto read = recipe.next()) {
        Word value = read->expected;
        if (read->address == 0x110) value |= 1;
        if (read->address == 0x502 && busyPolls) {
            value |= 0x8000;
            --busyPolls;
        }
        ++reads;
        (void)recipe.observe(read->path, read->address, read->widthBytes, value);
    }
    return recipe.result().status == StartupStatus::Matched ? reads : 0;
}

void transcriptBounds(Device device, Map map) {
    const bool first = map.part == 0x9252;
    const StartupBoard board{0x5678,0,1};
    auto serial = board;
    if (!first) serial.spiConfiguration = 0;
    std::vector<unsigned> modes;
    for (unsigned pdi = 0x88; pdi <= (map.part == 0x9254 ? 0x8Fu : 0x8Du); ++pdi) modes.push_back(pdi);
    if (!first) for (unsigned pdi = 0x90; pdi <= (map.part == 0x9254 ? 0x97u : 0x95u); ++pdi) modes.push_back(pdi);
    for (std::uint16_t polls : {std::uint16_t{1},std::uint16_t{2},std::uint16_t{5}}) {
        for (auto pdi : modes) {
            const auto profile = declaration(device, static_cast<Byte>(pdi), 0x48, false);
            const StartupRecipe recipe(profile, 0x1234, board, polls);
            check(recipe.minimumReads() == 14 && transcript(recipe, polls - 1u) == 12u + 2u * polls &&
                  !transcript(recipe, polls), "HBI transcript bound");
        }
        const StartupRecipe recipe(testSpi(device, map, 40'000'000), serial, polls);
        check(recipe.minimumReads() == (first ? 12 : 13) &&
              transcript(recipe, polls - 1u) == (first ? 10u : 11u) + 2u * polls &&
              !transcript(recipe, polls), "SPI transcript bound");
    }

    // 2H + 1 + (12 + 2E)(C + 3) mapped DWORDs with every limit one.
    ParallelModel model(map, 0x88, 0xEC);
    auto port = model.port();
    port.releaseBus = [](void* context, const ParallelProfile&, const ParallelCycle&, std::int64_t) {
        auto& m = *static_cast<ParallelModel*>(context);
        m.chip.bus.advance(1);
        m.isolate();
        Session completion{};
        m.chip.advanceCsr(completion); // Idle at the first poll.
        return ParallelModel::outcome(C::Success, ClockActivity::Possible);
    };
    ParallelBinding bus(port, declaration(device, 0x88, 0xEC, false));
    Controller owner(bus, 0x1234, board);
    const auto r = owner.startup(deadline, {1,1,1});
    check(r.detail.code == C::Success && model.edges.size() == 59 * 4 && r.detail.attempts == 59 * 4 * 3,
          "59 mapped accesses, four native cycles each");
}

int main() {
    portFailures();
    resetEvidence();
    pollBudget();
    for (auto map : {compat52, compat53, compat54}) {
        const auto device = static_cast<Device>(map.part - 0x9251);
        transcriptBounds(device, map);
        IrqModel spi(map);
        Controller controller(spi.port(), testSpi(device, map, 40'000'000),
            map.part == 0x9252 ? StartupBoard{0x5678,0,1} : StartupBoard{0x5678,0,1,0});
        check(controller.startup(deadline, limits).detail.code == C::Success, "SPI parity startup");
        const auto expected = exercise(controller, spi);
        for (unsigned pdi = 0x88; pdi <= (map.part == 0x9254 ? 0x8Fu : 0x8Du); ++pdi) {
            parity(device, map, static_cast<Byte>(pdi), expected, false);
            parity(device, map, static_cast<Byte>(pdi), expected, true);
            cuts(device, map, static_cast<Byte>(pdi));
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
            manualWake(device, map, static_cast<Byte>(pdi));
#endif
        }
    }
    mismatches();
    fifoFailure();
    fifoWriteFailure();
    return failures ? 1 : 0;
}
#else
int main() {}
#endif
