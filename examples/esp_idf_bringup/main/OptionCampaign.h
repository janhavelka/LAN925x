#pragma once

#include "Campaign.h"

namespace bringup::options {

using namespace lan925x;
using campaign::finish;
using campaign::SilentPort;
using Code = OperationCode;

#if LAN925X_ENABLE_EEPROM_EMULATION
inline OperationResult externalStraps(EmulationPorts endpoints, StartupBoard board) {
    board.addressBytes = 1;
    if (auto* spi = std::get_if<EmulationSpiPorts>(&endpoints)) {
        spi->bootProfile.externalEepromDefaults = true;
        spi->loadedProfile.externalEepromDefaults = true;
    }
    Controller chip(endpoints,board);
    Controller::EepromEmulation work(chip);
    return work.poll(60000,4).detail;
}
#endif

struct Settings {
    std::uint32_t firmware;
    std::uint16_t straps;
    std::uint32_t words, word;
    std::uint16_t original, replacement;
    PinPackage package;
    unsigned route, occupied;
    const std::uint8_t* image;
};

inline OperationResult startup(Controller& chip, const Settings& s, std::int64_t end, bool stepped) {
    if (!stepped) return Fixture::validate(chip.startup(end,{8,8,4}),s.straps);
    Controller::Startup work(chip);
    return Fixture::validate(finish(work,work.start(end,{8,8,4})),s.straps);
}

inline OperationResult scratch(Controller& chip, unsigned address, unsigned size,
                               std::int64_t end) {
    std::uint8_t saved[128]{}, data[128]{};
    if (size > sizeof saved) return {};
    Controller::FifoRead read(chip);
    Controller::FifoWrite write(chip);
    const auto get = [&](std::uint8_t* target) {
        return finish(read, read.startScratch({address,size,SmDirection::PdiRead},
            {address,size,{target,nullptr,size}},end,16)).detail;
    };
    const auto put = [&](const std::uint8_t* source) {
        return finish(write, write.startScratch({address,size,SmDirection::PdiWrite},
            {address,size,{nullptr,source,size}},end,16)).detail;
    };
    auto r = get(saved);
    if (r.code != Code::Success) return r;
    for (unsigned i = 0; i < size; ++i)
        data[i] = static_cast<std::uint8_t>(address + 17 * i + 31 * (address >> 12));
    r = put(data);
    if (r.code != Code::Success) return r;
    r = get(data);
    if (r.code != Code::Success) return r;
    campaign::bytes(data,size);
    for (unsigned i = 0; i < size; ++i) {
        if (data[i] != static_cast<std::uint8_t>(address + 17 * i + 31 * (address >> 12))) {
            r.code = Code::ConfigurationMismatch;
            return r; // The independent supervisor owns recovery on a failed check.
        }
    }
    r = put(saved);
    if (r.code != Code::Success) return r;
    r = get(data);
    if (r.code == Code::Success && std::memcmp(data,saved,size)) r.code = Code::ConfigurationMismatch;
    return r;
}

inline OperationResult userScratch(Controller& chip, unsigned index, std::int64_t end) {
    const auto original = chip.readUserRam(index,1,end,4);
    if (original.detail.code != Code::Success || !original.value) return original.detail;
    auto result = chip.writeUserRam(index,1,0xA5,end,4).detail;
    if (result.code != Code::Success) return result;
    const auto observed = chip.readUserRam(index,1,end,4);
    if (observed.value != 0xA5) return observed.detail.code == Code::Success ?
        OperationResult{Code::ConfigurationMismatch} : observed.detail;
    result = chip.writeUserRam(index,1,*original.value,end,4).detail;
    if (result.code != Code::Success) return result;
    auto restored = chip.readUserRam(index,1,end,4);
    if (restored.detail.code == Code::Success) {
        if (restored.value != original.value) restored.detail.code = Code::ConfigurationMismatch;
        else std::printf("user %u %u %u %u\n",index,unsigned(*original.value),
                         unsigned(*observed.value),unsigned(*restored.value));
    }
    return restored.detail;
}

#if LAN925X_ENABLE_EEPROM_EMULATION
template<class Observe, class Delay>
OperationResult serveEeprom(Controller& chip, const Settings& s, unsigned stage, std::int64_t end,
                            Observe observe, Delay wait) {
    Controller::EepromEmulation work(chip);
    ConfigImage image{};
    for (unsigned i = 0; i < image.size(); ++i) image[i] = s.image[i];
    const unsigned count = stage == 0 || stage == 3 || stage == 6 || stage == 7 ? 2 : 1;
    OperationResult last{};
    for (unsigned i = 0; i < count; ++i) {
        EepromEmulationResult r{};
        for (unsigned poll = 0; poll < 64; ++poll) {
            r = finish(work,work.poll(end,4));
            if (r.detail.code != Code::Success) return r.detail;
            if (r.request) break;
            wait(100);
        }
        if (!r.request) {
            r.detail.code = Code::NotReady;
            return r.detail;
        }
        const auto cmd = r.request->command;
        const auto word = r.request->wordAddress;
        std::printf("eeprom %u %lu\n",unsigned(cmd),static_cast<unsigned long>(word));
        const auto expected = count == 2 ? EepromEmulatedCommand::Reload :
                              stage == 2 ? EepromEmulatedCommand::Write : EepromEmulatedCommand::Read;
        if (cmd != expected || word != (count == 2 ? 4 * i : 16) || word >= s.words) return {};
        if (stage == 4 || (stage == 6 && i == 1)) {
            // Withhold the answer. Wait only for expiry or independent generation invalidation.
            for (unsigned sample = 0; sample < 65 && observe() < end; ++sample) wait(1000);
            return work.check().detail;
        }
        const auto complete = [&](EepromEmulationResult step) {
            while (step.detail.code == Code::Pending) {
                if (step.checkAfterUs && *step.checkAfterUs > observe()) wait(5);
                step = work.check();
            }
            return step;
        };
        if (cmd == EepromEmulatedCommand::Write) {
            if (r.request->writeWord != 0x5aa5) return {};
        } else if (stage != 5) {
            if (s.words - word < 4) return {};
            r = complete(cmd == EepromEmulatedCommand::Reload ?
                         work.supplyConfiguration(image) : work.supply(s.image + 2 * word,8));
            if (r.detail.code != Code::Success) return r.detail;
        }
        // DATA staging leaves the request open. Acknowledge once, only
        // after all eight bytes have retired or for the explicit error.
        r = complete(stage == 5 ? work.finish(EepromEmulatedError::Checksum) : work.finish());
        if (r.detail.code != Code::Success) return r.detail;
        last = r.detail;
    }
    if (count != 2) return last;
    auto idle = finish(work,work.poll(end,4));
    if (idle.detail.code != Code::Success) return idle.detail;
    if (idle.request) {
        idle.detail.code = Code::ConfigurationMismatch;
        return idle.detail;
    }
    return startup(chip,s,end,true);
}

template<class Observe, class Delay>
OperationResult emulation(Controller& chip, const Settings& s, unsigned stage, std::int64_t end,
                          Observe observe, Delay wait) {
    if (stage >= 8) return {}; // Never run silent controls through the live port.
    if (stage >= 1 && stage <= 5) {
        const auto initial = serveEeprom(chip,s,0,end,observe,wait);
        if (initial.code != Code::Success) return initial;
        std::puts("peer ready");
        if (std::fflush(stdout) || std::ferror(stdout)) return {};
    }
    return serveEeprom(chip,s,stage,end,observe,wait);
}
#endif

template<class Observe, class Delay>
OperationResult execute(Controller& chip, const Settings& s, Trial t, Observe observe, Delay wait) {
    // Multiple MMD claims for a filter and the stimulus interval share
    // one absolute bound. No operation gets a fresh deadline on each poll.
    const auto end = deadline(observe(),t.a == 5 || t.a == 6 ? 400000 : 60000);
    if (t.a == 15) return chip.writeUserRam(0,1,0x55,end,4).detail;
    if (t.a == 16) return chip.probeHost(end,4).detail;
    if (t.a == 18) return {}; // The other interface is never driven.
#if LAN925X_ENABLE_EEPROM_EMULATION
    if (t.a == 19) return emulation(chip,s,t.b,end,observe,wait);
#endif
    const auto initial = startup(chip,s,end,t.a != 1 || t.b != 0);
    if (initial.code != Code::Success || t.a == 1) return initial;
    switch (t.a) {
#if LAN925X_ENABLE_PHY_MAINTENANCE
    case 2: {
        Controller::Mii work(chip);
        const auto link = t.c == 13 || (t.b & 2) ? PhyLink::Up100 : PhyLink::Down;
        auto r = work.startMaintenance({static_cast<MiiPhy>(t.b & 1),ExternalPhy::Medium::Copper,
                                        link,static_cast<PhyAction>(t.c)},end,32,8,4);
        while (r.detail.code == Code::Pending) {
            if (r.maintenance && r.maintenance->testActive) wait(2000);
            r = work.check();
        }
        if (r.detail.code == Code::Success && r.maintenance) {
            const auto& m = *r.maintenance;
            std::printf("phy %u %u %u %u %u\n",unsigned(m.action),unsigned(m.faultType.value_or(255)),
                        unsigned(m.distance.value_or(255)),unsigned(m.matchedLength.value_or(255)),
                        unsigned(m.faultType ? r.data.value_or(0) : 0));
        }
        return r.detail;
    }
#endif
#if LAN925X_ENABLE_EEPROM_WRITE
    case 3: case 4: {
        Controller::EepromMaintenance work(chip);
        auto r = t.a == 3 ? work.startWrite(s.word,s.words,s.original,s.replacement,end,32,4) :
                            work.startReload(end,32,4);
        while (r.detail.code == Code::Pending) {
            // A negative control can only inspect the initial ownership,
            // busy and write-enable checks. Never proceed to a claim if
            // the fixture unexpectedly permits a write.
            if (t.b && r.configuration) return OperationResult{Code::Invalidated};
            r = work.check();
        }
        std::printf("word %lu %u %u %u %u\n",static_cast<unsigned long>(r.wordAddress),
                    r.before.value_or(0),r.after.value_or(0),unsigned(r.change.launch),unsigned(r.verifyReadRepeats));
        return r.detail;
    }
#endif
#if LAN925X_ENABLE_POWER && LAN925X_ENABLE_WAKE
    case 5: {
        Controller::Power power(chip);
        Controller::Wake sources(chip);
        const auto mode = static_cast<PowerMode>(t.c / 16);
        const auto cause = t.c % 16;
        const auto phy = static_cast<MiiPhy>(t.b);
        const SleepRequest sleep{mode,mode == PowerMode::D1 || mode == PowerMode::D2,mode == PowerMode::D3};
        if (mode == PowerMode::D3) {
            Controller::Mii mi(chip);
            for (auto port : {MiiPhy::A,MiiPhy::B}) {
                const auto down = finish(mi,mi.startPhyPowerDown(port,true,end,8,4));
                if (down.detail.code != Code::Success) return down.detail;
            }
        }
        if (mode != PowerMode::D0) {
            const auto r = finish(power,power.startSelect(sleep,end));
            if (r.detail.code != Code::Success) return r.detail;
        }
        if (mode != PowerMode::D3) {
            WakeRequest route{};
            route.phy = phy;
            route.route = {static_cast<WakePin>(s.route),s.package,static_cast<std::uint8_t>(s.occupied)};
            route.mac = {2,0,0,0,0,0x87};
            switch (cause) {
            case 1: case 3: case 8: route.sources = wake::magic; break;
            case 2:
                route.sources = wake::filter;
                route.filter.offset = 14;
                route.filter.length = 4;
                route.filter.sample[1] = 1; route.filter.sample[2] = 2; route.filter.sample[3] = 3;
                route.filter.mask[0] = 0x0F;
                break;
            case 5: route.sources = wake::energy; break;
            case 6: route.sources = wake::linkUp; break;
            case 7: route.sources = wake::linkDown; break;
            case 10: route.sources = wake::broadcast; break;
            case 11: route.sources = wake::address; break;
            default: break;
            }
            if (route.route.pin == WakePin::Irq) {
                auto irqResult = chip.setIrqSources(irq::power,end);
                if (irqResult.code != Code::Success) return irqResult;
                irqResult = chip.configureIrq(IrqPin::OpenDrainLow,true,0,false,end);
                if (irqResult.code != Code::Success) return irqResult;
            }
            // Zero sources actively clears the mask for the negative
            // controls. Do not rely on settings left by a previous run.
            {
                auto armed = finish(sources,sources.startArm(route,end,8,4));
                if (armed.detail.code != Code::Success) return armed.detail;
                if (cause == 8) {
                    route.phy = static_cast<MiiPhy>(t.b ^ 1);
                    armed = finish(sources,sources.startArm(route,end,8,4));
                    if (armed.detail.code != Code::Success) return armed.detail;
                }
            }
        }
        if (mode != PowerMode::D0) {
            auto r = finish(power,power.startSleep(sleep,end,8,4));
            if (r.detail.code != Code::Success) return r.detail;
            std::puts("stimulus");
            if (std::fflush(stdout) || std::ferror(stdout)) return {};
            wait(20000);
            // The chosen stimulus window closes before this explicit access.
            // Independent capture decides whether the earlier trigger woke the chip.
            r = finish(power,power.startWake(end,32));
            if (r.detail.code != Code::Success) return r.detail;
            const auto fresh = startup(chip,s,end,true);
            if (fresh.code != Code::Success || mode == PowerMode::D3) return fresh;
        } else {
            std::puts("stimulus");
            if (std::fflush(stdout) || std::ferror(stdout)) return {};
            wait(20000);
        }
        auto result = finish(sources,sources.startObserve(phy,end,8,4));
        if (result.detail.code != Code::Success) return result.detail;
        std::printf("wake %u %u\n",unsigned(phy),result.interrupts.value_or(0));
        if (cause == 8) {
            const auto other = static_cast<MiiPhy>(t.b ^ 1);
            result = finish(sources,sources.startObserve(other,end,8,4));
            if (result.detail.code == Code::Success)
                std::printf("wake %u %u\n",unsigned(other),result.interrupts.value_or(0));
        }
        return result.detail;
    }
#endif
#if LAN925X_ENABLE_PHY_MMD
    case 6: {
        // The cold/defaults trial performs a fixed sequence of independent
        // MMD selections and claims. Allow time for their verified releases.
        const auto phy = static_cast<MiiPhy>(t.b);
        OperationResult result{};
        constexpr MmdSelector fields[]{
            {MmdDevice::Pcs,5}, {MmdDevice::Pcs,6}, {MmdDevice::AutoNegotiation,5},
            {MmdDevice::AutoNegotiation,6}, {MmdDevice::Vendor1,5}, {MmdDevice::Vendor1,6},
            {MmdDevice::Vendor1,8}, {MmdDevice::Pcs,20}, {MmdDevice::AutoNegotiation,60},
            {MmdDevice::AutoNegotiation,61}, {MmdDevice::Pcs,22},
        };
        const unsigned count = t.c ? 11 : 7;
        for (unsigned i = 0; i < count; ++i) {
            const auto field = fields[i];
            Controller::Mii work(chip);
            const auto r = finish(work,field.index == 22 ? work.startConsumeWakeErrors(phy,end,8,4) :
                                  work.startMmdRead(phy,field,end,8,4));
            if (r.detail.code != Code::Success) return r.detail;
            std::printf("mmd %u %lu %u\n",unsigned(field.device),static_cast<unsigned long>(field.index),
                        r.data.value_or(0));
            result = r.detail;
        }
        return result;
    }
#endif
    case 7: {
        if (t.b) {
            const auto even = userScratch(chip,0,end);
            if (even.code != Code::Success) return even;
        }
        return userScratch(chip,1,end);
    }
    case 8: return scratch(chip,t.c ? t.c : 0x1100,t.b ? 128u : 16u,end);
    case 9: return campaign::handoff(chip,{Action::Manager,0,0,0},end,wait);
    case 10: {
        const auto irq = chip.readIrq(end);
        if (!irq.snapshot) return irq.detail;
        const auto& snapshot = *irq.snapshot;
        std::printf("irq %lu %lu\n",static_cast<unsigned long>(snapshot.status),
                    static_cast<unsigned long>(snapshot.enabled));
#if LAN925X_ENABLE_BECKHOFF_SPI
        if (snapshot.beckhoffEvents)
            std::printf("event %u %lu\n",unsigned(snapshot.beckhoffEvents->bytes),
                        static_cast<unsigned long>(snapshot.beckhoffEvents->value));
#endif
        return irq.detail;
    }
    case 11: {
        Controller::DcRead work(chip);
        OperationResult result{};
        for (unsigned sample = 0; sample < 2; ++sample) {
            const auto time = finish(work,work.start(DcSource::System,end,4));
            if (!time.sample) return time.detail;
            std::printf("dc %llu\n",static_cast<unsigned long long>(
                std::get<SystemTime<std::uint64_t>>(time.sample->value).ns));
            result = time.detail;
            if (!sample) wait(1000);
        }
        return result;
    }
    case 12: {
        std::puts("cut armed");
        if (std::fflush(stdout) || std::ferror(stdout)) return {};
        // Only the separately selected direct write may change the peer's
        // saved scratch bytes. A missed read trigger cannot reach a write.
        std::uint8_t data[16]{};
        if (t.b == 2) {
            for (unsigned i = 0; i < sizeof data; ++i) data[i] = std::uint8_t(31 + 17 * i);
            Controller::FifoWrite write(chip);
            return finish(write,write.startScratch({0x1100,16,SmDirection::PdiWrite},
                {0x1100,16,{nullptr,data,16}},end,16)).detail;
        }
        Controller::FifoRead read(chip);
        return finish(read,read.startScratch({0x1100,16,SmDirection::PdiRead},
            {0x1100,16,{data,nullptr,16}},end,16)).detail;
    }
#if LAN925X_ENABLE_MULTI_LANE
    case 13: case 14: {
        if (t.b) {
            const auto entry = chip.setSqi(true,end);
            if (entry.code != Code::Success || t.a == 14) return entry;
        } else if (t.a == 14) {
            std::uint8_t data[4]{};
            Controller::FifoRead read(chip);
            return finish(read,read.startScratch({0x1100,4,SmDirection::PdiRead},
                {0x1100,4,{data,nullptr,4}},end,16)).detail;
        }
        auto r = scratch(chip,0x1100,4,end);
        if (r.code != Code::Success || !t.b) return r;
        return chip.setSqi(false,end);
    }
#endif
    default: return {};
    }
}

} // namespace bringup::options
