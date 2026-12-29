#pragma once

#include "Campaign.h"

namespace bringup::options {

using namespace lan925x;
using campaign::finish;
using Code = OperationCode;

struct Settings {
    std::uint32_t firmware;
    std::uint16_t straps;
    std::uint32_t words, word;
    std::uint16_t original, replacement;
    PinPackage package;
    unsigned route, occupied;
    const std::uint8_t* image;
};

inline OperationResult validate(const CompatibilityResult& r, const Settings& s) {
    auto result = r.detail;
    if (result.code == Code::Success &&
        (r.validation.straps != s.straps || r.validation.deviceEmulation != false))
        result.code = Code::ConfigurationMismatch;
    return result;
}

inline OperationResult startup(Controller& chip, const Settings& s, std::int64_t end, bool stepped) {
    if (!stepped) return validate(chip.startup(end,{8,8,4}),s);
    Controller::Startup work(chip);
    return validate(finish(work,work.start(end,{8,8,4})),s);
}

inline OperationResult scratch(Controller& chip, unsigned address, unsigned size, bool restore,
                               bool readOnly, std::int64_t end) {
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
    if (readOnly) {
        campaign::bytes(saved,size);
        return r;
    }
    for (unsigned i = 0; i < size; ++i)
        data[i] = static_cast<std::uint8_t>(address + 17 * i + 31 * (address >> 12));
    r = put(data);
    if (r.code != Code::Success) return r;
    r = get(data);
    if (r.code != Code::Success) return r;
    campaign::bytes(data,size);
    if (!restore) return r;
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

#if LAN925X_ENABLE_EEPROM_EMULATION
template<class Observe, class Delay>
OperationResult emulation(Controller& chip, const Settings& s, unsigned stage, std::int64_t end,
                          Observe observe, Delay wait) {
    if (stage == 8 || stage == 9) return {}; // No host operation for external straps or stopped owner.
    Controller::EepromEmulation work(chip);
    ConfigImage image{};
    for (unsigned i = 0; i < image.size(); ++i) image[i] = s.image[i];
    const unsigned count = stage == 0 || stage == 3 || stage == 6 || stage == 7 ? 2 : 1;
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
        if (stage == 5) r = work.finish(EepromEmulatedError::Checksum);
        else if (cmd == EepromEmulatedCommand::Reload) r = work.supplyConfiguration(image);
        else if (cmd == EepromEmulatedCommand::Read) r = work.supply(s.image + 2 * word,2);
        else {
            if (r.request->writeWord != 0x5aa5) return {};
            r = work.finish();
        }
        while (r.detail.code == Code::Pending) {
            if (r.checkAfterUs && *r.checkAfterUs > observe()) wait(5);
            r = work.check();
        }
        if (r.detail.code != Code::Success) return r.detail;
    }
    if (count != 2) return OperationResult{Code::Success};
    auto idle = finish(work,work.poll(end,4));
    if (idle.detail.code != Code::Success || idle.request) return idle.detail;
    return startup(chip,s,end,true);
}
#endif

template<class Observe, class Delay>
OperationResult execute(Controller& chip, const Settings& s, Trial t, Observe observe, Delay wait) {
    const auto end = deadline(observe(),60000);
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
        if (r.maintenance) {
            const auto& m = *r.maintenance;
            std::printf("phy %u %u %u %u\n",unsigned(m.action),m.faultType.value_or(255),
                        m.distance.value_or(255),m.matchedLength.value_or(255));
        }
        return r.detail;
    }
#endif
#if LAN925X_ENABLE_EEPROM_WRITE
    case 3: case 4: {
        Controller::EepromMaintenance work(chip);
        const auto r = finish(work,t.a == 3 ?
            work.startWrite(s.word,s.words,s.original,s.replacement,end,32,4) : work.startReload(end,32,4));
        std::printf("word %lu %u %u %u\n",static_cast<unsigned long>(r.wordAddress),
                    r.before.value_or(0),r.after.value_or(0),unsigned(r.change.launch));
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
            default: break;
            }
            if (route.sources) {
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
        for (const auto dev : {MmdDevice::Pcs,MmdDevice::AutoNegotiation,MmdDevice::Vendor1}) {
            for (const auto index : {5u,6u}) {
                Controller::Mii work(chip);
                auto r = finish(work,work.startMmdRead(MiiPhy::A,{dev,index},end,8,4));
                if (r.detail.code != Code::Success) return r.detail;
                std::printf("mmd %u %u %u\n",unsigned(dev),index,r.data.value_or(0));
            }
        }
        return initial;
    }
#endif
    case 7: {
        const auto original = chip.readUserRam(1,1,end,4);
        if (!original.value) return original.detail;
        auto r = chip.writeUserRam(1,1,0xA5,end,4).detail;
        if (r.code != Code::Success) return r;
        const auto observed = chip.readUserRam(1,1,end,4);
        if (observed.value != 0xA5) return observed.detail.code == Code::Success ?
            OperationResult{Code::ConfigurationMismatch} : observed.detail;
        r = chip.writeUserRam(1,1,*original.value,end,4).detail;
        if (r.code != Code::Success) return r;
        const auto restored = chip.readUserRam(1,1,end,4);
        if (restored.value != original.value && restored.detail.code == Code::Success)
            return OperationResult{Code::ConfigurationMismatch};
        return restored.detail;
    }
    case 8: return scratch(chip,t.c ? t.c : 0x1100,t.b ? 128u : 16u,true,false,end);
    case 9: return campaign::handoff(chip,{Action::Manager,0,0,0},end,wait);
    case 10: return chip.readIrq(end).detail;
    case 11: {
        Controller::DcRead work(chip);
        return finish(work,work.start(DcSource::System,end,4)).detail;
    }
    case 12:
        std::puts("cut armed");
        if (std::fflush(stdout) || std::ferror(stdout)) return {};
        return scratch(chip,t.c ? t.c : 0x1100,16,false,false,end);
#if LAN925X_ENABLE_MULTI_LANE
    case 13: case 14: {
        if (t.b) {
            const auto entry = chip.setSqi(true,end);
            if (entry.code != Code::Success) return entry;
        }
        auto r = scratch(chip,0x1100,4,true,false,end);
        if (r.code != Code::Success || !t.b) return r;
        return chip.setSqi(false,end);
    }
#endif
    default: return {};
    }
}

} // namespace bringup::options
