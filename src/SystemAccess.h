#pragma once

#include "LAN925x/FifoPlan.h"
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
#include "LAN925x/DirectPlan.h"
#endif

namespace lan925x {
struct DirectPlan;
class Controller;
struct ParallelPlan;
struct ParallelAccess;
struct ParallelProfile;
}
namespace lan925x::detail {

#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
constexpr std::size_t beckhoffFrameBytes(std::size_t address, std::size_t length, bool write) noexcept {
    return (address >= 0x2000 ? 3u : 2u) + unsigned(!write) + length;
}
constexpr unsigned beckhoffConfiguration(const BeckhoffPortSettings& settings) noexcept {
    return settings.mode | (unsigned(settings.selectHigh) << 4) | (unsigned(settings.lateSample) << 5);
}
constexpr bool beckhoffPortMatches(const SpiProfile& profile, const SpiPort& port) noexcept {
    return beckhoff(profile.pdi) == port.beckhoff.has_value() &&
           (!port.beckhoff || (port.beckhoff->mode == profile.mode && port.beckhoff->inactiveNs >= 240));
}
#endif

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
// Two observed microsecond ticks cover a 490 ns write even at a tick boundary.
inline constexpr std::uint32_t directHoldUs = 2;
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
bool validDirectBuffers(const DirectBuffers& buffers, const std::uint8_t* payload = nullptr,
                        std::size_t length = 0) noexcept;
DirectCounts directCounts(const SpiProfile& profile) noexcept;
bool validDirectWait(const SpiProfile& profile) noexcept;
#endif
inline DirectRequest directRequest(std::size_t address, std::size_t length, bool write) noexcept {
    const auto mode = length == 1 ? DirectCommand::ByteWrite : DirectCommand::DwordWrite;
    return {write ? mode : DirectCommand::FastRead, address, length};
}
#endif

// An 8 KiB quad write with configured gaps can exceed 65535 slots.
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
using WireCount = std::uint32_t;
#else
using WireCount = std::uint16_t;
#endif
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
WireCount planBeckhoffSpan(std::size_t capacity, std::size_t address, std::size_t length, bool write) noexcept;
#endif

struct LaneInstruction {
    std::uint8_t read, write, command, address, data, dummy;
};
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
LaneInstruction instruction(LaneFormat format) noexcept;
LaneFrame laneFrame(const SpiProfile&, const std::uint8_t* tx, std::size_t bytes) noexcept;
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
inline LaneInstruction directInstruction(const SpiProfile& profile) noexcept {
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    if (profile.lanes != LaneFormat::Serial) return instruction(profile.lanes);
#else
    (void)profile;
#endif
    return {0x0B,0x02,1,1,1,1};
}
#endif

struct SystemReply {
    OperationResult detail{}; // Cumulative within one bounded operation.
    std::optional<std::uint32_t> value{}; // Only a successful read.
    std::optional<std::uint16_t> addressSample{};
    std::optional<std::uint8_t> dummySample{};
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    std::optional<BeckhoffEventSample> beckhoffEvents{};
#endif
    std::int64_t admittedUs{}; // Last clock sample before a successful exchange.
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    bool indexPoll{}; // Only an incomplete index-0 signature permits another HBI poll.
#endif
};

struct HostLayout {
    std::size_t read{}, write{}, readGap{}, writeGap{};
};
HostLayout hostLayout(const SpiProfile& profile, bool configured) noexcept;

// Borrowed for one operation. Each call transfers at most one typed DWORD.
// The enclosing operation owns field masks, engine state and recovery.
// Reserve mandatory later DWORDs in the same deadline.
class SystemAccess {
public:
    [[nodiscard]] SystemReply read(SystemRegister reg, std::size_t index = 0,
                                   std::uint16_t followingReads = 0,
                                   std::uint16_t followingWrites = 0) noexcept {
        return transfer(reg, index, std::nullopt, followingReads, followingWrites);
    }
    [[nodiscard]] SystemReply write(SystemRegister reg, std::uint32_t data,
                                    std::size_t index = 0, std::uint16_t followingReads = 0,
                                    std::uint16_t followingWrites = 0) noexcept {
        return transfer(reg, index, data, followingReads, followingWrites);
    }

protected:
    ~SystemAccess() = default;

private:
    virtual SystemReply transfer(SystemRegister reg, std::size_t index,
                                 std::optional<std::uint32_t> data,
                                 std::uint16_t followingReads, std::uint16_t followingWrites) noexcept = 0;
};

class SpiSystem final : public SystemAccess {
public:
    SpiSystem(Controller& owner, std::int64_t deadlineUs) noexcept;
    // Only opt into samples with the 53/54 PDI interrupt output enabled.
    // The controller (or synchronous free probe) owns the profile and port throughout.
    SpiSystem(const SpiProfile& profile, const SpiPort& port, std::int64_t deadlineUs,
              bool sampleInterrupts = false) noexcept
        : profile_(profile), port_(port), deadline_(deadlineUs), sample_(sampleInterrupts) {}
    SpiSystem(const SpiProfile&&, const SpiPort&, std::int64_t, bool = false) = delete;
    SpiSystem(const SpiProfile&, const SpiPort&&, std::int64_t, bool = false) = delete;
    SpiSystem(const SpiSystem&) = delete;
    SpiSystem& operator=(const SpiSystem&) = delete;

#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    OperationResult changeMode(bool enable) noexcept;
#endif
    void sampleInterrupts(bool enabled) noexcept { sample_ = enabled; }
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    void configured(bool enabled) noexcept { configured_ = enabled; }
    void pinVerified() noexcept { pinVerified_ = true; }
    [[nodiscard]] SystemReply setConfig() noexcept;
#endif

    // Continue a validated generation across calls. Check again at publication.
    void resume(SpiObservation last) noexcept { previous_ = last; anchored_ = true; }
    // Account for earlier sessions without changing this session's progress.
    void continueWire(std::int64_t startUs, std::uint32_t sent, std::uint32_t elapsedHoldUs) noexcept {
        start_ = startUs;
        wireBytes_ = sent;
        elapsedHoldUs_ = elapsedHoldUs;
    }
    std::int64_t startUs() const noexcept { return start_; }
    std::uint32_t elapsedHoldUs() const noexcept { return elapsedHoldUs_; }
    std::uint32_t wireBytes() const noexcept { return wireBytes_; }
    // Borrow the controller's epoch for the lifetime of a RAM operation.
    void watchMapping(const std::uint64_t& epoch) noexcept { mapping_ = &epoch; epoch_ = epoch; }
    OperationCode checkpoint(AttemptResult& attempt) noexcept;
    void publish(OperationResult& detail) noexcept;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    [[nodiscard]] OperationCode waitDirect(AttemptResult& attempt) noexcept;
    [[nodiscard]] SystemReply transferDirect(std::size_t address, std::size_t length,
                                             const std::uint8_t* source, std::uint8_t* destination) noexcept;
#endif
#if (defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI) || \
    (defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS) || \
    (defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI)
    [[nodiscard]] SystemReply readDirect(std::uint32_t address, std::uint32_t width,
                                         bool startup = false) noexcept;
#endif
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    void verifyBeckhoffPdi() noexcept { verifyBeckhoffPdi_ = true; }
    [[nodiscard]] SystemReply transferBeckhoff(std::size_t address, std::size_t length,
                                                const std::uint8_t* source,
                                                std::uint8_t* destination) noexcept;
#endif
    // One fixed-address command. Copy valid lanes only on exact success.
    [[nodiscard]] OperationResult readFifo(const FifoBurst& burst, std::uint8_t* destination) noexcept {
        return exchange(SystemRegister::PramReadData, 0, std::nullopt, 0, 0, &burst, destination).detail;
    }
    [[nodiscard]] OperationResult writeFifo(const FifoBurst& burst, const std::uint8_t* source) noexcept {
        return exchange(SystemRegister::PramWriteData, 0, std::nullopt, 0, 0, &burst, nullptr, source).detail;
    }
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    [[nodiscard]] bool parallelDirect() const noexcept { return parallel_ && profile_.pdi == SpiPdi::Direct; }
    void bootstrapParallel() noexcept { parallelBootstrap_ = true; }
    [[nodiscard]] bool supportsParallelCore(std::size_t address, std::size_t length) const noexcept;
    [[nodiscard]] unsigned parallelCoreCycles(std::size_t address, std::size_t length) const noexcept;
    [[nodiscard]] SystemReply transferParallelCore(std::size_t address, std::size_t width,
                                                   std::optional<std::uint32_t> data = {}) noexcept;
    [[nodiscard]] unsigned parallelFifoWords() const noexcept { return parallelFifoWords_; }
    [[nodiscard]] bool parallelLastWordPossible() const noexcept { return parallelLastWordPossible_; }
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    [[nodiscard]] SystemReply wakeParallel() noexcept;
#endif
#endif
    [[nodiscard]] SpiObservation last() const noexcept { return previous_; }
    // After an enforced wait, keep its cost in the full operation budget
    // but no longer charge it against the time remaining at each read.
    void finishHold(std::uint32_t holdUs) noexcept {
        elapsedHoldUs_ += holdUs;
        reserve(0, 0);
    }
    bool canWait(std::uint32_t us) const noexcept {
        return previous_.nowUs >= 0 && deadline_ > previous_.nowUs &&
               deadline_ - previous_.nowUs > us;
    }
    void reserve(std::uint16_t reads, std::uint16_t writes, std::uint32_t holdUs = 0,
                 WireCount wireBytes = 0) noexcept {
        reservedHoldUs_ = holdUs;
        reservedReads_ = reads;
        reservedWrites_ = writes;
        reservedWireBytes_ = wireBytes;
    }

    // A refused reservation caused no traffic. Permit a shorter plan within
    // the same deadline. Every other failure remains final.
    bool retryShorter() noexcept {
        if (!shortOfTime_) return false;
        shortOfTime_ = failed_ = false;
        return true;
    }

private:
    OperationCode checkpoint(AttemptResult& attempt, SpiObservation now) noexcept;
    SystemReply transfer(SystemRegister reg, std::size_t index,
                         std::optional<std::uint32_t> data,
                         std::uint16_t followingReads, std::uint16_t followingWrites) noexcept override {
        return exchange(reg, index, data, followingReads, followingWrites, nullptr, nullptr);
    }
    SystemReply exchange(SystemRegister reg, std::size_t index, std::optional<std::uint32_t> data,
                         std::uint16_t followingReads, std::uint16_t followingWrites,
                         const FifoBurst* burst, std::uint8_t* destination,
                         const std::uint8_t* source = nullptr) noexcept;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    SystemReply exchangeParallel(SystemRegister reg, const RegisterInfo& info, std::optional<std::uint32_t> data,
                                 std::uint16_t followingReads, std::uint16_t followingWrites,
                                 const FifoBurst* burst, std::uint8_t* destination,
                                 const std::uint8_t* source) noexcept;
    bool runParallel(const ParallelPlan& plan, std::uint32_t& word) noexcept;
    ParallelPlan parallelPlan(const ParallelAccess& access, const ParallelProfile* profile = nullptr) const noexcept;
    OperationCode admitParallel(std::size_t cycles, unsigned followingSystem = 0) noexcept;
#endif

#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    SystemReply exchangeBeckhoff(std::uint16_t address, std::size_t length,
                                 const std::uint8_t* source, std::uint8_t* destination,
                                 RegisterPath space, std::uint16_t reads = 0,
                                 std::uint16_t writes = 0) noexcept;
    SystemReply systemBeckhoff(SystemRegister reg, const RegisterInfo& info,
                               std::optional<std::uint32_t> data, std::uint16_t reads,
                               std::uint16_t writes) noexcept;
#endif

    SystemReply fail(OperationCode code) noexcept {
        failed_ = true;
        progress_.code = code;
        return {progress_};
    }
    // Shared admission, wire accounting, retirement and optional status samples.
    SystemReply runFrame(RegisterPath space, std::uint16_t address, const std::uint8_t* tx,
                         std::uint8_t* rx, std::size_t size, bool write,
                         std::uint16_t followingReads = 0, std::uint16_t followingWrites = 0,
                         const DirectPlan* plan = nullptr) noexcept;
    const SpiProfile& profile_;
    const SpiPort& port_;
    std::int64_t deadline_;
    SpiObservation previous_{};
    std::int64_t start_{};
    OperationResult progress_{};
    bool sample_;
    bool failed_{};
    bool shortOfTime_{}; // The last admission could not reserve its plan.
    bool anchored_{};
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    bool verifyBeckhoffPdi_{};
#endif
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    bool parallel_{};
    bool parallelBootstrap_{};
    std::uint8_t parallelFifoWords_{};
    bool parallelLastWordPossible_{};
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    bool configured_{};
    bool pinVerified_{};
    SpiTransfer exchangeSegments(const DirectPlan& plan, std::int64_t pending, const std::uint8_t* tx,
                                 std::uint8_t* rx, OperationCode& status) noexcept;
#else
    static constexpr bool configured_ = false;
#endif
    std::uint16_t reservedReads_{};
    std::uint16_t reservedWrites_{};
    WireCount reservedWireBytes_{};
    std::uint32_t reservedHoldUs_{};
    std::uint32_t elapsedHoldUs_{};
    std::uint32_t wireBytes_{}; // Successful bytes since start_, independent of operation progress.
    const std::uint64_t* mapping_{};
    std::uint64_t epoch_{};
};

struct Discovery {
    SystemRegister next{SystemRegister::ByteTest};
    bool repolled{}; // A later match cannot erase a failed BYTE_TEST or low READY.
    std::uint16_t polls{};
    ProbeResult advance(const SpiProfile& profile, SystemAccess& system,
                        std::uint16_t pollsPerPhase) noexcept;
    ProbeResult run(const SpiProfile& profile, SystemAccess& system,
                    std::uint16_t pollsPerPhase) noexcept;
};

std::uint16_t chipId(Device device) noexcept;
// Compare one complete word without polling or advancing discovery.
OperationCode checkHostSample(const SpiProfile& profile, SystemRegister reg,
                              std::uint32_t word) noexcept;
ProbeStatus probeFailure(const OperationResult& detail) noexcept;

} // namespace lan925x::detail
