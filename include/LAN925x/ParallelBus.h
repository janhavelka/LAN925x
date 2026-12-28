/// @file ParallelBus.h
/// Offline HBI cycle plans and the caller-owned synchronous port contract.
#pragma once

#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS

#include "LAN925x/HostProbe.h"

#include <array>
#include <cstdint>
#include <optional>

namespace lan925x {
namespace detail { class SpiSystem; }

enum class ParallelAddressing : std::uint8_t { SingleLatch, DualLatch, Indexed, Separate };
enum class ParallelStrobes : std::uint8_t { ReadWrite, DirectionEnable };
enum class ParallelOrder : std::uint8_t { Little, Big };
enum class ParallelWait : std::uint8_t { Fixed, PushPull, OpenDrain };

struct ParallelProfile {
    Device device{};
    std::uint8_t pdi{};
    std::uint8_t chipMode{}; ///< Sampled CHIP_MODE[1:0].
    std::uint8_t dataBits{}; ///< 8 or 16.
    ParallelAddressing addressing{}; ///< One ALELO, ALEHI then ALELO, or live address.
    ParallelStrobes strobes{};
    ParallelOrder order{};
    bool selectHigh{};
    bool readHigh{}; ///< RD active level, or RD_WR level for read.
    bool writeHigh{}; ///< WR or ENB active level.
    bool aleHigh{};
    bool qualifyAle{};
    ParallelWait wait{}; ///< Fixed uses time bounds, including when WAIT_ACK is unwired.
    bool waitHigh{}; ///< WAIT level. True for push-pull, false for open drain or fixed delay.
    bool delayReadAck{};
    bool nonPostedWrite{};
    bool byteEnableHigh{};
    bool byteEnablesConnected{}; ///< For external BE pins only.
};

inline constexpr std::array<std::uint8_t, 3> parallelIndex{0x00, 0x08, 0x10};
inline constexpr std::array<std::uint8_t, 3> parallelData{0x04, 0x0C, 0x14};
inline constexpr std::uint8_t parallelFifo = 0x18;
inline constexpr std::uint8_t parallelByteOrder = 0x1C;

enum class ParallelTarget : std::uint8_t { SystemDword, SystemPoll, FifoDword, CoreUnit, IndexedLocal };
enum class ParallelDirection : std::uint8_t { Read, Write };
enum class ParallelStatus : std::uint8_t {
    InvalidProfile, InvalidAccess, FirstReadRequired, RecoveryRequired, Ready
};

struct ParallelAccess {
    ParallelTarget target{};
    ParallelDirection direction{};
    std::uint16_t address{}; ///< Byte offset in the selected map. FIFO uses zero.
    std::uint32_t value{}; ///< Write value in internal byte order, or raw local configuration value.
    std::uint8_t pair{}; ///< Index/data pair for indexed system and core access.
    std::uint8_t unitCount{1};
    /// Physical unit indices within a DWORD, in transfer order. Only used for DWORD targets.
    std::array<std::uint8_t, 4> units{0, 1, 2, 3};
    std::uint8_t coreBytes{}; ///< CoreUnit only. One byte or an aligned word.
};

struct ParallelHistory {
    /// A caller-observed completed read after initialization or return to D0.
    bool readCompleted{};
    /// Elapsed since prior strobe became inactive. Empty for an idle bus with no prior cycle.
    std::optional<std::uint32_t> idleNs{};
    bool postedWritePending{}; ///< Carry from the last completed plan, including index writes.
    std::uint16_t priorRecoveryNs{}; ///< Last completed cycle's recoveryNs, zero on a fresh bus.
};

enum class ParallelAddressPin : std::uint8_t { AleLow, AleHigh, Address };

struct ParallelAddressPhase {
    ParallelAddressPin pin{};
    std::uint16_t value{};
    std::uint16_t mask{}; ///< Driven AD or A pins. A0 is absent in separate 16-bit addressing.
};

struct ParallelTiming {
    std::uint16_t alePulseNs{};
    std::uint16_t addressSetupNs{}; ///< Before ALE trailing edge or, with live A, before strobe.
    std::uint16_t addressHoldNs{};
    std::uint16_t aleToStrobeNs{};
    std::uint16_t directionSetupHoldNs{};
    std::uint16_t dataSetupNs{}; ///< Before write trailing edge (leading edge for non-posted).
    std::uint16_t strobeMinNs{};
    std::uint16_t fixedActiveNs{}; ///< Hold strobe at least this long with fixed delay.
    std::uint16_t recoveryNs{}; ///< Inactive strobe to the next address or strobe.
    std::uint16_t cycleMinNs{}; ///< Minimum leading edge interval where separately specified.
    std::uint16_t dataReleaseNs{}; ///< Read strobe/CS inactive to guaranteed high impedance.
    std::uint16_t ackSampleAfterNs{}; ///< Earliest ACK sample after both CS and strobe are active.
    std::uint16_t ackToDataNs{};
    std::uint16_t waitReleaseNs{}; ///< CS inactive to WAIT_ACK high impedance, if enabled.
};

struct ParallelCycle {
    std::array<ParallelAddressPhase, 2> address{};
    std::uint8_t addressCount{};
    ParallelDirection direction{};
    std::uint8_t dataBytes{}; ///< Physical data bus width.
    std::uint8_t valueByte{}; ///< Internal byte offset for packing the data delivered by a read.
    std::uint8_t payloadBytes{}; ///< Payload length. May be one byte on a 16-bit core cycle.
    std::uint8_t readShift{}; ///< Shift right after converting the physical sample to internal order.
    std::uint16_t output{}; ///< Physical write data.
    bool swapDataBytes{}; ///< Convert a physical 16-bit sample to internal order.
    bool endSelHigh{}; ///< Live END_SEL for demultiplexed addressing only.
    bool selectDuringAddress{};
    bool selectHigh{};
    bool rdLevel{}; ///< Active RD level, idle RD level, or RD_WR direction.
    bool wrLevel{}; ///< Active or idle WR level, or active ENB level.
    std::uint8_t beMask{}; ///< Driven BE pins for this cycle, bit 0 for BE0.
    std::uint8_t beLevels{};
    bool waitForAck{};
    bool waitHigh{}; ///< Sample the opposite level for ACK, only while CS is active.
    bool indexSetup{}; ///< Internal index programming. No caller payload in this cycle.
    bool completesDword{}; ///< Only here does a DWORD write or read effect take place.
    ParallelTiming timing{};
    bool dataBeforeStrobe{}; ///< Drive write data before the leading edge and keep it through the trailing edge.
    bool requireWait{}; ///< Capture WAIT assertion before accepting ACK on a read or a non-posted write.
};

struct ParallelPlan {
    ParallelStatus status{ParallelStatus::InvalidProfile};
    std::array<ParallelCycle, 8> cycles{}; ///< At most four index writes and four data cycles.
    std::uint8_t count{};
    bool postedWritePending{}; ///< Assume this only after all planned cycles succeed.
};

/// Plans one operation without reading a clock, invoking a port, or updating history.
/// For indexed access, the caller establishes the declared byte order in HBI_CFG
/// (same order for the selected pair or FIFO) before planning data cycles.
[[nodiscard]] ParallelPlan planParallel(const ParallelProfile& profile, const ParallelAccess& access,
                                        const ParallelHistory& history) noexcept;

/// Port callbacks share an absolute exclusive monotonic microsecond deadline.
/// Latch drives the described ALE phases or live address with all strobes inactive.
/// Read relinquishes the data pins before asserting the strobe. Read/write
/// executes one data strobe and ends it even on failure. Release
/// deasserts CS, leaves strobes inactive and relinquishes the shared pins.
/// For a Controller binding it also observes recoveryNs before returning.
/// Use at most one callback of each applicable kind per cycle. The caller
/// observes recovery and allows time for release, including WAIT_ACK turn-off.
/// Keep CS active from the first qualified ALE or data strobe through the
/// end of the data strobe. Meet both the minimum strobe and ACK/data timing
/// when handshaking. Bound ACK samples even if time stalls. No callback may retry.
/// Use the cycle's timing and waitForAck fields, including fixed waits during
/// startup before the EEPROM settings have been verified.
/// Result counts are bytes driven/sampled, with address and release reporting
/// zero data bytes. A successful read reports received only, a write sent
/// only. ClockActivity denotes pin activity. A positive refusal
/// guarantees no pin activity. Preserve late return, generation changes,
/// possible effects and cleanup errors in OperationResult. An uncertain unit
/// invalidates the transcript. The owner resolves open conditions before reuse.
struct ParallelPort {
    void* context{};
    OperationResult (*latchAddress)(void*, const ParallelProfile&, const ParallelCycle&,
                                    std::int64_t deadlineUs){};
    OperationResult (*readUnit)(void*, const ParallelProfile&, const ParallelCycle&,
                                std::uint16_t& sample, std::int64_t deadlineUs){};
    OperationResult (*writeUnit)(void*, const ParallelProfile&, const ParallelCycle&,
                                 std::int64_t deadlineUs){};
    OperationResult (*releaseBus)(void*, const ParallelProfile&, const ParallelCycle&,
                                   std::int64_t deadlineUs){};
    SpiObservation (*observe)(void*){}; ///< Monotonic time and reset generation.
    std::uint16_t cycleUs{}; ///< Upper bound for all three callbacks including recovery.
};

/// Caller-owned HBI transport and its recovery state. Keep one binding
/// alive for the lifetime of its controller. Construction performs no I/O.
class ParallelBinding final {
public:
    ParallelBinding(ParallelPort port, ParallelProfile profile) noexcept : port_(port), profile_(profile) {}
    ParallelBinding(const ParallelBinding&) = delete;
    ParallelBinding& operator=(const ParallelBinding&) = delete;

private:
    friend class Controller;
    friend class detail::SpiSystem;
    [[nodiscard]] bool direct() const noexcept { return profile_.pdi >= 0x90; }
    [[nodiscard]] bool supportsCore(std::size_t address, std::size_t length) const noexcept {
        return profile_.dataBits == 8 || profile_.addressing == ParallelAddressing::Indexed ||
               profile_.byteEnablesConnected || ((address | length) & 1u) == 0;
    }
    ParallelPort port_;
    ParallelProfile profile_;
    std::optional<std::uint32_t> faultGeneration_{};
    std::optional<std::uint32_t> postedGeneration_{};
    std::optional<std::uint32_t> timingGeneration_{};
    bool externalReset_{};
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    ParallelOrder wakePointerOrder_{}; ///< HBI_CFG pair 2, sampled during discovery.
#endif
};

} // namespace lan925x

#endif
