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
#endif
#endif

/// Explicit physical settings. The owner establishes these before calling probeHost.
struct SpiProfile {
    Device device{}; ///< Expected part.
    SpiPdi pdi{}; ///< Declared map. No automatic fallback.
    std::optional<std::uint16_t> revision{}; ///< Exact design revision in ID_REV[15:0]. No wildcard.
    std::uint8_t mode{}; ///< SPI mode 0 or 3, MSB first, separate MOSI and MISO.
    std::uint32_t clockHz{}; ///< Actual configured clock, not the requested rate.
    std::uint32_t boardLimitHz{}; ///< Caller limit for this board, route and load.
    bool externalEepromDefaults{}; ///< External EEPROM, reset SPI dummy counts and no pending write.
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    DirectWait directWait{}; ///< Static SPI accepts only Continuous, independent of pin configuration.
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    bool higherDirectClock{}; ///< Permit rates above 12 MHz only if every interval fits.
    std::optional<DirectBuffers> longFrames{}; ///< Require one command per direct RAM span.
    bool setConfig{}; ///< Program and confirm planner-selected counts during direct startup.
#endif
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

/// One exclusive owner, no retained pointers or automatic retries.
struct SpiPort {
    void* context{}; ///< Borrowed by both callbacks.
    std::size_t maxBytes{}; ///< Includes opcode, address, length, dummy and data clocks.
    /// Sample time and reset generation.
    SpiObservation (*observe)(void*){};
    /// One active-low CS session including setup, hold, release and required inactive time.
    /// The absolute deadline covers acquisition, transfer and cleanup. Return synchronously.
    SpiTransfer (*exchange)(void*, const std::uint8_t* tx, std::uint8_t* rx,
                            std::size_t bytes, std::int64_t deadlineUs){};
};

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
    /// True only after a timely response matching the declared part and revision.
    [[nodiscard]] bool matched() const noexcept { return status == ProbeStatus::HostMatched; }
};

/// Poll BYTE_TEST and READY at most pollsPerPhase times each, then read ID_REV once.
/// All phases share one absolute, exclusive deadline. The caller must bound the backend.
/// The returned observation belongs only to the uninterrupted generation of this call.
[[nodiscard]] ProbeResult probeHost(SpiProfile profile, SpiPort port, std::int64_t deadlineUs,
                                    std::uint16_t pollsPerPhase) noexcept;

} // namespace lan925x
