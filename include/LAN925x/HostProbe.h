/// @file HostProbe.h
/// Bounded, read-only identification of the Microchip four-wire SPI host.
#pragma once

#include "LAN925x/OperationResult.h"
#include "LAN925x/Registers.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace lan925x {

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
enum class DirectWait : std::uint8_t { Continuous, WaitAck, Pause };
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
/// Exclusive borrowed wire storage for long RAM commands. Each array
/// holds capacity bytes. Keep both separate from the payload and each other.
struct DirectBuffers {
    std::uint8_t* tx{};
    std::uint8_t* rx{};
    std::size_t capacity{};
};

/// Pin 10 dedicated to WAIT_ACK, with routing and pulls verified by the owner.
/// Values 1 and 2 correspond to PDI Configuration bits 1:0.
enum class WaitPin : std::uint8_t { None, LowOpenDrain, HighPushPull };
struct SpiTransfer;
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
struct LaneFrame;
#endif

/// Optional synchronous CS session on SpiPort::context. All operations
/// must be bounded. begin borrows the entire frame through end, acquires
/// the bus, selects the chip, allows >=15 ns for pin validity and returns
/// zero counts. Only a proven NotStarted refusal skips end.
struct DirectPort {
    WaitPin pin{};
    unsigned polls{}; ///< Maximum samples per wait, including the initial ACK.
    SpiTransfer (*begin)(void*, const std::uint8_t* tx, std::uint8_t* rx,
                         std::size_t bytes, std::int64_t deadlineUs){};
    /// Retire this slice before returning its own byte counts. Keep CS
    /// active, clock idle and allow >=15 ns from the last sampling edge.
    SpiTransfer (*shift)(void*, std::size_t offset, std::size_t bytes, std::int64_t deadlineUs){};
    std::int32_t (*level)(void*, bool& high){}; ///< Raw level, zero return on success.
    /// Observe hold and inactive times, release CS and bus even on error.
    /// End the buffer loan unconditionally. Return the first cleanup error.
    std::int32_t (*end)(void*, std::int64_t deadlineUs){};
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    /// Required in place of begin for LanePort. All segment callbacks
    /// use LanePort::context. The frame lives through end.
    SpiTransfer (*beginLanes)(void*, const LaneFrame&, const std::uint8_t* tx,
                              std::uint8_t* rx, std::int64_t deadlineUs){};
#endif
};
#endif
#endif

#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
/// Data-only or address-and-data SPI. Only setSqi can enter 4-4-4.
enum class LaneFormat : std::uint8_t { Serial, DualData, DualIo, QuadData, QuadIo, Sqi, Invalid };
#endif

/// Explicit physical settings. The owner establishes these before calling probeHost.
struct SpiProfile {
    Device device{}; ///< Expected part.
    SpiPdi pdi{}; ///< Declared map. No automatic fallback.
    std::optional<std::uint16_t> revision{}; ///< Exact design revision in ID_REV[15:0]. No wildcard.
    std::uint8_t mode{}; ///< MSB first, separate MOSI and MISO. Microchip SPI uses mode 0 or 3.
    std::uint32_t clockHz{}; ///< Actual configured clock, not the requested rate.
    std::uint32_t boardLimitHz{}; ///< Caller limit for this board, route and load.
    bool externalEepromDefaults{}; ///< External EEPROM, reset SPI dummy counts and no pending write.
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    DirectWait directWait{}; ///< Static SPI accepts only Continuous, independent of pin configuration.
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    bool higherDirectClock{}; ///< Permit rates above 12 MHz only if every interval fits.
    std::optional<DirectBuffers> longFrames{}; ///< Require one command per direct RAM span.
    bool setConfig{}; ///< Program and confirm planner-selected counts during direct startup.
    std::optional<DirectPort> segments{}; ///< Required only for Pause or WaitAck.
#endif
#endif
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    LaneFormat lanes{}; ///< Offline sizing. Leave Serial when constructing a controller.
#endif
};

/// All three reads use this many wire bytes per command. Zero means unsupported.
[[nodiscard]] std::size_t hostReadBytes(const SpiProfile& profile) noexcept;

/// Atomic observation in the owner's time domain. Change generation on reset or invalidation.
struct SpiObservation {
    std::int64_t nowUs{}; ///< Nonnegative monotonic microseconds.
    std::uint32_t generation{}; ///< Stable throughout one valid operation.
};

/// One physically retired full-duplex attempt. Zero error codes indicate success.
struct SpiTransfer {
    std::size_t sent{};     ///< Known transmitted byte count.
    std::size_t received{}; ///< Known initialized receive prefix.
    std::int32_t nativeError{}; ///< Backend-specific acquisition or transfer failure.
    std::int32_t cleanupError{}; ///< Retain separately, including CS or unlock failure.
    ClockActivity clocks{}; ///< Unknown unless the adapter supplies stronger evidence.
};

#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
struct BeckhoffPortSettings {
    std::uint8_t mode{}; ///< Actual SPI mode on this port.
    bool lateSample{}; ///< Declared Data Out Sample Mode of the loaded image.
    bool selectHigh{}; ///< Active CS polarity.
    std::uint32_t inactiveNs{}; ///< Guaranteed inactive interval after retirement, even on failure.
};

struct BeckhoffEventSample {
    std::uint32_t value{}; ///< Earlier AL event bytes starting at 0220h, low byte first.
    std::uint8_t bytes{}; ///< Two or three address-phase bytes.
};
#endif

/// One exclusive owner, no retained pointers or automatic retries.
struct SpiPort {
    void* context{}; ///< Borrowed by both callbacks.
    std::size_t maxBytes{}; ///< Includes opcode, address, length, dummy and data clocks.
    /// Sample time and reset generation.
    SpiObservation (*observe)(void*){};
    /// One CS session including setup, hold, release and required inactive time.
    /// The absolute deadline covers acquisition, transfer and cleanup. Return synchronously.
    SpiTransfer (*exchange)(void*, const std::uint8_t* tx, std::uint8_t* rx,
                            std::size_t bytes, std::int64_t deadlineUs){};
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    std::optional<BeckhoffPortSettings> beckhoff{};
#endif
};

#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
/// Contiguous byte slots. A missing phase has both counts zero.
struct LanePhase {
    std::size_t bytes{};
    std::uint8_t lanes{};
};

/// One active-low CS. Data includes direct read pads and all gaps
/// after the initial dummies. Shift each byte most significant group first,
/// bit zero of each group on SIO0. Release for input after the final
/// dummy sample and before the next falling edge. No extra clocks.
struct LaneFrame {
    LanePhase command{}, address{}, length{}, dummy{}, data{};
    bool read{}; ///< Only the data phase reverses direction.
    constexpr std::size_t wireBytes() const noexcept {
        return command.bytes + address.bytes + length.bytes + dummy.bytes + data.bytes;
    }
};

/// One synchronous, retired attempt. TX and RX arrays cover every slot.
/// Return counts of completed slots and initialized RX prefix respectively.
/// Capture enabled SIO1 status on serial addresses and first serial dummy.
/// Zero unused RX slots. Refuse unrepresentable frames before selecting CS.
struct LanePort {
    void* context{};
    std::size_t maxBytes{};
    std::uint8_t pins{}; ///< Independently verified bidirectional SIO lines, 2 or 4.
    std::uint32_t inactiveNs{}; ///< Guaranteed CS high time before returning, including on failure.
    SpiObservation (*observe)(void*){};
    SpiTransfer (*exchange)(void*, const LaneFrame&, const std::uint8_t* tx,
                            std::uint8_t* rx, std::int64_t deadlineUs){};
};
#endif

/// Final result of a single probe. No result grants process RAM access.
enum class ProbeStatus : std::uint8_t {
    InvalidProfile, ///< Unsupported declaration or zero poll limit.
    InvalidPort,    ///< A required callback is missing.
    FrameTooLarge,  ///< One whole command cannot fit.
    ClockError,     ///< Negative or decreasing time.
    Deadline,       ///< Insufficient time or a late return.
    Invalidated,    ///< Reset generation changed during the operation.
    TransferError,  ///< Acquisition or transfer failed.
    CleanupError,   ///< Release failed. A length mismatch can coexist.
    LengthMismatch, ///< Either byte count differs from the requested size.
    ByteOrder,      ///< BYTE_TEST never returned the required pattern.
    NotReady,       ///< HW_CFG never asserted READY.
    FloatingBus,    ///< All ones after a valid BYTE_TEST.
    WrongDevice,    ///< Unexpected chip ID.
    WrongRevision,  ///< Unexpected design revision in ID_REV.
    HostMatched,    ///< Host identification only.
    Busy            ///< Reentry on the same controller.
};

/// A successful host match never authorizes ESC configuration writes or process data.
struct ProbeResult {
    ProbeStatus status{ProbeStatus::InvalidProfile}; ///< Primary outcome.
    SystemRegister phase{SystemRegister::ByteTest}; ///< Last attempted or next required read.
    std::uint16_t address{}; ///< Current host byte offset when a phase was reached.
    std::uint32_t attempts{}; ///< Number of exchange callbacks entered, including failures.
    SpiTransfer lastTransfer{}; ///< Current attempt, empty for preflight failure.
    std::optional<std::uint32_t> value{}; ///< Complete, timely word of this attempt, if any.
    OperationResult detail{}; ///< Wire progress, concurrent faults and remaining obligations.
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    std::optional<BeckhoffEventSample> beckhoffEvents{};
#endif
    /// True only after a timely response matching the declared part and revision.
    [[nodiscard]] bool matched() const noexcept { return status == ProbeStatus::HostMatched; }
};

/// Poll BYTE_TEST and READY at most pollsPerPhase times each, then read ID_REV once.
/// Beckhoff SPI first reads the loaded PDI at 0140h.
/// All phases share one absolute, exclusive deadline. The caller must bound the backend.
/// The returned observation belongs only to the uninterrupted generation of this call.
[[nodiscard]] ProbeResult probeHost(SpiProfile profile, SpiPort port, std::int64_t deadlineUs,
                                    std::uint16_t pollsPerPhase) noexcept;

} // namespace lan925x
