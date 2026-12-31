#pragma once

// Only the SPI callback types cross the boundary to the driver.
#include <LAN925x/HostProbe.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <limits>
#include <optional>
#include <vector>

namespace fixture {

using Byte = std::uint8_t;
using Word = std::uint32_t;
using Bytes = std::vector<Byte>;

// Table 5-1 in DS00001909A, DS00003421B and DS00003422B.
// Physical wiring and loaded configuration are independent of the caller's profile.
struct Map {
    std::uint16_t part;
    Byte pdi;
    std::uint16_t byteTest, hwCfg, idRev;
};
inline constexpr Map compat52{0x9252, 0x80, 0x0064, 0x0074, 0x0050};
inline constexpr Map compat53{0x9253, 0x80, 0x0064, 0x0074, 0x0050};
inline constexpr Map compat54{0x9254, 0x80, 0x0064, 0x0074, 0x0050};
inline constexpr Map direct53{0x9253, 0x82, 0x3064, 0x3074, 0x3050};
inline constexpr Map direct54{0x9254, 0x82, 0x3064, 0x3074, 0x3050};

class ChipModel;

struct Bus {
    std::int64_t nowUs{10};
    ChipModel* selected{};
    std::size_t sessions{};

    void advance(std::int64_t delta) {
        using Limits = std::numeric_limits<std::int64_t>;
        if (delta > 0 && nowUs > (Limits::max)() - delta) nowUs = (Limits::max)();
        else if (delta < 0 && nowUs < (Limits::min)() - delta) nowUs = (Limits::min)();
        else nowUs += delta;
    }
};

// Offsets are counts of complete bytes from CS assertion, including the header.
// stopAfter ends clocks. loseAfter drops MISO from that point, clocks continue.
// Other faults latch if the wire reaches that boundary. report can even simulate
// a lying adapter, without changing the device or the wire transcript.
struct Fault {
    bool refuse{};
    std::optional<std::size_t> stopAfter, loseAfter, resetAfter, lateAfter, stickAfter, releaseAfter;
    std::optional<lan925x::SpiTransfer> report;
    std::optional<Word> corruptReply;
    // Force busy at a particular sampling edge, independently of transfer status.
    // DS00003421B pp. 176,327 and DS00003422B pp. 197,349.
    bool busyAtCommand{};
    unsigned busyAtOutput{}, busyAtCommit{}; // One-based internal units. Zero disables.
    bool incompleteWriteByte{}; // Extra 1-7 clocks after a direct WRITE cut at stopAfter.
    std::optional<bool> stuckWaitLevel;
    std::size_t stuckFrom{}, sampleErrorAt{};
    std::size_t reportFrom{};
};

enum class Error {
    None, Refused, Short, Opcode, Address, Length, Dummy, Si, NotReady, Busy, Command, Rights, Unsupported
};

struct Session {
    Bytes requested, miso;
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    std::optional<lan925x::LaneFrame> phases{};
#endif
    std::vector<std::size_t> segments, pinOffsets;
    std::vector<std::int64_t> segmentTimes;
    std::int64_t selectedUs{}, retiredUs{};
    std::vector<std::uint16_t> directAddresses; // ESC bytes, excluding alignment clocks.
    Bytes directUnits; // Valid bytes in each internal fetch or posted write.
    std::int64_t deadline{};
    std::size_t clocked{};
    std::size_t coreBytesWritten{};
    std::uint16_t csrAddress{};
    std::size_t csrWidth{};
    Error error{};
    bool wake{}, staged{}, launched{}, completed{}, coreRead{}, coreWrite{}, reset{}, released{};
    bool systemWriteUncertain{}; // Partial direct-map DWORD at risk on this or a later CS rise.
    Byte acknowledged{};
    Byte activationCleared{}; // Individual change, even while AL bit 4 remains set.
    lan925x::SpiTransfer reported{};

    void recordCore(bool write, std::size_t width) {
        if (write) coreBytesWritten += width;
        coreWrite |= write;
        coreRead |= !write;
    }
};

// Extend these dispatch points for system registers, SM buffers, events,
// clocks, EEPROM and MII/PHY transactions (core). Return false for unmapped
// accesses. The callback owns rights and effects for the fields it adds.
using Access = std::function<bool(std::uint16_t address, std::size_t width, bool write, Word& data)>;
struct Hooks {
    Access system, core;
    std::function<void(bool chip)> reset; // false for DIGITAL_RST, absent for core-only reset
    std::function<void(Word)> moduleReset; // Single module selected in RESET_CTL.
    std::function<void()> alDeasserted;
    std::function<void()> selected, observing, wakeReady, powerAccess;
};

// Independent compatibility FIFOs. A status read may allow another core
// step. A test can instead schedule individual steps or hold BUSY forever.
struct ProcessFifo {
    Word address{}, remaining{};
    std::deque<Word> words;
    bool busy{}, aborting{}, stall{}, holdCompletion{}, holdAbort{};
    std::size_t coreBytes{}, hostWords{};
    std::optional<std::size_t> pauseWriteAt; // Core bytes, even inside a queued DWORD.
};

// Configured independently of driver declarations. Keep the read slot fixed
// until the last byte even when the producer publishes several more images.
struct SyncBuffer {
    Word base{}, length{};
    bool mailbox{}, networkWrites{};
    Byte producer{}, consumer{}, latest{3};
    unsigned writes{}, reads{}, denied{};
};

class ChipModel {
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    friend struct ParallelModel;
#endif
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    friend struct BeckhoffModel;
#endif
    Bus privateBus{};
public:
    explicit ChipModel(Map wiring) : bus(privateBus), map(wiring) { powerUp(); }
    ChipModel(Map wiring, Bus& shared) : bus(shared), map(wiring) { powerUp(); }
    ChipModel(const ChipModel&) = delete;
    ChipModel& operator=(const ChipModel&) = delete;

    // Apply an independently checked SPI image (tables 12-3 and 11-4).
    bool initialSpiConfiguration(const std::array<Byte, 16>& image) {
        return applySpiConfiguration(image, true);
    }

private:
    bool applySpiConfiguration(const std::array<Byte, 16>& image, bool first) {
        if (image[0] != map.pdi || (map.pdi != 0x80 && map.pdi != 0x82)) return false;
        const Byte link = (first ? image[1] : core[0x141]) & 0x72;
        core[0x141] = Byte(link | (core[0x141] & 0x0C) | (image[1] & 1));
        if (map.part != 0x9252) {
            core[0x150] = image[2] & 7;
            interruptOutput = (image[2] & 4) != 0; // 53/54 section 9.2.7
        }
        core[0x151] = image[3];
        for (unsigned i = 0; i < 2; ++i) {
            core[0x982+i] = image[4+i];
            core[0x152+i] = image[6+i];
            if (first) core[0x012+i] = image[8+i];
        }
        // ASIC bit 15 and MI status bit 2 reflect the same first-load setting.
        const Byte led = map.part == 0x9252 ? 0 : 0x40;
        core[0x142] = Byte(image[10] & (0x80 | led));
        core[0x143] = Byte(((first ? image[11] : core[0x143]) & 0x80) | (image[11] & led));
        if (first) core[0x510] = Byte((core[0x510] & 0xFB) | ((image[11] >> 5) & 4));
        return true;
    }

public:
    Bus& bus;
    Map map; // A scripted EEPROM load may change the PDI map.
    Hooks hooks{};
    std::uint16_t revision{0x1234};
    Word generation{4};
    bool sqi{};
    Byte polarity{4}; // Synthetic HW_CFG reset straps.
    Byte errorCode{};
    std::int64_t elapsed{3};
    bool asleep{}, waitingForRise{}, stuck{};
    Word power{}; // PMT_CTRL, excluding live READY.
    bool disableArmed{}, spiWake{true};
    std::size_t wakeDelay{}; // Low READY reads after the ignored cycle.
    std::array<unsigned,3> powerDownResets{};

    bool clockOutputStopped() const {
        return map.part != 0x9252 && asleep && (power >> 29) == 3;
    }

    // Inject an already qualified PME independently of the PHY filters.
    void wakeEvent() {
        if (asleep && (power & 0x08000000) && (power >> 29) != 3) wake();
    }
    // Optional SO during SPI address and first dummy (53/54 section 9.2.7).
    // Independent stimulus, including the already packed INT_STS sample.
    bool interruptOutput{};
    Byte dummyStatus{};
    // DS00003421B pp. 146-147 and DS00003422B pp. 167-168.
    // Emulate the full configuration independently of the planner.
    static constexpr std::array<Byte,39> resetCounts{
        0,0,0, 1,0,0, 1,0,0, 2,0,0, 1,0,0, 4,0,0, 0,0,0,
        0,0,0, 0,0,0, 0,0,0, 0,0,0, 3,0,0, 0,0,0};
    std::array<Byte,39> counts{resetCounts};
    unsigned configurations{};
    std::size_t readyLowReads{}, busyReads{}, eepromBusyReads{};
    Bytes eeprom; // Fitted image in byte order. Survives reset.
    unsigned readDelay{1}, eepromReads{};
    Byte readError{}; // High status byte at completion.
    bool ignoreClaim{}, ignoreRead{}, ignoreRelease{};
    unsigned writeDelay{1}, reloadDelay{1}, eepromWrites{}, eepromReloads{};
    unsigned storeUs{}, eepromClears{};
    Byte writeError{}, reloadError{};
    bool ignoreWrite{}, ignoreReload{}, writeProtected{};

    // Independent completion, including after a lost CSR reply. Reload
    // assumes a checked image for the same wiring. Inject checksum errors
    // with reloadError. No power cycle or first-load settings here.
    void finishEeprom() {
        if (!eepromCommand) return;
        const auto cmd = eepromCommand;
        eepromCommand = 0;
        auto& status = core[0x503];
        status = storageNack ? 32 : cmd == 1 ? readError : cmd == 2 ? writeError : reloadError;
        if (status) return;
        if (cmd == 4) {
            std::array<Byte,16> image{};
            if (eeprom.size() < image.size()) { status = 32; return; }
            std::copy_n(eeprom.begin(), image.size(), image.begin());
            if (!applySpiConfiguration(image, false)) status = 16;
            return;
        }
        const unsigned n = cmd == 2 ? 2u : map.part == 0x9252 ? 4u : 8u;
        if (eepromOffset > eeprom.size() || n > eeprom.size() - eepromOffset) status = 32;
        else if (cmd == 1)
            std::copy_n(eeprom.begin() + eepromOffset, n, core.begin() + 0x508);
        else if (!writeProtected) {
            std::copy_n(eepromWord.begin(), n, eeprom.begin() + eepromOffset);
            storeStarted = bus.nowUs;
        }
    }
    // MDIO address, then register number. External PHY presence is
    // independent of the host's declaration (a back-to-back link has none).
    std::array<std::array<std::uint16_t,32>,3> phys{};
    // DS00003421B pp.199-202,255-260 and DS00003422B pp.220-223,276-281.
    // The test fixture supplies its own synthetic PHY_TSTWRITE address.
    std::optional<Byte> testWriteRegister{};
    struct Dcq {
        unsigned step{}, captures{};
        bool testMode() const { return step >= 3; }
        bool prepared() const { return step == 5; }
        bool prepare(bool testWrite, std::uint16_t value) {
            constexpr std::uint16_t sequence[]{0x400,0,0x400,0x7200,0x4401};
            if (step >= 5 || testWrite != (step == 3) || value != sequence[step]) return false;
            ++step;
            return true;
        }

        // Programmed values are readable immediately. Only an enable
        // edge transfers filter, scale, mode and thresholds to the logic.
        std::uint16_t config{0x146E}, activeConfig{0x146E};
        std::array<std::uint16_t,7> thresholds{163,130,103,82,65,52,41};
        std::array<std::uint16_t,7> activeThresholds{thresholds};
        std::array<std::uint16_t,5> captured{}; // MMD 30.16-20
        std::uint16_t mean{}, mse{}, worstMse{};
        Byte sqi{}, worstSqi{}, peak{}, worstPeak{};
        bool fresh{};

        // Stimulus after filtering and scaling. Inject exceptional raw
        // codes in single-sample windows (mixed validity is unspecified).
        void sample(std::uint16_t slicer, std::uint16_t error, Byte maximum) {
            if (!prepared() || (config & 0xA0) != 0x20) return;
            mean = slicer;
            mse = error & 0x3FF;
            peak = maximum;
            sqi = 0;
            for (auto limit : activeThresholds)
                if ((mse & 0x1FF) <= limit) ++sqi;
            worstMse = fresh ? std::max(mse,worstMse) : mse;
            worstSqi = fresh ? std::min(sqi,worstSqi) : sqi;
            worstPeak = fresh ? std::max(peak,worstPeak) : peak;
            fresh = true;
        }

        bool write(unsigned index, std::uint16_t value) {
            if (index == 21) {
                if (value & 0x7FFF) return false;
                if (value) {
                    ++captures;
                    captured = {mean,mse,worstMse,std::uint16_t((worstSqi << 5) | (sqi << 1)),
                                std::uint16_t((worstPeak << 8) | peak)};
                    fresh = false; // Register descriptions restart the window on capture.
                }
            } else if (index == 22) {
                if (!(config & 32) && (value & 32)) {
                    activeConfig = value;
                    activeThresholds = thresholds;
                }
                config = value;
                if (config & 0x80) {
                    fresh = false;
                    mean = mse = worstMse = sqi = worstSqi = peak = worstPeak = 0;
                }
            } else if (index >= 23 && index <= 29 && value <= 511) {
                thresholds[index-23] = value;
            } else return false;
            return true;
        }

        std::uint16_t read(unsigned index) const {
            if (index <= 20) return captured[index-16];
            if (index == 21) return 0; // Capture self-clears.
            if (index == 22) return config;
            return thresholds[index-23];
        }
    };
    // PHY 13 holds the function and device, 14 the retained index.
    // Tables 11-14 / 10-15. Keep the two integrated PHYs independent.
    struct ExtendedPhy {
        Dcq dcq{};
        std::uint16_t wol{}, filter{}, crc{};
        std::array<std::uint16_t,8> masks{}; // ascending PCS register order
        std::array<std::uint16_t,3> mac{{65535,65535,65535}};
        std::uint16_t capability{}, errors{}, advertisement{}, partner{}, reservedControl{};
        unsigned consumed{};
        void wakeError() { if (errors != 65535) ++errors; }
    };
    std::array<ExtendedPhy,3> extended{};
    void signalSample(unsigned address, std::uint16_t mean, std::uint16_t mse, Byte peak) {
        if (extended[phyA()].dcq.prepared() && extended[1].dcq.prepared())
            extended.at(address).dcq.sample(mean,mse,peak);
    }
    struct Cable {
        std::array<std::uint16_t,2> result{}; // MDI / MDIX, type and electrical length
        unsigned delay{1}, remaining{}, starts{}, resets{}, restarts{};
        bool stuck{};
    };
    std::array<Cable,3> cables{};
    std::optional<Word> phyDefaults{};
    Word linkDefaults() const {
        return phyDefaults.value_or(((core[0xE05] & 1) ? 0x02800000u : 0u) |
                                    ((core[0xE05] & 16) ? 0x05000000u : 0u));
    }
    // Link edges drive INT9 and INT4. Seed other primary signals
    // separately from register 29's latched evidence.
    std::array<std::uint16_t,3> primaryInterrupts{};
    std::array<bool,3> wakeInterrupt{}; // WOL_INT input from the wake logic.
    std::optional<Byte> externalPhy{};
    unsigned miReadDelay{1}, miWriteDelay{1}, miReads{}, miWrites{};
    Byte miReadError{}, miWriteError{};
    bool ignoreMiClaim{}, ignoreMiRelease{}, ignoreMiRead{}, ignoreMiWrite{};
    // Markers stand in for non-default NASR settings.
    std::array<bool, 2> phyNasrModified{};
    Byte changedManagers{}; // One pending activation change per bit.
    Byte loadedWaitPin{}; // Pin bits reloaded from the synthetic external EEPROM.
    std::array<Byte, 4096> core{};
    std::array<Byte, 8192> ram{};
    ProcessFifo reader, writer;
    std::array<SyncBuffer, 8> buffers{};
    std::deque<Session> log;

    Fault& fault(std::size_t call) { // one-based exchange attempt, including refusals
        if (script.size() < call) script.resize(call);
        return script.at(call - 1);
    }

    lan925x::SpiPort port(std::size_t cap = 64) {
        return {this, cap, [](void* p) {
            auto& chip = *static_cast<ChipModel*>(p);
            if (chip.hooks.observing) chip.hooks.observing();
            return lan925x::SpiObservation{chip.bus.nowUs, chip.generation};
        }, [](void* p, const Byte* tx, Byte* rx, std::size_t n, std::int64_t until) {
            return static_cast<ChipModel*>(p)->exchange(tx, rx, n, until);
        }};
    }

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    // Figures 9-20/21. One CS owns all shifts. Decode the actual prefix
    // once, including a cut after length or a partial posted write.
    lan925x::DirectPort segments(lan925x::WaitPin pin, unsigned polls = 8) {
        return {pin,polls,
            [](void* p, const Byte* tx, Byte* rx, std::size_t n, std::int64_t until) {
                auto& chip = *static_cast<ChipModel*>(p);
                auto& s = chip.log.emplace_back();
                s.requested.assign(tx,tx+n);
                s.deadline = until;
                chip.heldFault = chip.fault(chip.log.size());
                if (chip.bus.selected || chip.heldFault.refuse) {
                    s.error = Error::Refused;
                    return s.reported = {0,0,-9,0,lan925x::ClockActivity::NotStarted};
                }
                chip.heldRx = rx;
                chip.bus.selected = &chip;
                chip.selectedSession = chip.log.size()-1;
                ++chip.bus.sessions;
                s.selectedUs = chip.bus.nowUs;
                if (chip.hooks.selected) chip.hooks.selected();
                return lan925x::SpiTransfer{0,0,0,0,lan925x::ClockActivity::Possible};
            },
            [](void* p, std::size_t offset, std::size_t n, std::int64_t) {
                return static_cast<ChipModel*>(p)->shift(offset,n);
            },
            [](void* p, bool& high) { return static_cast<ChipModel*>(p)->samplePin(high); },
            [](void* p, std::int64_t) { return static_cast<ChipModel*>(p)->finishSegments(); },
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
            [](void* p, const lan925x::LaneFrame& frame, const Byte* tx, Byte* rx, std::int64_t until) {
                auto& chip = *static_cast<ChipModel*>(p);
                auto result = chip.segments(lan925x::WaitPin::None).begin(p,tx,rx,frame.wireBytes(),until);
                chip.log.back().phases = frame;
                return result;
            },
#endif
        };
    }
#endif

#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    lan925x::LanePort lanePort(Byte pins = 4, Word idle = 105, std::size_t capacity = 64) {
        return {this,capacity,pins,idle,port().observe,
            [](void* p, const lan925x::LaneFrame& frame, const Byte* tx, Byte* rx, std::int64_t until) {
                return static_cast<ChipModel*>(p)->exchange(tx,rx,frame.wireBytes(),until,&frame);
            }};
    }
#endif

    void reset() {
        ++generation;
        reload(true, true);
    }

    // Advance the simulated reset output before sampling or changing pins.
    bool drivingReset() {
        if (held(systemStart, 80'000)) return true;
        if (systemStart) {
            latchStraps();
            systemStart.reset();
        }
        return false;
    }

    void setStrapInputs(std::uint16_t productIdBits47To32) {
        drivingReset();
        strapInputs = productIdBits47To32;
    }

    // The owner can restore CS after a failed release. A reset on either
    // device does not release a shared bus.
    void release() {
        if (bus.selected != this) return;
        if (tail) {
            auto pending = *tail;
            tail.reset();
            Session detached{};
            const bool retained = selectedSession < log.size() && log[selectedSession].error != Error::Refused;
            auto& s = retained ? log[selectedSession] : detached;
            if (pending.busy) pdiError(1);
            s.error = access(pending.address, pending.width, true, pending.data, s);
        }
        if (incompleteWrite) {
            pdiError(8);
            incompleteWrite = false;
        }
        bus.selected = nullptr;
        if (!drivingReset()) waitingForRise = false;
    }

    bool busy() const { return (command & 0x80000000u) != 0; }

    // Register 1 bit 2 is latched low (p.7 and pp.147/209/230).
    // A rising edge cannot erase a drop between management commands.
    void setPhyLink(unsigned address, bool up) {
        const bool changed = linkUp.at(address) != up;
        auto& phy = phys[address];
        const bool reportedUp = (phy[1] & 4) != 0;
        linkUp.at(address) = up;
        if (!up) phy[1] &= 0xFFFBu;
        if (!changed || (address != phyA() && address != 1)) return;

        // Tables 11-2/3 and 10-2/3, pp.129-130/188-189/209-210.
        // INT9 tracks rising LINKSTAT, INT4 a falling register 1.2.
        const unsigned edge = up ? 0x200u : reportedUp ? 0x10u : 0u;
        const auto enabled = std::uint16_t(phy[30] & edge);
        phy[29] |= enabled;
        if (enabled) latchPower(address);
        if (!(phy[17] & 64)) {
            auto& signals = primaryInterrupts[address];
            // Link loss releases link up, parallel detection fault and
            // page received. Their source flags survive until read.
            if (!up) signals &= 0xFDF9u;
            signals |= enabled;
        }
    }

    void latchPower(unsigned address) {
        power |= address == 1 ? 0x20000u : 0x10000u;
        if (hooks.powerAccess) hooks.powerAccess();
        if (power & (address == 1 ? 0x8000u : 0x4000u)) wakeEvent();
    }

    // Tables 11-2 and 10-2, note 2. Either a packet or a change to the
    // enables can raise WOL_INT. Reading PHY 29 alone leaves this level high.
    void updateWol(unsigned address) {
        const auto word = extended[address].wol;
        const bool previous = wakeInterrupt[address];
        wakeInterrupt[address] = (word & (word >> 4) & 15) != 0;
        if (!wakeInterrupt[address]) primaryInterrupts[address] &= 0xFEFF;
        else if (!previous && (phys[address][30] & 256)) {
            phys[address][29] |= 256;
            primaryInterrupts[address] |= 256;
            latchPower(address);
        }
    }

    void energy(unsigned address, bool on) {
        auto& phy = phys.at(address);
        const bool rising = on && !(phy[17] & 2);
        phy[17] = std::uint16_t((phy[17] & 0xFFFD) | (on ? 2 : 0));
        if (!on) primaryInterrupts[address] &= 0xFF7F;
        if (rising && (phy[17] & 8192) && (phy[30] & 128)) {
            phy[29] |= 128;
            primaryInterrupts[address] |= 128;
            latchPower(address);
        }
    }

    // Frame excludes FCS. Supply the receiver's length and FCS verdict.
    // Tables 11-4 and 10-4. Use the parallel byte equations independently
    // of the driver's serial CRC and reconstruct the MAC from the words.
    void packet(unsigned address, const Bytes& frame, bool valid = true) {
        auto& e = extended.at(address);
        if (!valid || frame.size() < 60) return;
        Bytes mac;
        for (auto v : e.mac) {
            mac.push_back(Byte(v >> 8));
            mac.push_back(Byte(v));
        }
        const Bytes sync(6,255);
        const bool broadcast = std::equal(sync.begin(),sync.end(),frame.begin());
        const bool exact = std::equal(mac.begin(),mac.end(),frame.begin());
        const bool group = (frame[0] & 1) != 0;
        unsigned events = (exact ? 8u : 0u) | (broadcast ? 1u : 0u);
        if (broadcast || (exact && !group)) {
            auto magic = sync;
            for (int i = 0; i < 16; ++i) magic.insert(magic.end(),mac.begin(),mac.end());
            if (std::search(frame.begin()+12,frame.end(),magic.begin(),magic.end()) != frame.end())
                events |= 2;
        }
        const bool accept = broadcast ? (e.filter & 256) != 0 :
            (exact && (e.filter & 1024)) || (group ? (e.filter & 512) : !(e.filter & 1024));
        if (accept && (e.filter & 32768) && (e.wol & 4)) {
            Word crc = 65535;
            for (unsigned j = 0; j < 128; ++j) {
                if (!(e.masks[7-j/16] & (1u << (j%16)))) continue;
                const auto i = (e.filter & 255u) + j;
                if (i >= frame.size()) { crc = 65536; break; }
                Word f{};
                for (unsigned b = 0; b < 8; ++b)
                    f = (f << 1) | (((crc >> (15-b)) ^ (Word{frame[i]} >> b) ^ f) & 1);
                crc = ((crc & 255) << 8) ^ ((f & 1) << 15) ^ (f << 2) ^ f;
            }
            if (crc == e.crc) {
                e.filter |= 16384;
                events |= 4;
            }
        }
        e.wol |= std::uint16_t((events & e.wol) << 4);
        updateWol(address);
    }

    // Qualified ESC events. Supply only open Auto/Auto-Close losses.
    // pp.254-257 / 325-328 / 347-350. Each byte saturates independently.
    void portErrors(unsigned port, bool invalid, bool rx, bool forwarded, bool lost) {
        if (port >= ((core[7] & 32) ? 3u : 2u)) return;
        auto increment = [&](unsigned a, bool event) {
            if (event && core[a] != 255) ++core[a];
        };
        increment(0x300 + 2*port,invalid);
        increment(0x301 + 2*port,rx);
        increment(0x308 + port,forwarded);
        increment(0x310 + port,lost);
    }
    void processingError() {
        if (core[0x30C] != 255) ++core[0x30C];
    }
    // One qualified error (including simultaneous conditions). A later
    // event replaces the code even at saturation. 53/54 section 9.4.
    void pdiError(Byte code) {
        if (core[0x30D] != 255) ++core[0x30D];
        if (map.part != 0x9252) core[0x30E] = code;
    }
    void networkClearPdiErrors() {
        core[0x30D] = core[0x30E] = 0;
    }
    // One erroneous packet or idle symbol. The fixture uses copper.
    void symbolError(unsigned address) {
        auto& phy = phys.at(address);
        if ((phy[31] & 12) == 8) ++phy[26];
    }
    // The core can consume the same status latch as an explicit MII read.
    void scanLink(unsigned address) {
        if (!(core[0x510] & 4) || address >= ((core[7] & 32) ? 3u : 2u)) return;
        auto& port = core[0x518 + address];
        port = Byte((port & 0xFEu) | ((phys[address][1] >> 2) & 1u));
        consumeBasic(address);
    }

    // Also callable after reply loss. No host poll is needed for an
    // accepted management command to reach the wire.
    void finishMi() {
        if (!miCommand) return;
        const bool write = miCommand == 2;
        const unsigned mode = core[0xE04] & 3u;
        const bool external = miTarget != phyA() && miTarget != 1;
        core[0x511] = write ? miWriteError : miReadError;
        if (external && (mode < 2 || miTarget > 2 || externalPhy != miTarget))
            core[0x511] = 32;
        if (!core[0x511]) {
            auto& field = phys[miTarget][miRegister];
            if (!external && write && miRegister == 0) {
                // pp.136/195/216. Transceiver reset, no register reload.
                if ((field & 0x800) && !(miValue & 0x800)) ++powerDownResets[miTarget];
                if (miValue & 0x800) setPhyLink(miTarget,false);
                field = miValue;
                cables[miTarget].remaining = cables[miTarget].delay;
                if (field & 0x8000) ++cables[miTarget].resets;
                else if (field & 0x200) ++cables[miTarget].restarts;
            } else if (!external && write && miRegister == 25 && (miValue & 0x8000)) {
                auto& phy = phys[miTarget];
                // Figures 11-5 and 10-5. Starting clears even a sticky old completion.
                if ((field & 0x8000) || (phy[0] & 0xFB80) != 0x2100 || (phy[27] & 0xC000) != 0x8000 ||
                    (map.part == 0x9252 && (phy[18] & 0x400))) core[0x511] = 32;
                else {
                    field = miValue & 0xC000;
                    auto& cable = cables[miTarget];
                    cable.remaining = cable.delay;
                    ++cable.starts;
                }
            } else if (!external && write && miRegister == 7) {
                field = std::uint16_t((field & 0x800) | (miValue & 0xB7FF));
            } else if (!external && write && miRegister == 27) {
                field = std::uint16_t((field & 16) | (miValue & (map.part == 0x9252 ? 0xE820 : 0xE800)));
            } else if (!external && write && (miRegister == 20 || miRegister == testWriteRegister)) {
                if (map.part == 0x9252 || !extended[miTarget].dcq.prepare(miRegister != 20,miValue))
                    core[0x511] = 32;
            } else if (!external && miRegister == 14 && (phys[miTarget][13] & 0xC000)) {
                accessMmd(write);
            } else if (write && !external && miRegister == 13) {
                if (miValue & 0xBFE0) core[0x511] = 32;
                else field = miValue;
            } else if (write && !external && miRegister == 16) {
                if ((miValue & (map.part == 0x9252 ? 0x3F4 : 0x3F0)) ||
                    ((miValue & 0x8008) == 0x8000)) core[0x511] = 32;
                else field = miValue;
            } else if (write && !external && miRegister == 29) {
                // Alternate interrupt tables 11-3 / 10-3. Only selected
                // flags with the deassertion condition met can clear.
                if (phys[miTarget][17] & 64)
                    field &= std::uint16_t(~(miValue & ~activeSources(miTarget) & 0x3FE));
            } else if (write && !external && miRegister == 17) {
                const bool present = (field & 0x2002) == 2 && (miValue & 8192);
                field = std::uint16_t((field & 2) | (miValue & 0x2040));
                if (present) {
                    field &= 0xFFFD;
                    energy(miTarget,true);
                }
            } else if (write) field = miValue;
            else {
                if (!external) advancePhy();
                auto sample = field;
                if (!external && miRegister == 13)
                    sample |= std::uint16_t(extended[miTarget].reservedControl & 0x3FE0);
                core[0x514] = Byte(sample);
                core[0x515] = Byte(sample >> 8);
                if (miRegister == 1) consumeBasic(miTarget);
                if (miRegister == 6) field &= 0xFFEDu;
                // Primary interrupt tables pp.129/188/209. ALTINT has a
                // separate write-to-check path above.
                if (!external && !(phys[miTarget][17] & 0x40)) {
                    auto& signals = primaryInterrupts[miTarget];
                    if (miRegister == 6) signals &= 0xFFF9u;
                    if (miRegister == 29) signals = field = 0;
                }
            }
        }
        miCommand = 0;
    }

    bool alInterrupt() const {
        const auto managers = map.part == 0x9252 ? 0x0F : 0xFF;
        return (core[0x220] & core[0x204] & 0x7F) || (core[0x221] & core[0x205] & managers);
    }

    // Independent DC stimulus, unrelated to the host deadline clock.
    // A qualifying network write to 0900 records preamble times at each
    // receiver. Supply the processing time separately (port 0 may be closed).
    std::uint64_t systemNs{};
    unsigned systemLatches{};
    // Record the inputs to the hardware loop without simulating its response.
    struct Comparison { Word supplied, risingLow; };
    std::optional<Comparison> comparison{};
    unsigned clockWrites{}, speedFilterResets{};

    // Qualified input transitions at system time. 52 pp.287-290,
    // 53 pp.358-361, 54 pp.380-383. The stimulus supplies the muxed level.
    std::array<unsigned,4> edgeReads{};
    void latchLevel(unsigned channel, bool high, std::uint64_t ns) {
        if (channel > 1) return;
        auto& status = core[0x9AE + channel];
        if (bool(status & 4) == high) return;
        status ^= 4;
        const Byte flag = high ? 1 : 2;
        if (core[0x9A8 + channel] & flag) {
            if (status & flag) return;
            status |= flag;
            if (core[0x980] & (16u << channel)) core[0x220] |= 2;
            else core[0x210] |= 1;
        }
        storeTime((high ? 0x9B0u : 0x9B8u) + channel*16, ns, 8);
    }

    // Independent pulse stimulus. No relation to the SPI deadline clock.
    // 52 pp.197,247,282-286 / 53 pp.262,317,353-357 / 54 pp.283,338,375-379.
    std::array<unsigned,2> pulses{}, releases{};
    std::array<Word,2> remainingNs{};
    std::optional<std::uint64_t> repeat0{};
    void nextPulse(unsigned channel, std::uint64_t ns) {
        storeTime(0x990 + 8*channel, ns, 8);
    }
    void pulse(unsigned channel) {
        ++pulses.at(channel);
        core[0x984] &= Byte(~(1u << channel));
        const Word ticks = core[0x982] | (Word{core[0x983]} << 8);
        remainingNs[channel] = ticks * 10;
        if (!remainingNs[channel]) core[0x98E + channel] = 1;
        if (core[0x151] & (8u << (4*channel))) core[0x220] |= Byte(4u << channel);
    }
    void elapsePulseTime(Word ns) {
        for (auto& left : remainingNs) left -= (std::min)(ns, left);
    }
    // A selected cycle starts at a supplied system time. Model a single
    // SYNC1 offset, without assuming further scheduling or drift behavior.
    void beginCycle(std::uint64_t start) {
        const auto cycle = [&](unsigned a) {
            Word v{};
            for (unsigned i = 0; i < 4; ++i) v |= Word{core[a+i]} << (8*i);
            return v;
        };
        repeat0.reset();
        if (!(core[0x981] & 1)) return;
        if (core[0x981] & 2) {
            pulse(0);
            if (cycle(0x9A0)) {
                repeat0 = start + cycle(0x9A0);
                nextPulse(0, *repeat0);
            }
        }
        if (core[0x981] & 4) nextPulse(1, start + cycle(0x9A4));
    }
    void captureReceive(std::array<Word, 3> ports, std::uint64_t processing) {
        for (unsigned i = 0; i < ports.size(); ++i) storeTime(0x900 + i*4, ports[i], 4);
        storeTime(0x918, processing, 8);
    }

    // Inject an already qualified manager event. ECAT supplies frame start.
    // Activate +6, pp. 275/346/368. Only the network sets the latch bits.
    enum class BufferEvent { EcatChange, PdiStart, PdiChange };
    void bufferEvent(unsigned index, BufferEvent event, Word localNs) {
        if (index >= (map.part == 0x9252 ? 4u : 8u)) return;
        const auto reg = 0x806 + index*8;
        const auto activation = core[reg];
        if (!(activation & 1) || (core[reg+1] & 1)) return;
        if (event == BufferEvent::EcatChange) {
            if (activation & 64) storeTime(0x9F0, localNs, 4);
        } else if (activation & 128) {
            storeTime(event == BufferEvent::PdiStart ? 0x9F8 : 0x9FC, localNs, 4);
        }
    }

    // Independent stimulus in 25 MHz clocks. Opt in with advanceWatchdogs(0)
    // before the first trigger. For zero counts inject status directly.
    // DS00001909A pp. 257-259, DS00003421B pp. 329-330, DS00003422B pp. 351-352.
    void advanceWatchdogs(Word clocks) {
        simulateWatchdogs = true;
        const auto expires = [clocks](Word& left, Byte& count) {
            if (!left) return false;
            if (left > clocks) {
                left -= clocks;
                return false;
            }
            left = 0;
            if (count < 255) ++count;
            return true;
        };
        if (expires(pdiLeft, core[0x443])) core[0x110] &= 0xFD;
        if (expires(processLeft, core[0x442])) {
            core[0x440] &= 0xFE;
            core[0x220] |= 0x40;
        }
    }

    bool networkClearWatchdogs(unsigned address) {
        if (address != 0x442 && address != 0x443) return false;
        core[0x442] = core[0x443] = 0;
        return true;
    }

    // DS00001909A pp. 210-213, DS00003421B pp. 279-281,
    // DS00003422B pp. 300-302. Advance by valid bytes, including
    // partial first and last words. The SPI report cannot undo this.
    void advanceFifo(bool write, Session& s, unsigned limit = 16) {
        auto& f = write ? writer : reader;
        if (f.aborting) {
            if (!f.holdAbort) {
                f.words.clear();
                f.busy = f.aborting = false;
            }
            return;
        }
        if (!f.busy || f.stall) return;
        while (limit && f.remaining && (write ? !f.words.empty() : f.words.size() < 16)) {
            --limit;
            Word data = write ? f.words.front() : 0xDEDEDEDEu;
            do {
                if (write && f.pauseWriteAt == f.coreBytes) return;
                const auto shift = (f.address % 4) * 8;
                auto b = static_cast<Byte>(data >> shift);
                if (!processByte(f.address, write, false, b)) b = 0;
                if (!write) data = (data & ~(Word{255} << shift)) | (Word{b} << shift);
                s.recordCore(write, 1);
                ++f.coreBytes;
                ++f.address;
                --f.remaining;
            } while (f.remaining && f.address % 4);
            if (write) f.words.pop_front();
            else f.words.push_back(data);
        }
        if (!f.remaining && f.words.empty() && !f.holdCompletion) {
            f.busy = false;
            s.completed = true;
        }
    }

    // Install a stable network configuration with PDI interrupts enabled.
    // Only the first window is visible. Backing storage is reserved too.
    bool configureBuffer(unsigned index, Word base, Word length, bool mailbox, bool networkWrites) {
        const Word end = map.part == 0x9252 ? 0x2000 : 0x3000;
        const Word copies = mailbox ? 1u : 3u;
        if (index >= (map.part == 0x9252 ? 4u : 8u) || buffers[index].length ||
            base < 0x1000 || base >= end || length < 2 || length > (end-base)/copies) return false;
        for (const auto& other : buffers)
            if (other.length && other.base < base + copies*length &&
                base < other.base + other.length*(other.mailbox ? 1u : 3u)) return false;
        buffers[index] = {base,length,mailbox,networkWrites};
        const auto reg = 0x800 + index*8;
        core[reg] = Byte(base);
        core[reg+1] = Byte(base >> 8);
        core[reg+2] = Byte(length);
        core[reg+3] = Byte(length >> 8);
        core[reg+4] = Byte(32 + (mailbox ? 2 : 0) + (networkWrites ? 4 : 0));
        // Status bits 5:4 reset to 11 and are reserved in mailbox mode.
        core[reg+5] = 0x30;
        core[reg+6] = 1;
        return true;
    }

    // Valid network frames, with no simulation of forwarding or FCS timing.
    bool networkAccess(unsigned index, bool write, Word offset, Bytes& bytes) {
        if (index >= buffers.size()) return false;
        const auto& sm = buffers[index];
        if (bytes.empty() || offset >= sm.length || bytes.size() > sm.length-offset) return false;
        for (auto& b : bytes)
            if (!processByte(sm.base + offset++, write, true, b)) return false;
        return true;
    }

    // Both masters can change this latch, even with no GPIO pads.
    void networkGpo(std::uint16_t word) {
        core[0xF10] = Byte(word);
        core[0xF11] = Byte(word >> 8);
    }

    void newError(Byte code) {
        if (map.part == 0x9252) return;
        errorCode = code & 15;
        core[0x139] = 0;
    }

    // pp. 241/310/331. Without override, reads track the current indication.
    Byte runCode() const {
        switch (core[0x130] & 15) {
        case 2: return 13;
        case 3: return 14;
        case 4: return 1;
        case 8: return 15;
        default: return 0;
        }
    }

    // Network stimulus. Notes 8 and 9 on pp. 239-240, 308-309, 329-330.
    // Preserve even a malformed request so tests can detect truncated reads.
    bool requestAl(std::uint16_t request) {
        const bool mirror = (core[0x141] & 1) != 0;
        if (!mirror && (core[0x220] & 1)) return false;
        core[0x120] = static_cast<Byte>(request);
        core[0x121] = static_cast<Byte>(request >> 8);
        if (mirror) {
            updateRunOverride(request);
            core[0x130] = core[0x120];
            core[0x131] = core[0x121];
        } else core[0x220] |= 1;
        return true;
    }

    // A changed Activate byte contributes one pending cause per manager.
    bool activateManager(unsigned index, Byte value) {
        if (index >= (map.part == 0x9252 ? 4u : 8u) || (value & 0x3C)) return false;
        auto& current = core[0x806 + index * 8];
        if (current != value) {
            if (!(value & 1)) resetBuffer(index);
            current = value;
            changedManagers |= static_cast<Byte>(1u << index);
            core[0x220] |= 0x10;
        }
        return true;
    }

    // One deterministic engine step. Tests can finish a command even if
    // the host never polls again after a lost reply.
    void advanceCsr(Session& s) {
        if (!busy() || stuck) return;
        const bool write = !(command & 0x40000000u);
        Word value = write ? staged : 0xDEDEDEDEu;
        s.csrAddress = static_cast<std::uint16_t>(command);
        s.csrWidth = (command >> 16) & 7u;
        if (!accessCore(s.csrAddress, s.csrWidth, write, value, s))
            s.error = Error::Rights;
        else if (s.reset) return; // Host interface vanished before CMD completion.
        else {
            if (!write) result = value;
            // Sample DL before reloading in this model. Hardware ordering
            // relative to the access remains a bench question.
            reloadPdi();
        }
        command &= 0x7FFFFFFFu;
        s.completed = true;
    }

private:
    std::array<std::array<Byte,4>,3> bufferLatch{};
    std::array<std::array<Byte,8>,4> edgeShadow{};

    // AL bit 1 covers pending PDI channels only. ECAT event bit 0
    // belongs to the network. pp.251-253 / 323-324 / 345-346.
    void updateLatchRequest(Session& s) {
        for (unsigned i = 0; i < 2; ++i)
            if ((core[0x980] & (16u << i)) && (core[0x9AE + i] & 3)) return;
        s.acknowledged |= Byte(core[0x220] & 2);
        clearAlEvent(0, 2);
    }

    void storeTime(unsigned address, std::uint64_t value, unsigned bytes) {
        for (unsigned i = 0; i < bytes; ++i) core[address+i] = Byte(value >> (8*i));
    }

    bool simulateWatchdogs{};
    Word pdiLeft{}, processLeft{};
    Word period(unsigned count) const {
        const auto word = [&](unsigned a) { return core[a] + Word{256} * core[a+1]; };
        return (word(0x400) + 2) * word(count);
    }
    void reloadPdi() {
        if (!simulateWatchdogs) return;
        pdiLeft = period(0x410);
        if (pdiLeft) core[0x110] |= 2;
    }

    void clearAlEvent(unsigned bank, Byte mask) {
        const bool pending = alInterrupt();
        core[0x220 + bank] &= static_cast<Byte>(~mask);
        if (pending && !alInterrupt() && hooks.alDeasserted) hooks.alDeasserted();
    }

    // PDI deactivation resets the manager and clears its IRQ, without
    // erasing RAM, historical counters or Repeat Ack. See ESC Technology
    // v2.5 section 8.7 and the PDI Control fields on pp. 276/347/369.
    void resetBuffer(unsigned index) {
        auto& sm = buffers[index];
        if (!sm.length) return;
        sm.producer = sm.consumer = 0;
        sm.latest = 3;
        core[0x805 + index*8] = 0x30;
        clearAlEvent(1, Byte(1u << index));
    }

    // Beckhoff ESC Technology v2.5 sections 8-8.2, Microchip pp. 274/345/367.
    // A denied access cannot change RAM or acknowledge a notification.
    bool processByte(Word address, bool write, bool network, Byte& data) {
        Word physical = address;
        for (unsigned i = 0; i < buffers.size(); ++i) {
            auto& sm = buffers[i];
            if (!sm.length || address < sm.base) continue;
            const auto offset = address - sm.base;
            if (offset >= sm.length*(sm.mailbox ? 1u : 3u)) continue;
            const auto reg = 0x800 + i*8;
            if (!(core[reg+6] & 1)) break;
            auto& status = core[reg+5];
            const Byte open = write ? 128 : 64;
            const bool producer = network == sm.networkWrites;
            if (offset >= sm.length || (core[reg+7] & 1) || producer != write ||
                (!write && sm.latest == 3) ||
                (sm.mailbox && bool(status & 8) == write) || (offset && !(status & open))) {
                ++sm.denied;
                return false;
            }
            if (simulateWatchdogs && write && (core[reg+4] & 64)) {
                processLeft = period(0x420);
                if (processLeft) core[0x440] |= 1;
            }
            if (!offset) {
                if (!sm.mailbox && !(status & open)) {
                    if (write) {
                        sm.producer = 0;
                        while (sm.producer == sm.latest || sm.producer == sm.consumer) ++sm.producer;
                    } else if (sm.latest != 3) sm.consumer = sm.latest;
                }
                status |= open;
                status &= Byte(write ? 0xFD : 0xFE);
            }
            physical += sm.length * (write ? sm.producer : sm.consumer);
            if (offset == sm.length-1) {
                status &= Byte(~open);
                if (write) {
                    ++sm.writes;
                    sm.latest = sm.producer;
                    if (sm.mailbox) status |= 9; // Full and write interrupt.
                    else status = Byte((status & 0xCF) | 1 | Word{sm.latest}*16);
                } else {
                    ++sm.reads;
                    status = Byte((status & 0xF7) | 2);
                }
            }
            const auto mask = Byte(1u << i);
            if ((core[reg+4] & 32) && (status & (sm.networkWrites ? 1 : 2))) core[0x221] |= mask;
            else clearAlEvent(1, mask);
            break;
        }
        if (!network) reloadPdi();
        auto& byte = ram.at(physical-0x1000);
        if (write) byte = data;
        else data = byte;
        return true;
    }

    std::deque<Fault> script;
    struct BufferedWrite {
        std::uint16_t address;
        unsigned width;
        Word data;
        bool busy;
    };
    std::optional<BufferedWrite> tail;
    std::size_t selectedSession{};
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    Fault heldFault{};
    Byte* heldRx{};

    void decodePrefix(Session& s) {
        s.miso.resize(s.clocked,0xDE);
        s.error = decode(s,heldFault);
        std::copy_n(s.miso.begin(),(std::min)(s.clocked,heldFault.loseAfter.value_or(s.clocked)),heldRx);
    }

    lan925x::SpiTransfer shift(std::size_t offset, std::size_t n) {
        using lan925x::ClockActivity;
        auto& s = log.back();
        const auto& f = heldFault;
        if (bus.selected != this || offset != s.clocked || !n || n > s.requested.size()-offset)
            return {0,0,-11,0,ClockActivity::Unknown};
        s.segments.push_back(n);
        s.segmentTimes.push_back(bus.nowUs);
        const auto end = offset+n;
        s.clocked = (std::min)({end,f.stopAfter.value_or(end),f.resetAfter.value_or(end)});
        if (!offset && s.clocked && f.busyAtCommand) pdiError(4);
        const auto received = (std::max)(offset,(std::min)(s.clocked,f.loseAfter.value_or(end)));
        if (s.clocked == s.requested.size() || f.resetAfter == s.clocked) decodePrefix(s);
        if (f.resetAfter == s.clocked) { reset(); s.reset = true; }
        bus.advance(elapsed);
        if (f.lateAfter && *f.lateAfter <= s.clocked) bus.nowUs = (std::max)(s.deadline,bus.nowUs);
        const auto part = f.report && offset >= f.reportFrom ? *f.report :
            lan925x::SpiTransfer{s.clocked-offset,received-offset,
            s.error == Error::None || s.clocked < s.requested.size() ? 0 : -1,0,ClockActivity::Possible};
        s.reported.sent += part.sent;
        s.reported.received += part.received;
        s.reported.nativeError = part.nativeError;
        s.reported.cleanupError = part.cleanupError;
        s.reported.clocks = part.clocks;
        return part;
    }

    int samplePin(bool& high) {
        auto& s = log.back();
        const auto pad = core[0x150] & 3;
        if (bus.selected != this || !pad || (power & 0x380) == 0x100) return -12;
        // ACK on selection. Model an observable WAIT pulse once per
        // fetch or posted write, and a line stuck at either physical level.
        const bool wait = s.clocked && (s.pinOffsets.empty() || s.pinOffsets.back() != s.clocked);
        s.pinOffsets.push_back(s.clocked);
        if (heldFault.sampleErrorAt == s.pinOffsets.size()) return -13;
        high = pad == 2 ? wait : !wait;
        if (heldFault.stuckWaitLevel && s.clocked >= heldFault.stuckFrom)
            high = *heldFault.stuckWaitLevel;
        return 0;
    }

    int finishSegments() {
        auto& s = log.back();
        if (s.clocked && s.miso.empty()) decodePrefix(s);
        heldRx = nullptr;
        s.released = !heldFault.releaseAfter || s.clocked < *heldFault.releaseAfter;
        if (s.released) release();
        if (s.reset) waitingForRise = true;
        s.retiredUs = bus.nowUs;
        if (!s.released) s.reported.cleanupError = -6;
        return s.released ? 0 : -6;
    }
#endif
    bool incompleteWrite{};
    std::array<bool,3> linkUp{};
    Word command{}, staged{}, result{};
    std::size_t pollsLeft{};
    Word ramEpoch{4};
    std::uint16_t strapInputs = map.part == 0x9252 ? 0 : 0xC0;
    std::optional<std::int64_t> systemStart;
    std::array<std::optional<std::int64_t>, 2> phyStart{};
    Word moduleReset{};

    bool held(std::optional<std::int64_t> start, std::uint64_t duration) const {
        return start && (bus.nowUs < *start ||
            static_cast<std::uint64_t>(bus.nowUs) - static_cast<std::uint64_t>(*start) < duration);
    }

    // Port Descriptor (pp. 229/299/320) follows the latched chip mode,
    // including across core and digital resets that leave the straps alone.
    void setLatchedLow(Byte low) {
        core[0xE04] = low;
        core[7] = (low & 2) ? 0x3F : 0x1F;
    }

    // pp. 240-241/309-310/330-331. Only a changed, valid AL Status
    // cancels RUN override. Mirrored malformed requests remain observable.
    void updateRunOverride(std::uint16_t status) {
        const auto state = status & 15;
        if (status > 31 || (state != 1 && state != 2 && state != 3 && state != 4 && state != 8)) return;
        if (core[0x130] != status || core[0x131]) core[0x138] &= 0xEF;
    }

    unsigned phyA() const { return (core[0xE04] & 3) == 3 ? 2u : 0u; }

    // Tables 11-3 / 10-3. Link up uses live LINKSTAT. Link down
    // stays asserted until the latched low in register 1 is gone.
    unsigned activeSources(unsigned address) const {
        const auto& phy = phys[address];
        return (linkUp[address] ? 512u : 0u) | (wakeInterrupt[address] ? 256u : 0u) |
               (phy[17] & 2 ? 128u : 0u) | (phy[1] & 32 ? 64u : 0u) |
               (phy[1] & 16 ? 32u : 0u) | (phy[1] & 4 ? 0u : 16u) |
               (phy[5] & 0x4000 ? 8u : 0u) | (phy[6] & 16 ? 4u : 0u) | (phy[6] & 2 ? 2u : 0u);
    }

    void powerUp() {
        load();
        latchStraps();
        // Acquisition at power-up, pp.130/189/210. INT7 initially
        // accompanies ENERGYON even before the mask is programmed.
        phys[phyA()][29] = phys[1][29] = 0x80;
    }

    void consumeBasic(unsigned address) {
        auto& status = phys[address][1];
        status = std::uint16_t((status & 0xFFE9u) | (linkUp[address] ? 4u : 0u));
        if ((address == phyA() || address == 1) && !(phys[address][17] & 64))
            primaryInterrupts[address] &= 0xFFCFu;
    }

    // Independent stimulus advances one selected self-clearing command.
    void advancePhy() {
        auto& phy = phys[miTarget];
        auto& c = cables[miTarget];
        if (c.stuck) return;
        if (miRegister == 25 && (phy[25] & 0x8000)) {
            if (c.remaining) { --c.remaining; return; }
            const auto code = c.result[(phy[27] & 0x2000) ? 1 : 0];
            phy[25] = std::uint16_t((phy[25] & 0x4000) | 0x100 | (code & 0x6FF));
        }
        if (miRegister != 0 || !(phy[0] & 0x8200)) return;
        if (c.remaining) { --c.remaining; return; }
        if (phy[0] & 0x8000) {
            const auto saved = phy;
            const auto prior = extended[miTarget];
            const bool wol = wakeInterrupt[miTarget];
            resetPhyStatus(miTarget);
            // Basic Control reset retains the WoL NASR fields.
            auto& e = extended[miTarget];
            e.wol = prior.wol;
            e.filter = prior.filter;
            e.crc = prior.crc;
            e.masks = prior.masks;
            e.mac = prior.mac;
            wakeInterrupt[miTarget] = wol;
            for (unsigned n : {16u,18u,24u,25u}) phy[n] = saved[n];
            phy[17] |= std::uint16_t(saved[17] & 64);
            phy[27] = saved[27] & 0xE800;
            if (map.part == 0x9252 && (phy[18] & 0x400)) {
                phy[0] = 0x2100;
                phy[27] |= 32;
            }
        } else {
            phy[0] &= 0xFDFFu;
            phy[31] &= 0xEFFFu;
        }
    }

    // Chip or selected PHY reset, never core or digital reset
    // (pp.135/194/215). The external PHY has its own reset domain.
    void resetPhyStatus(unsigned address) {
        // Basic status and partner pages, pp.146-156/208-218/229-239.
        // Link starts latched low. The independent linkUp input is
        // sampled on consumption, never overwritten by the reset.
        auto& phy = phys[address];
        phy[0] = linkDefaults() & (address == 1 ? 0x1000000u : 0x800000u) ? 0x2100 : 0x3100;
        phy[4] = 0x101;
        phy[7] = 0x2001;
        phy[24] = 0x9B9D;
        phy[25] = 0;
        phy[1] = 0x7809;
        // Identification pp.148-149/210-211/231-232. Synthetic revision zero.
        phy[2] = 7;
        phy[3] = map.part == 0x9252 ? 0xC140 : 0xC170;
        phy[5] = 1;
        phy[6] = 0x64;
        phy[8] = 0;
        phy[13] = phy[14] = 0;
        phy[16] = 1;
        extended[address] = {};
        wakeInterrupt[address] = false;
        phy[26] = 0; // Symbol errors clear on reset (pp.166/227/248).
        phy[31] &= 0xEFFFu; // Autodone clears. Speed is unspecified (pp.174/234/255).
        primaryInterrupts[address] = 0;
        phy[17] = 2; // ENERGYON at acquisition, no ALTINT or EDPD.
        phy[27] = 0; // Copper defaults, including manual crossover and XPOL.
        // Special Modes pp.162/224/245. The fixture uses copper for
        // both integrated PHYs. RESET_CTL does not resample the pins.
        const bool fixed = (core[0xE05] & (address == 1 ? 0x10 : 1)) != 0;
        phy[18] = std::uint16_t((fixed ? 0x60u : 0x80u) | address);
        phy[29] = phy[30] = 0;
    }

    // Product ID notes 40 (52) and 44 (53/54). The two leading bits
    // on 52 are zero. On 53/54 bit 2 is the NAND of EE_EMUL[2:1]
    // and only POR samples the clocks (p. 47).
    void latchStraps() {
        if (map.part == 0x9252) {
            setLatchedLow(static_cast<Byte>(strapInputs & 0x3F));
            core[0xE05] = 0;
        } else {
            const auto derived = (strapInputs & 0xC0) == 0xC0 ? 0 : 4;
            setLatchedLow(static_cast<Byte>((strapInputs & 0xFB) | derived));
            core[0xE05] = static_cast<Byte>(((strapInputs >> 8) & 0x1F) | (core[0xE05] & 0x60));
            // 53/54 p.32. Only in two-port mode does CHIP_MODE0
            // double as 100FD_A (Product ID bit 40).
            if (!(strapInputs & 2))
                core[0xE05] = Byte((core[0xE05] & 0xFE) | (strapInputs & 1));
        }
        phyDefaults.reset();
        resetPhyStatus(phyA());
        resetPhyStatus(1);
    }

    // Table 6-1 and section 6.2.2.2. Only an external event advances the
    // owner's generation here. Software reset checks keep the old one.
    void reload(bool chip, bool systemRegisters) {
        tail.reset();
        incompleteWrite = false;
        command = staged = result = moduleReset = 0;
        stuck = asleep = false;
        waitingForRise = true;
        ++ramEpoch;
        const Byte low = core[0xE04], high = core[0xE05];
        // A core-only reset clears AL requests but leaves the host IRQ
        // controller running (RESET_CTL pp. 42/50/50, IRQ pp. 54/60/60).
        const bool dropsAl = !systemRegisters && alInterrupt();
        load();
        if (dropsAl && hooks.alDeasserted) hooks.alDeasserted();
        setLatchedLow(low);
        core[0xE05] = high;
        if (chip) {
            phyNasrModified = {};
            phyStart = {};
            if (!drivingReset()) latchStraps();
        }
        if (systemRegisters) {
            counts = resetCounts;
            sqi = false;
            polarity = 4;
            if (power & 0x10000000) readyLowReads = 0;
            disableArmed = false;
            power &= chip || map.part == 0x9252 ? 0u : 0x3C4u;
        }
        if (systemRegisters && hooks.reset) hooks.reset(chip);
    }

    void load() {
        // Synthetic loaded external EEPROM, one address byte, no emulation.
        // Core type/revision, resources, DL status, AL control and PDI.
        core.fill(0);
        errorCode = 0;
        eepromCommand = 0;
        systemNs = systemLatches = 0;
        comparison.reset();
        clockWrites = speedFilterResets = 0;
        core[0x931] = 0x10;
        core[0x934] = 4;
        core[0x935] = 12;
        pulses = releases = {};
        remainingNs = {};
        repeat0.reset();
        bufferLatch = {};
        edgeShadow = {};
        edgeReads = {};
        reader = writer = {};
        buffers = {};
        ram.fill(static_cast<Byte>(ramEpoch));
        // Undefined after reset (pp. 293/364/386). Use changing poison
        // so neither cleared nor retained RAM is a model guarantee.
        for (unsigned i = 0xF80; i <= 0xFFF; ++i)
            core[i] = static_cast<Byte>(i ^ ramEpoch);
        changedManagers = 0;
        const bool first = map.part == 0x9252;
        for (unsigned i = 0; i < (first ? 4u : 8u); ++i)
            core[0x805 + i * 8] = 0x30; // No buffer written.
        core[0] = 0xC0;
        core[1] = first ? 2 : 3;
        core[4] = first ? 3 : 8;
        core[5] = core[6] = first ? 4 : 8;
        // Features and Vendor ID, pp.230,292 / 300,363 / 321,385.
        core[8] = 0xCC;
        core[9] = 1;
        core[0xE08] = 0xD8;
        core[0xE09] = 4;
        core[0x100] = 1;
        core[0x102] = 7;
        core[0x110] = core[0x120] = core[0x130] = 1;
        core[0x140] = map.pdi;
        if (map.pdi == 0x82) core[0x150] = loadedWaitPin;
        // AL Event Mask reset value 00FFFF0Fh (52/53/54 pp. 250/321/343).
        core[0x204] = 0x0F;
        core[0x205] = core[0x206] = 0xFF;
        simulateWatchdogs = false;
        pdiLeft = processLeft = 0;
        core[0x400] = 0xC2;
        core[0x401] = 9;
        core[0x410] = core[0x420] = 0xE8;
        core[0x411] = core[0x421] = 3;
        core[0x502] = first ? 0 : 0x40;
        core[0x510] = 2;
        miCommand = 0;
        // Product ID notes 40 (52) and 44 (53/54). Different silicon and
        // design revisions. Two ports, E2PSIZE low, EE_EMUL = 110 on 53/54.
        core[0xE00] = 0x78;
        core[0xE01] = 0x56;
        core[0xE02] = static_cast<Byte>(map.part);
        core[0xE03] = static_cast<Byte>(map.part >> 8);
        setLatchedLow(first ? 0 : 0xC0);
    }

    // EEPROM controller, 52 pp.260-263, 53 pp.331-334, 54 pp.353-356.
    // Simulate the assignment notes, including the PDI take/release
    // interpretation on 52. Force and assignment still gate 0501 writes.
    Byte eepromCommand{};
    std::optional<std::int64_t> storeStarted{};
    bool storageNack{};
    std::array<Byte,2> eepromWord{};
    unsigned busySamples{};
    Word eepromOffset{};
    bool accessEeprom(unsigned a, std::size_t n, bool write, Word& value, Session& s) {
        if ((core[0x502] & 32) && hooks.core && hooks.core(static_cast<std::uint16_t>(a), n, write, value)) {
            s.recordCore(write, n);
            return true;
        }
        const unsigned window = map.part == 0x9252 ? 4u : 8u;
        if (write) {
            if (a == 0x501 && n == 1 && (core[0x500] & 3) == 1 && value <= 1) {
                if (!(value ? ignoreClaim : ignoreRelease)) core[a] = Byte(value);
            } else {
                if (!((core[0x500] | core[0x501]) & 1) || (core[0x503] & 128) ||
                    (core[0x502] & 32)) return false;
                if (a == 0x504 && n == 4) {
                    for (unsigned i = 0; i < 4; ++i) core[a+i] = Byte(value >> (8*i));
                } else if (a == 0x508 && n == 2) {
                    core[a] = Byte(value);
                    core[a+1] = Byte(value >> 8);
                } else if (a == 0x502 && n == 2 && !value) {
                    core[0x503] &= 0x9F;
                    ++eepromClears;
                } else if (a == 0x502 && n == 2 &&
                           (value == 0x100 || value == 0x200 || value == 0x400)) {
                    const Byte cmd = Byte(value >> 8);
                    const bool ignored = cmd == 1 ? ignoreRead : cmd == 2 ? ignoreWrite : ignoreReload;
                    if (!ignored && !(core[0x503] & 32)) {
                        if (cmd == 2 && !(core[0x502] & 1)) {
                            core[0x503] = 64;
                            s.recordCore(write, n);
                            return true;
                        }
                        const Word address = core[0x504] | (Word{core[0x505]} << 8) |
                                             (Word{core[0x506]} << 16);
                        eepromOffset = 2 * (address & (core[0x502] & 128 ? 0x3FFFFu : 0x3FFu));
                        eepromWord = {core[0x508], core[0x509]};
                        eepromCommand = cmd;
                        storageNack = cmd != 4 && held(storeStarted,storeUs);
                        core[0x503] = Byte((cmd == 4 ? 0x90 : 0x80) | cmd);
                        busySamples = cmd == 1 ? readDelay : cmd == 2 ? writeDelay : reloadDelay;
                        if (cmd == 1) ++eepromReads;
                        else if (cmd == 2) ++eepromWrites;
                        else ++eepromReloads;
                    }
                } else return false;
            }
        } else {
            if (a == 0x502 && eepromCommand) {
                if (busySamples) --busySamples;
                else finishEeprom();
            }
            if (!((a < 0x502 && n == 1) || (a == 0x502 && n == 2) ||
                  (a == 0x504 && n == 4) || (a >= 0x508 && a < 0x508 + window && n == 4)))
                return false;
            for (std::size_t i = 0; i < n; ++i)
                value = (value & ~(0xFFu << (8*i))) | (Word{core[a+i]} << (8*i));
            if (a == 0x502 && eepromBusyReads) {
                value |= 0x9000u;
                --eepromBusyReads;
            }
        }
        s.recordCore(write, n);
        return true;
    }

    // Only the modeled MMD fields respond. Invalid accesses signal a
    // simulated command error so an accidental raw write fails the test.
    void accessMmd(bool write) {
        const auto control = phys[miTarget][13];
        const auto index = phys[miTarget][14];
        const auto dev = control & 31;
        auto& e = extended[miTarget];
        const bool newer = map.part != 0x9252;
        if ((control & 0xFFE0) != 0x4000) {
            core[0x511] = 32;
            return;
        }
        if (dev == 3 && ((index >= 32784 && index <= 32786) ||
            (index >= 32801 && index <= 32808) || (index >= 32865 && index <= 32867))) {
            auto& field = index == 32784 ? e.wol : index == 32785 ? e.filter :
                          index == 32786 ? e.crc : index < 32865 ? e.masks[index-32801u] : e.mac[index-32865u];
            if (!write) {
                core[0x514] = Byte(field);
                core[0x515] = Byte(field >> 8);
            } else if (index == 32784) {
                field = std::uint16_t((field & 240 & ~miValue) | (miValue & 271));
                updateWol(miTarget);
            } else if (index == 32785)
                field = std::uint16_t((field & 16384 & ~miValue) | (miValue & 0x87FF));
            else field = miValue;
            return;
        }
        const bool dcq = newer && dev == 30 && index >= 16 && index <= 29;
        if (write) {
            if (dcq) {
                if (!e.dcq.write(index,miValue)) core[0x511] = 32;
            } else if (newer && dev == 7 && index == 60 &&
                (!miValue || (miValue == 2 && (phys[miTarget][16] & 4))))
                e.advertisement = miValue;
            else core[0x511] = 32;
            return;
        }
        std::uint16_t data{};
        if ((dev == 3 || dev == 7 || dev == 30) && (index == 5 || index == 6))
            data = index == 5 ? 0x88 : 0x4000;
        else if (dev == 30 && index == 8) data = 0x8000;
        else if (dcq) data = e.dcq.read(index);
        else if (newer && dev == 3 && index == 20) data = e.capability;
        else if (newer && dev == 3 && index == 22) {
            data = e.errors;
            e.errors = 0;
            ++e.consumed;
        } else if (newer && dev == 7 && index == 60) data = e.advertisement;
        else if (newer && dev == 7 && index == 61) data = e.partner;
        else core[0x511] = 32;
        core[0x514] = Byte(data);
        core[0x515] = Byte(data >> 8);
    }

    // 52 pp.264-267, 53 pp.335-338, 54 pp.357-360. Only PDI bit 0
    // is writable at 0517. Latch target and payload at command acceptance.
    Byte miCommand{}, miTarget{}, miRegister{};
    std::uint16_t miValue{};
    unsigned miLeft{};
    bool accessMi(unsigned a, std::size_t n, bool write, Word& value, Session& s) {
        constexpr unsigned widths[]{2,0,1,1,2,0,1,1,1,1,1};
        if (n != widths[a-0x510] || (a == 0x51A && !(core[7] & 32))) return false;
        const bool available = (core[0x510] & 2) && !core[0x516] && !(core[0x517] & 2);
        const bool heldByPdi = available && (core[0x517] & 1);
        if (!write) {
            if (a == 0x510 && miCommand) {
                if (miLeft) --miLeft;
                else finishMi();
            }
            for (std::size_t i = 0; i < n; ++i)
                value = (value & ~(0xFFu << (8*i))) | (Word{core[a+i]} << (8*i));
            if (a == 0x510 && heldByPdi) value |= 1;
        } else if (a == 0x517) {
            if (!available || value > 1) return false;
            if (!(value ? ignoreMiClaim : ignoreMiRelease)) core[a] = Byte(value);
        } else {
            if (!heldByPdi || (core[0x511] & 128) || a == 0x516) return false;
            if (a >= 0x518) {
                // pp.267,338,360. ANY member write clears BOTH latches
                // across the bank, regardless of the written value.
                for (unsigned i = 0; i < ((core[7] & 32) ? 3u : 2u); ++i)
                    core[0x518+i] &= 0xD7u;
            } else if (a == 0x510) {
                if (value != 0 && value != 0x100 && value != 0x200) return false;
                if (!value) core[0x511] = 0;
                else if (!(value == 0x100 ? ignoreMiRead : ignoreMiWrite)) {
                    miTarget = core[0x512] & 31;
                    miRegister = core[0x513] & 31;
                    miValue = std::uint16_t(core[0x514] | (Word{core[0x515]} << 8));
                    miCommand = Byte(value >> 8);
                    core[0x511] = Byte(128 | miCommand);
                    if (miCommand == 1) { ++miReads; miLeft = miReadDelay; }
                    else { ++miWrites; miLeft = miWriteDelay; }
                    if (!miLeft) finishMi();
                }
            } else {
                if (n == 1 && value > 31) return false;
                for (std::size_t i = 0; i < n; ++i) core[a+i] = Byte(value >> (8*i));
            }
        }
        s.recordCore(write,n);
        return true;
    }

    // Each admitted span must fit a single known field or bank. Unsupported
    // writes (including special write-to-clear semantics) fail closed.
    bool accessCore(std::uint16_t a, std::size_t n, bool write, Word& value, Session& s) {
        const bool first = map.part == 0x9252;
        // pp. 235/304/325. Count consecutive ESC commands, not the
        // intervening SPI accesses to system DATA and CMD.
        if (map.pdi == 0x80 || map.pdi == 0x82) {
            const Byte progress = core[0x41];
            core[0x41] = 0;
            if (a == 0x41 && n == 1) {
                s.recordCore(write, n);
                const auto key = static_cast<Byte>(value);
                if (!write) value = (value & 0xFFFFFF00u) | progress;
                else if (key == 0x52) core[0x41] = 1;
                else if (key == 0x45 && progress == 1) core[0x41] = 2;
                else if (key == 0x53 && progress == 2) {
                    systemStart = bus.nowUs;
                    reload(true, true);
                    s.reset = true;
                }
                return true;
            }
        }
        if (a >= 0x500 && a < 0x510) return accessEeprom(a,n,write,value,s);
        if (a >= 0x510 && a < 0x51B) return accessMi(a,n,write,value,s);
        if (a == 0x30E) {
            if (first || write || n != 1) return false;
            value = core[a];
            s.recordCore(false,n);
            return true;
        }
        if (a >= 0x300 && a < 0x313 && a != 0x30C && a != 0x30D) {
            const unsigned ports = core[7] & 32 ? 3 : 2;
            const bool rx = a < 0x308;
            if (write || (rx ? (n != 2 || a % 2 || a >= 0x300 + 2*ports)
                             : (n != 1 || (a & 7) >= ports))) return false;
            value = core[a];
            if (rx) value |= Word{core[a+1]} << 8;
            s.recordCore(false,n);
            return true;
        }
        // Tables 12-16/17 and 11-19/20. Demand the documented field
        // width. Only Activate acknowledges, only PDI Control is writable.
        const bool sm = a >= 0x800 && a < (first ? 0x820 : 0x840);
        const bool fmmu = a >= 0x600 && a < (first ? 0x630 : 0x680);
        if (sm || fmmu) {
            constexpr Byte manager[]{2,0,2,0,1,1,1,1};
            constexpr Byte mapping[]{4,0,0,0,2,0,1,1,2,0,1,1,1,0,0,0};
            if (n != (sm ? manager[a % 8] : mapping[a % 16])) return false;
            if (write) {
                if (!sm || a % 8 != 7 || (value & 0xFC)) return false;
                core[a] = static_cast<Byte>(value);
                if (value & 1) resetBuffer((a - 0x800u)/8);
            } else {
                if (sm && a % 8 == 6) {
                    const auto bit = 1u << ((a - 0x800) / 8);
                    s.activationCleared |= Byte(changedManagers & bit);
                    changedManagers &= static_cast<Byte>(~bit);
                    if (!changedManagers) {
                        s.acknowledged |= static_cast<Byte>(core[0x220] & 0x10);
                        clearAlEvent(0, 0x10);
                    }
                }
                for (std::size_t i = 0; i < n; ++i)
                    value = (value & ~(0xFFu << (8 * i))) | (Word{core[a + i]} << (8 * i));
            }
            s.recordCore(write, n);
            return true;
        }
        // PDI columns on pp.278-281 / 349-352 / 371-374. Model exact
        // commands, including each half of a non-atomic offset change.
        if (write && a >= 0x910 && a <= 0x935) {
            if (first) return false;
            if (a == 0x910 && n == 4) {
                Word edge{};
                for (unsigned i = 0; i < 4; ++i) edge |= Word{core[0x9B0+i]} << (8*i);
                comparison = Comparison{value,edge};
            } else if ((a == 0x920 || a == 0x924 || a == 0x928) && n == 4) {
                storeTime(a,value,4);
            } else if (a == 0x930 && n == 2 && value >= 128 && value <= 16383) {
                storeTime(a,value,2);
                storeTime(0x92C,0,4);
                storeTime(0x932,0,2);
            } else if ((a == 0x934 || a == 0x935) && n == 1 && value <= 15) {
                core[a] = Byte(value);
                if (a == 0x934) storeTime(0x92C,0,4);
                else ++speedFilterResets;
            } else return false;
            ++clockWrites;
            s.recordCore(true,n);
            return true;
        }
        // pp.285 / 356 / 378. Disputed start right, independent of
        // ordinary SYNC control. Only inactive full-width use is tested.
        if (write && (a == 0x990 || a == 0x994)) {
            if (n != 4 || (core[0x980] & 1)) return false;
            storeTime(a,value,4);
            if (core[0x981] & 8) core[0x981] |= 1;
            ++clockWrites;
            s.recordCore(true,n);
            return true;
        }
        // DS00001909A pp. 278, 291, DS00003421B pp. 349, 362,
        // DS00003422B pp. 371, 384. Only the low byte refreshes the
        // system shadow. Buffer timestamps have independent PDI latches.
        if (a == 0x910 && !write) {
            storeTime(a, systemNs, 8);
            ++systemLatches;
        }
        if (a >= 0x9F0 && a < 0xA00) {
            const auto offset = a % 4u;
            const auto base = a - offset;
            if (write || base == 0x9F4 || n > 4 - offset) return false;
            auto& latch = bufferLatch[base == 0x9F0 ? 0 : base == 0x9F8 ? 1 : 2];
            if (!offset) std::copy_n(core.data()+base, 4, latch.data());
            for (std::size_t i = 0; i < n; ++i)
                value = (value & ~(0xFFu << (8*i))) | (Word{latch[offset+i]} << (8*i));
            s.recordCore(false, n);
            return true;
        }
        if (write && (a == 0x9A8 || a == 0x9A9)) {
            const auto channel = a - 0x9A8u;
            if (n != 1 || !(core[0x980] & (16u << channel)) || (value & 0xFC)) return false;
            core[a] = Byte(value);
            // Continuous mode has no flag. Mode-transition timing is unverified.
            core[0x9AE + channel] &= Byte(4 | value);
            updateLatchRequest(s);
            s.recordCore(true, 1);
            return true;
        }
        if (a >= 0x9B0 && a <= 0x9CF) {
            const auto offset = a % 8u;
            if (write || n > 8 - offset) return false;
            const auto index = (a - 0x9B0u)/8;
            auto& shadow = edgeShadow[index];
            if (!offset) {
                ++edgeReads[index];
                std::copy_n(core.data()+a, 8, shadow.data());
                const auto channel = index/2;
                if (core[0x980] & (16u << channel)) {
                    core[0x9AE + channel] &= Byte(~(1u << (index%2)));
                    updateLatchRequest(s);
                }
            }
            for (std::size_t i = 0; i < n; ++i)
                value = (value & ~(0xFFu << (8*i))) | (Word{shadow[offset+i]} << (8*i));
            s.recordCore(false, n);
            return true;
        }
        if (a == 0x98E || a == 0x98F) {
            if (write || n != 1 || core[0x982] || core[0x983]) return false;
            const auto channel = a - 0x98Eu;
            ++releases[channel];
            const auto event = Byte(4u << channel);
            value = (value & 0xFFFFFF00u) | core[a];
            core[a] = 0;
            s.acknowledged |= Byte(core[0x220] & event);
            clearAlEvent(0, event);
            s.recordCore(false, 1);
            return true;
        }
        if (write && (a == 0x981 || a == 0x9A0 || a == 0x9A4)) {
            if (!(core[0x980] & 1) || n != (a == 0x981 ? 1u : 4u)) return false;
            if (a == 0x981) {
                core[a] = Byte(value);
                if (value & 0x80) {
                    if (value & 2) pulse(0);
                    if (value & 4) pulse(1);
                }
            } else storeTime(a, value, 4);
            s.recordCore(true, n);
            return true;
        }
        if (a == 0x138 || a == 0x139) {
            if (n != 1 || (first && a == 0x139)) return false;
            if (write) {
                if (value & 0xE0) return false;
                core[a] = Byte(value);
            } else {
                const Byte code = core[a] & 16 ? core[a] : a == 0x138 ? runCode() : errorCode;
                value = (value & 0xFFFFFF00u) | code;
            }
            s.recordCore(write, n);
            return true;
        }
        struct Field { unsigned start, size; bool writable; Byte ack; };
        // AL Control note 8 and watchdog status, pp. 239/259, 308/330, 329/352.
        const Field fields[]{
            {0x142, 2, false, 0}, {0x152, 2, false, 0},
            {7, 1, false, 0}, {8, 2, false, 0}, {0xE08, 4, false, 0},
            {0x10, 2, false, 0}, {0x12, 2, true, 0},
            {0x20, 1, false, 0}, {0x21, 1, false, 0}, {0x100, 4, false, 0},
            {0x30, 1, false, 0}, {0x31, 1, false, 0}, {0x40, 1, false, 0},
            {0x108, 2, false, 0}, {0x30C, 1, false, 0}, {0x30D, 1, false, 0},
            {0xF00, map.part == 0x9254 ? 4u : 2u, false, 0},
            {0xF10, 2, true, 0}, {0xF18, 2, false, 0},
            {0, 4, false, 0}, {4, 3, false, 0}, {0x110, 2, false, 0},
            {0x120, 2, false, 1}, {0x130, 2, !(core[0x141] & 1), 0},
            {0x134, 2, true, 0}, {0x140, 1, false, 0},
            {0x141, 1, false, 0}, {0x150, 1, false, 0}, {0xE00, 8, false, 0},
            // Event masks and requests, pp. 250-253, 321-324, 343-346.
            {0x200, 2, false, 0}, {0x204, 4, true, 0}, {0x210, 2, false, 0},
            {0x220, 4, false, 0}, {0x400, 2, false, 0}, {0x410, 2, false, 0},
            {0x420, 2, false, 0}, {0x440, 2, false, 0x40}, {0x442, 1, false, 0},
            {0x443, 1, false, 0},
            {0x900, 4, false, 0}, {0x904, 4, false, 0}, {0x908, 4, false, 0},
            {0x910, 8, false, 0}, {0x918, 8, false, 0}, {0x920, 8, false, 0},
            {0x928, 4, false, 0}, {0x92C, 4, false, 0}, {0x930, 2, false, 0},
            {0x932, 2, false, 0}, {0x934, 1, false, 0}, {0x935, 1, false, 0},
            {0x151, 1, false, 0}, {0x980, 1, false, 0}, {0x981, 1, false, 0},
            {0x982, 2, false, 0}, {0x984, 1, false, 0},
            {0x990, 8, false, 0}, {0x998, 8, false, 0},
            {0x9A0, 4, false, 0}, {0x9A4, 4, false, 0},
            {0x9A8, 1, false, 0}, {0x9A9, 1, false, 0},
            {0x9AE, 1, false, 0}, {0x9AF, 1, false, 0},
            {0xF80, 128, true, 0}
        };
        for (auto f : fields) {
            if (a < f.start || a - f.start >= f.size) continue;
            if (a == 0x150 && map.part == 0x9252 && (core[0x140] < 0x88 || core[0x140] > 0x8D))
                return false;
            if (n > f.size - (a - f.start) || (write && !f.writable)) return false;
            const bool changingRoute = write && f.start == 0x204 && alInterrupt();
            if (write && f.start == 0x130) {
                if (a == 0x131 ? (value & 255) : (value & (n == 1 ? 0xE0u : 0xFFE0u)))
                    return false;
                if (a == 0x130) updateRunOverride(static_cast<Byte>(value));
            }
            for (std::size_t i = 0; i < n; ++i) {
                if (write) core[a + i] = static_cast<Byte>(value >> (8 * i));
                else {
                    // SPI with MII displaces the entire GPIO bank.
                    const Word sample = f.start == 0xF18 && (core[0xE04] & 2) ? 0u : core[a+i];
                    value = (value & ~(0xFFu << (8 * i))) | (sample << (8 * i));
                }
            }
            if (changingRoute && !alInterrupt() && hooks.alDeasserted) hooks.alDeasserted();
            if (!write) {
                // A loading external EEPROM can keep DL bit 0 low until
                // a later status pair. Count complete status observations.
                if (eepromBusyReads && a == 0x110) value &= ~Word{1};
                s.acknowledged |= static_cast<Byte>(core[0x220] & f.ack);
                if (f.ack) clearAlEvent(0, f.ack);
            }
            s.recordCore(write, n);
            return true;
        }
        if (!hooks.core || !hooks.core(a, n, write, value)) return false;
        s.recordCore(write, n);
        return true;
    }

    // ECAT_CSR_DATA and CMD, pp. 217-218, 287-288, 308-309.
    Error csr(bool cmd, bool write, Word& data, Session& s) {
        if (busy() && (write || !cmd)) return Error::Busy;
        if (!cmd) {
            if (write) {
                staged = data;
                s.staged = true;
            } else data = (command & 0x40000000u) ? result : staged;
            return Error::None;
        }
        if (!write) {
            if (busy() && pollsLeft) --pollsLeft;
            else advanceCsr(s);
            data = command;
            return s.error;
        }
        const auto size = (data >> 16) & 7u;
        const auto addr = data & 0xFFFFu;
        if ((data & 0xBFF80000u) != 0x80000000u || (size != 1 && size != 2 && size != 4) ||
            addr % size != 0) return Error::Command;
        // The silicon also exposes process RAM via CSR. This model covers
        // the register range only (pp. 209, 277, 298).
        if (addr >= 0x1000) return Error::Unsupported;
        command = data;
        pollsLeft = busyReads;
        s.launched = true;
        // Allow the last key to take effect even if the host never polls.
        if (data == 0x80010041u && core[0x41] == 2 && (staged & 255) == 0x53)
            advanceCsr(s);
        return Error::None;
    }

    // RESET_CTL pp. 42/50/50. Script one requested domain at a time.
    Error resetControl(bool write, Word& data, Session& s) {
        if (!write) {
            data = moduleReset;
            for (unsigned i = 0; i < 2; ++i)
                if (held(phyStart[i], 102)) data |= 2u << i;
            return Error::None;
        }
        if (readyLowReads) return Error::NotReady;
        if (data == 2 || data == 4) {
            const unsigned i = data == 2 ? 0u : 1u;
            if (!held(phyStart[i], 102)) {
                phyStart[i] = bus.nowUs;
                phyNasrModified[i] = false;
                resetPhyStatus(i == 0 ? phyA() : 1);
                if (hooks.moduleReset) hooks.moduleReset(data);
            }
        } else if (data == 1 || data == 0x40) {
            reload(false, data == 1);
            if (data == 0x40 && hooks.moduleReset) hooks.moduleReset(data);
            moduleReset = data;
            s.reset = true;
        } else return Error::Unsupported;
        return Error::None;
    }

    // Address and length, launch/abort and available words or free slots.
    // pp. 219-222, 289-292, 310-313. Simulate the wider register limit
    // on 53/54 without asserting that silicon implements the upper half.
    Error process(std::uint16_t a, bool write, Word& data, Session& s) {
        const bool output = a < 0x40 ? a >= 0x20 : a >= 0x310;
        auto& f = output ? writer : reader;
        if (a < 0x40) {
            if (write != output) return Error::Rights;
            if (!f.busy || f.aborting) return Error::Command;
            if (write) {
                if (f.words.size() == 16 || f.words.size() >= (f.remaining + f.address % 4 + 3) / 4)
                    return Error::Length;
                f.words.push_back(data);
            } else {
                if (f.words.empty()) return Error::NotReady;
                data = f.words.front();
                f.words.pop_front();
            }
            ++f.hostWords;
            advanceFifo(output, s);
        } else if (a == 0x308 || a == 0x310) {
            if (!write) data = (f.remaining << 16) | f.address;
            else {
                if (f.busy || f.aborting) return Error::Busy;
                f.address = data & 65535;
                f.remaining = data >> 16;
                s.staged = true;
            }
        } else if (!write) {
            advanceFifo(output, s);
            const auto count = static_cast<Word>(output ? 16 - f.words.size() : f.words.size());
            data = (f.busy ? 0x80000000u : 0u) | (f.aborting ? 0x40000000u : 0u) |
                   (count << 8) | (count ? 1u : 0u);
        } else if (data == 0x40000000u) {
            f.aborting = true;
            advanceFifo(output, s);
        } else {
            if (f.busy || f.aborting) return Error::Busy;
            const Word end = map.part == 0x9252 ? 0x2000 : 0x3000;
            if (data != 0x80000000u || f.address < 0x1000 || f.address >= end ||
                !f.remaining || f.remaining > end - f.address) return Error::Command;
            f.coreBytes = f.hostWords = 0;
            f.busy = s.launched = true;
            advanceFifo(output, s);
        }
        return Error::None;
    }

    // Chapter 6, table 6-2. Keep the system, ESC and PHY registers intact.
    void wake() {
        asleep = false;
        waitingForRise = true;
        if (power & 0x10000000) readyLowReads = wakeDelay;
        if (!readyLowReads) completeWake();
    }
    void completeWake() {
        if (!(power & 0x10000000)) return;
        power &= 0x0FFFFFFF;
        if (hooks.wakeReady) hooks.wakeReady();
    }
    void sampleReady() {
        if (readyLowReads && !--readyLowReads) completeWake();
    }
    Error writePower(Word data) {
        // PMT_CTRL pp.47-49/56-59/56-59. Reject unsafe fixture requests.
        const Word fields = map.part == 0x9252 ? 0xEC00C000u : 0xEC00C3CEu;
        const auto mode = data >> 29;
        const bool sleep = (data & 0x10000000) != 0;
        if (mode > 3 || (data & ~(fields | 0x10230000u))) return Error::Rights;
        if (sleep && mode != power >> 29) return Error::None; // Both changes ignored.
        if (sleep && (!mode || (map.pdi == 0x80 && (reader.busy || writer.busy || busy())) ||
            (mode == 3 && ((data & 0x08000000) || !(phys[phyA()][0] & phys[1][0] & 0x800)))))
            return Error::Command;
        const bool disable = (data & 0x200000) != 0;
        power = (data & fields) | (power & 0x30000u & ~data) |
                (disable && disableArmed ? 0x200000u : 0u);
        // A live PHY interrupt defeats an early PMT status clear.
        for (unsigned a : {phyA(),1u})
            if (primaryInterrupts[a] & phys[a][30]) latchPower(a);
        disableArmed = disable;
        if (sleep) {
            power |= 0x10000000;
            asleep = true;
        }
        return Error::None;
    }

    Error access(std::uint16_t a, std::size_t n, bool write, Word& data, Session& s) {
        if (!readyLowReads) moduleReset = 0;
        const bool powerRegister = a == (map.pdi == 0x82 ? 0x3084 : 0x84);
        if (powerRegister && hooks.powerAccess) hooks.powerAccess();
        if (a == (map.pdi == 0x82 ? 0x31F8 : 0x1F8)) return resetControl(write, data, s);
        if (!write && a == map.byteTest) data = 0x87654321;
        else if (!write && a == map.hwCfg) {
            data = readyLowReads ? 0u : 0x08000000u | polarity;
            // 53 pp.377-378, 54 pp.399-400. 100FD disables both
            // auto-negotiation and Auto-MDIX for the selected PHY.
            if (data && map.part != 0x9252) data |= linkDefaults();
            sampleReady();
        } else if (!write && powerRegister) {
            data = power | (readyLowReads ? 0u : 1u);
            sampleReady();
        } else if (readyLowReads) return Error::NotReady;
        else if (write && powerRegister) return writePower(data);
        else if ((power & 0x200000) &&
                 (map.pdi == 0x82 ? a < 0x3000 : a < 0x40 || (a >= 0x300 && a <= 0x314))) return Error::NotReady;
        else if (write && a == map.hwCfg && map.part != 0x9252) {
            if (data & ~0x0780001Fu) return Error::Rights;
            phyDefaults = data & 0x07800000u;
            polarity = Byte(data & 31);
        }
        else if (a == map.idRev || a == map.byteTest || a == map.hwCfg) {
            if (write) return Error::Rights;
            data = (Word{map.part} << 16) | revision;
        } else if (map.pdi == 0x80 && (a == 0x300 || a == 0x304)) {
            return csr(a == 0x304, write, data, s);
        } else if (map.pdi == 0x80 && (a < 0x40 || (a >= 0x308 && a <= 0x314))) {
            return process(a, write, data, s);
        } else if (map.pdi == 0x82 && a < 0x3000) {
            if (a < 0x1000) {
                if (!accessCore(a, n, write, data, s)) return Error::Rights;
                if (!s.reset) reloadPdi(); // Same sample order as CSR completion.
            } else {
                if (n > 0x3000u - a) return Error::Address;
                if (!write) data = 0;
                for (unsigned i = 0; i < n; ++i) {
                    Byte value = Byte(data >> (8*i));
                    if (!processByte(a+i, write, false, value)) return Error::Rights;
                    if (!write) data |= Word{value} << (8*i);
                    s.recordCore(write, 1);
                }
            }
            for (unsigned i = 0; i < n; ++i) s.directAddresses.push_back(std::uint16_t(a+i));
            s.directUnits.push_back(Byte(n));
        } else if (!hooks.system || !hooks.system(a, n, write, data)) return Error::Address;
        return Error::None;
    }

    // DS00003421B p. 167 and DS00003422B p. 188. Direct reads fetch
    // before data clocks. Let the fetch consume an event even if CS rises
    // before the reply. The first pad also starts the next prefetch.
    Error directRead(std::uint16_t a, int mode, Session& s, const Fault& fault, unsigned base) {
        const auto& tx = s.requested;
        const auto n = s.clocked;
        Word data{};
        if (tx[0] != 3) {
            if (n < 4) return Error::Short;
            // Section 9.2, pp. 142/163. Fetch only after the entire
            // length has arrived. Dummies and leading pads are separate.
            unsigned left = tx[3] % 128u;
            std::size_t dummy = 4;
            if (tx[3] >= 128) {
                if (n < 5) return Error::Short;
                if (!tx[4] || tx[4] >= 128) return Error::Length;
                left += 128u * tx[4];
                ++dummy;
            }
            if (!left) return Error::Length;
            if (mode != 1 && ((left & 3) || (a & 3))) return Error::Address;
            const auto first = dummy + counts[base];
            std::size_t pos = first;
            while (left) {
                if (a >= 0x3000) return Error::Address;
                const unsigned pad = a & 3u;
                const auto width = (std::min)(left, 4 - pad);
                data = 0;
                const auto error = access(a, width, false, data, s);
                if (error != Error::None) return error;
                // A prefetch alone does not clock the next output unit.
                if (n > pos && fault.busyAtOutput == s.directUnits.size()) pdiError(2);
                if (pos == first && fault.corruptReply) data = *fault.corruptReply;
                if (pos == first && n <= pos) return Error::Short;
                const auto stride = 1u + counts[base+1];
                for (unsigned i = 0; i < width && pos + stride*(pad+i) < n; ++i)
                    s.miso[pos + stride*(pad+i)] = Byte(data >> (8*i));
                left -= width;
                if (left && n <= pos) return Error::Length;
                pos += (pad + width - 1)*stride + 1;
                if (left) pos += counts[base+2];
                if (mode == 1) a = std::uint16_t(a + width);
                if (mode == 2) a = std::uint16_t(a - 4);
            }
            for (auto i = dummy; i < first; ++i) if (tx[i]) return Error::Dummy;
            return n == pos ? Error::None : Error::Length;
        }
        // READ fetches a byte at address completion and another when
        // the current shift starts with SI low.
        for (std::size_t i = 3u + counts[0]; ; ++i) {
            if (a >= 0x3000) return Error::Address;
            const auto error = access(a, 1, false, data, s);
            if (i < n && fault.busyAtOutput == i-2) pdiError(2);
            if (i >= n) return n == 3 ? Error::Short : Error::Si;
            if (error != Error::None) return error;
            s.miso[i] = static_cast<Byte>(data);
            if (tx[i] == 255) return i == n - 1 ? Error::None : Error::Si;
            if (tx[i]) return Error::Si;
            i += counts[(a & 3) == 3 ? 2 : 1];
            if (mode == 1) ++a;
            if (mode == 2) --a;
        }
    }

    // DS00003421B pp. 171-175 and DS00003422B pp. 192-196. In mode 11
    // flush on lane 3 or at CS release, with no wire padding.
    Error directWrite(std::uint16_t a, int mode, Session& s, const Fault& fault, unsigned base) {
        incompleteWrite = fault.incompleteWriteByte && s.clocked < s.requested.size();
        if (s.clocked <= 3u + counts[base]) return Error::Short;
        for (std::size_t i = 3u + counts[base]; i < s.clocked;) {
            if (a >= 0x3000) return Error::Address;
            unsigned width = 0;
            Word data = 0;
            do {
                data |= Word{s.requested[i++]} << (8*width);
                ++width;
                if (i < s.clocked) {
                    const auto gap = counts[base + ((a + width) % 4 ? 1u : 2u)];
                    for (unsigned j = 0; j < gap && i < s.clocked; ++j)
                        if (s.requested[i++]) return Error::Dummy;
                }
            } while (mode == 3 && ((a + width) & 3) && i < s.clocked);
            const bool busyAtCommit = fault.busyAtCommit == s.directUnits.size()+1;
            if (mode == 3 && ((a + width) & 3)) {
                tail = BufferedWrite{a, width, data, busyAtCommit};
                return Error::None;
            }
            if (busyAtCommit) pdiError(1);
            const auto error = access(a, width, true, data, s);
            if (error != Error::None) return error;
            if (mode == 1 || mode == 3) a = std::uint16_t(a + width);
            if (mode == 2) --a;
        }
        return Error::None;
    }

    // At byte resolution, the first clocked output byte consumes its
    // DWORD even when the adapter reports zero RX. DS00001909A p. 106,
    // DS00003421B pp. 151-153, 166 and DS00003422B pp. 172-174, 187.
    Error fifoRead(std::uint16_t a, std::size_t start, Session& s, const Fault& f) {
        const auto& tx = s.requested;
        const bool modern = map.part != 0x9252;
        const bool fast = tx[0] != 3;
        const auto width = s.clocked - start;
        if (modern && fast && (!tx[3] || tx[3] > 64 || tx[3] % 4)) return Error::Length;
        Word data{};
        for (std::size_t i = 0; i < width; ++i) {
            if (modern && fast && i == tx[3]) return Error::Length;
            if (i % 4 == 0) {
                // FIFO data is subject to the same READY gate as its command.
                const auto error = access(a, 4, false, data, s);
                if (error != Error::None) return error;
                if (f.corruptReply) data = *f.corruptReply;
            }
            s.miso[start + i] = static_cast<Byte>(data >> (8 * (i % 4)));
            if (modern && !fast && tx[start + i] != (start + i + 1 == tx.size() ? 255 : 0))
                return Error::Si;
        }
        if (width % 4 || s.clocked < tx.size()) return Error::Short;
        if (width > 64 || (modern && fast && width != tx[3])) return Error::Length;
        return Error::None;
    }

    // Compatibility commits each complete DWORD independently, including
    // the prefix of a cut burst. DS00001909A p. 113, DS00003421B p. 160,
    // DS00003422B p. 181. Keep the FIFO address fixed throughout.
    Error fifoWrite(std::uint16_t a, Session& s) {
        std::size_t pos = 3;
        while (s.clocked - pos >= 4) {
            Word data{};
            for (unsigned lane = 0; lane < 4; ++lane)
                data |= Word{s.requested[pos++]} << (8 * lane);
            const auto error = access(a, 4, true, data, s);
            if (error != Error::None) return error;
        }
        return pos == s.requested.size() ? Error::None : Error::Short;
    }

    Error configure(const Session& s) {
        if (s.clocked != 40) return Error::Length;
        std::copy_n(s.requested.data()+1,39,counts.begin());
        ++configurations;
        return Error::None;
    }

    // One system DWORD or a fixed FIFO burst. See DS00001909A
    // figures 10-4/5/11 and DS00003421B / DS00003422B figures 9-6/7/13.
    Error decode(Session& s, const Fault& f) {
        const auto& tx = s.requested;
        const auto n = s.clocked;
        if (asleep || waitingForRise) {
            if (asleep && n && spiWake) {
                wake();
                s.wake = true;
            }
            std::fill(s.miso.begin(), s.miso.end(), 0);
            return Error::None;
        }
        bool write = n && tx[0] == 2, fast = n && tx[0] == 11;
        unsigned base = write ? 18u : fast ? 3u : 0u;
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
        if (s.phases) {
            if (!n) return Error::Short;
            // Decode from the pins selected by the command, independently
            // of the driver's profile. Tables 10-1/2 and 9-1/2/3.
            const auto& phases = *s.phases;
            if (phases.command.bytes != 1 || phases.command.lanes != (sqi ? 4 : 1))
                return Error::Opcode;
            if (tx[0] == 0x38 || tx[0] == 0xFF) {
                if ((sqi && tx[0] == 0x38) || n != 1 || phases.read) return Error::Opcode;
                sqi = tx[0] == 0x38;
                return Error::None;
            }
            if (tx[0] == 1 && map.pdi == 0x82) {
                if (phases.read || phases.address.bytes || phases.dummy.bytes || phases.length.bytes ||
                    phases.data.bytes != 39 || phases.data.lanes != phases.command.lanes)
                    return Error::Opcode;
                return configure(s);
            }
            unsigned address = 1, data = 2;
            if (sqi) {
                if (!fast && !write) return Error::Opcode;
                base = fast ? 33 : 36;
                address = data = 4;
            } else {
                switch (tx[0]) {
                case 0x3B: base = 6; break;
                case 0xBB: base = 9; address = 2; break;
                case 0x6B: base = 12; data = 4; break;
                case 0xEB: base = 15; address = data = 4; break;
                case 0x32: base = 21; break;
                case 0xB2: base = 24; address = 2; break;
                case 0x62: base = 27; data = 4; break;
                case 0xE2: base = 30; address = data = 4; break;
                default: return Error::Opcode;
                }
                write = base >= 21;
                fast = !write;
            }
            if (phases.read == write || phases.address.bytes != 2 || phases.address.lanes != address ||
                phases.data.lanes != data) return Error::Address;
            const auto length = fast && map.part != 0x9252 ?
                1u + unsigned(tx.size() > 3 && tx[3] >= 128) : 0u;
            if (phases.length.bytes != length || (length && phases.length.lanes != address))
                return Error::Length;
            if (phases.dummy.bytes != counts[base] || (counts[base] && phases.dummy.lanes != address))
                return Error::Dummy;
        } else
#endif
        if (sqi) return Error::Opcode;
        if (n < 2) return Error::Short;
        if (tx[0] == 1 && map.pdi == 0x82) return configure(s);
        if (!write && !fast && tx[0] != 3) return Error::Opcode;
        const bool modern = map.part != 0x9252;
        if (modern && interruptOutput && (base <= 6 || base == 12 || base == 18 || base == 21 || base == 27)) {
            s.miso[1] = core[0x220];
            if (n >= 3) s.miso[2] = core[0x221];
            if (fast && n >= 5) {
                const unsigned dummy = tx[3] >= 128 ? 5 : 4;
                if (n > dummy) s.miso[dummy] = dummyStatus;
            }
            if (!fast && counts[write ? 18 : 0] && n > 3) s.miso[3] = dummyStatus;
        }
        if (n < 3) return Error::Short;
        const auto mode = tx[1] >> 6;
        const auto a = static_cast<std::uint16_t>((tx[1] & 63) * 256 + tx[2]);
        const bool direct = map.pdi == 0x82 && a < 0x3000;
        if (!direct && (mode || (a & 3))) return Error::Address;
        if (direct && !write && mode == 3) return Error::Address;
        if (direct) return write ? directWrite(a, mode, s, f, base) : directRead(a, mode, s, f, base);
        const bool fifo = map.pdi == 0x80 && !write && a < 0x20;
        std::size_t start = 3;
        if (fast) {
            if (modern) {
                if (n <= start) return Error::Short;
                if (!tx[start] || (!fifo && tx[start] > 4)) return Error::Length;
                ++start;
            }
        }
        for (unsigned i = 0; i < counts[base]; ++i) {
            if (n <= start) return Error::Short;
            if (tx[start++] != 0) return Error::Dummy;
        }
        if (n <= start) return Error::Short;
        if (fifo) return fifoRead(a, start, s, f);
        if (map.pdi == 0x80 && write && a >= 0x20 && a < 0x40) return fifoWrite(a, s);
        const auto stride = 1u + counts[base+1];
        const auto width = 1 + (n - start - 1) / stride;
        constexpr std::size_t count = 4;
        Word data{};
        if (write) {
            // Compatibility ignores a partial DWORD. On 0x82 the register
            // may be corrupted at CS rise. Do not invent a value or call
            // a full-width hook (DS00003421B pp. 160, 166 and DS00003422B pp. 181, 187).
            s.systemWriteUncertain = map.pdi == 0x82 && width % count != 0;
            if (width < count) return Error::Short;
            for (std::size_t i = 0; i < count; ++i)
                data |= Word{tx[start + i*stride]} << (8 * i);
        }
        // A CMD poll steps the engine at output start. The last reset
        // command can execute as soon as the full DWORD arrives.
        if (f.stickAfter && *f.stickAfter <= (write ? start + (count-1)*stride : start)) stuck = true;
        const auto error = access(a, count, write, data, s);
        if (error != Error::None) return error;
        if (write) return n == start+3*stride+1 ? Error::None : Error::Length;
        if (f.corruptReply) data = *f.corruptReply;
        for (std::size_t i = 0; i < (std::min)(width, count); ++i)
            s.miso[start + i*stride] = static_cast<Byte>(data >> (8 * i));
        if (width < count) return Error::Short;
        if (n != start+3*stride+1 || (fast && modern && tx[3] != width)) return Error::Length;
        // A bad termination does not undo a read already consumed.
        if (modern && !fast) {
            for (std::size_t i = start; i < n; ++i)
                if (tx[i] != (i == n - 1 ? 0xFF : 0)) return Error::Si;
        }
        return Error::None;
    }

    lan925x::SpiTransfer exchange(const Byte* tx, Byte* rx, std::size_t n, std::int64_t until
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
                                  , const lan925x::LaneFrame* phases = nullptr
#endif
                                  ) {
        using lan925x::ClockActivity;
        const Fault f = log.size() < script.size() ? script[log.size()] : Fault{};
        auto& s = log.emplace_back();
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
        if (phases) s.phases = *phases;
#endif
        if (n) s.requested.assign(tx, tx + n);
        s.deadline = until;
        if (bus.selected || f.refuse) {
            s.error = Error::Refused;
            return s.reported = {0, 0, -9, 0, ClockActivity::NotStarted};
        }
        bus.selected = this;
        selectedSession = log.size() - 1;
        ++bus.sessions;
        s.selectedUs = bus.nowUs;
        if (hooks.selected) hooks.selected();
        s.clocked = (std::min)({n, f.stopAfter.value_or(n), f.resetAfter.value_or(n)});
        s.miso.resize(s.clocked, 0xDE); // poison address, status and dummy
        const auto reached = [&](std::optional<std::size_t> at) { return at && *at <= s.clocked; };
        if (map.pdi == 0x82 && s.clocked && f.busyAtCommand) pdiError(4);
        s.error = decode(s, f);
        if (!s.reset && reached(f.stickAfter)) stuck = true;
        s.released = !reached(f.releaseAfter);
        if (s.released) release();
        // The initiating CS rise precedes the end of initialization.
        if (s.reset) waitingForRise = true;
        if (reached(f.resetAfter)) {
            reset();
            s.reset = true;
        }
        bus.advance(elapsed);
        if (reached(f.lateAfter)) bus.nowUs = (std::max)(until, bus.nowUs);
        s.retiredUs = bus.nowUs;
        const auto received = (std::min)(s.clocked, f.loseAfter.value_or(n));
        // A model violation fails loudly even on a bus with no hardware NACK.
        const bool violation = s.error != Error::None && s.clocked == n;
        s.reported = f.report.value_or(lan925x::SpiTransfer{
            s.clocked, received, violation ? -1 : 0, s.released ? 0 : -6, ClockActivity::Possible});
        std::copy_n(s.miso.begin(), (std::min)(received, s.reported.received), rx);
        return s.reported;
    }
};

} // namespace fixture
