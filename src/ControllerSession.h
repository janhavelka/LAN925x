#pragma once

#include "LAN925x/Controller.h"
#include "SystemAccess.h"

namespace lan925x {

// Poll plans budget at least four exchanges per core field. That
// covers a single direct frame (at most 34 slots) even at the legacy
// nine-byte rate. Compatibility CSR polls each need a full host read.
inline std::uint32_t Controller::maxPollFrames() const noexcept {
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (const auto* bus = parallelBinding()) {
        const auto& p = bus->profile_;
        const auto units = p.dataBits == 16 ? 2u : 4u;
        const auto cycles = units * (p.addressing == ParallelAddressing::Indexed ?
                                    (bus->direct() ? units + 1u : 2u) : 1u);
        // Three callbacks per cycle. Allow a further index setup for sleep.
        return (UINT32_MAX - 3 * units) / (3 * cycles);
    }
#endif
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    if (profile_.pdi == SpiPdi::Compatibility && profile_.lanes != LaneFormat::Serial) {
        const auto bytes = static_cast<std::uint32_t>(hostReadBytes(profile_));
        if (bytes > 9) return UINT32_MAX / bytes;
    }
#endif
    return UINT32_MAX / 9;
}

namespace detail {
SyncRoute syncRoute(Device device, unsigned channel, std::uint32_t config, unsigned pme) noexcept;

// Only the enclosing named operation can select a field and its effects.
// A supplied value denotes a write, including zero. Only User RAM can
// supply one through startCore. Reset owns a fixed sequence separately.
struct CoreRequest {
    std::uint32_t address;
    std::uint32_t width;
    std::optional<std::uint32_t> data{};
};

// An indirect launch may consume the field before DATA is retrieved.
// Direct prefetch and a partial write on CS rise also precede a valid reply.
inline bool coreIssued(const OperationResult& d) noexcept {
    return d.attempt.deviceEffectPossible &&
           (d.phase == OperationPhase::CsrLaunch || d.phase == OperationPhase::DirectRead ||
            d.phase == OperationPhase::DirectWrite);
}

inline bool coreCompleted(const OperationResult& d) noexcept {
    return d.phase == OperationPhase::CsrData || d.code == OperationCode::Success;
}

struct CoreReply {
    OperationResult detail{}; // Physical failure location and cumulative session progress.
    CoreRequest field{};
    std::optional<std::uint32_t> value{};
    std::optional<std::uint32_t> lastCommand{}; // Last trustworthy CMD sample.
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    std::optional<std::uint16_t> earlyAlEvents{}; ///< Address phase after verified event enable.
    std::optional<std::uint8_t> earlyStatus{}; ///< Packed INT_STS during the first dummy.
#endif
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    std::optional<BeckhoffEventSample> beckhoffEvents{};
#endif
};
} // namespace detail

// Only the controller and its tests can name this type. Neither a probe
// nor a transcript is an input.
class Controller::Session final {
public:
    // Discovery and ordered validation share one ownership interval.
    Session(Controller& owner, std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    Session(Controller& owner, std::int64_t deadlineUs, StartupLimits limits) noexcept;
    [[nodiscard]] CompatibilityResult advanceStartup() noexcept;
    [[nodiscard]] StartupRecipe* validation() noexcept;
    [[nodiscard]] ProbeResult finish() noexcept;

    // One field on an already validated controller. No callbacks until start.
    Session(Controller& owner, std::int64_t deadlineUs) noexcept;
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    // The same seam serves both contexts. Keep the session alive while
    // Pending. At most two exchanges per call for reads, three for writes.
    [[nodiscard]] detail::CoreReply startCore(detail::CoreRequest field, std::uint16_t polls,
                                              std::uint32_t writeMask = 0) noexcept;
    [[nodiscard]] detail::CoreReply checkCore() noexcept;
    [[nodiscard]] detail::SystemReply readSystem(SystemRegister reg) noexcept;

private:
    friend class Controller;
    friend class Controller::IrqClockTest;
    OperationResult beginHost(Operation op, bool valid) noexcept;
    detail::SystemReply readCheckedWord(SystemRegister reg, std::uint16_t laterReads = 0,
                                    std::uint16_t laterWrites = 0) noexcept;
    OperationResult finishHost(Operation op, OperationResult result, bool write, bool blocked = false) noexcept;
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
    friend class Controller::Wake;
#endif
    friend class Controller::Reset;
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    friend class Controller::Power;
#endif
    friend class Controller::AlDl;
    friend class Controller::Mappings;
    friend class Controller::EventRegisters;
    friend class Controller::Watchdogs;
    friend class Controller::DcRead;
#if defined(LAN925X_ENABLE_CLOCK_CONTROLS) && LAN925X_ENABLE_CLOCK_CONTROLS
    friend class Controller::ClockControls;
#endif
#if defined(LAN925X_ENABLE_SYNC_START) && LAN925X_ENABLE_SYNC_START
    friend class Controller::SyncStart;
#endif
    friend class Controller::SyncPulses;
    friend class Controller::PinFunctions;
    friend class Controller::LatchCapture;
    friend class Controller::EepromRead;
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
    friend class Controller::EepromEmulation;
#endif
#if defined(LAN925X_ENABLE_EEPROM_WRITE) && LAN925X_ENABLE_EEPROM_WRITE
    friend class Controller::EepromMaintenance;
#endif
    friend class Controller::Mii;
    friend class Controller::PhyPorts;
    friend class Controller::Diagnostics;
    friend class Controller::SpanAccess;
    OperationResult readPadPower(Operation op, unsigned reads, unsigned writes, unsigned& pme) noexcept;
    void releasePad(const OperationResult& detail) noexcept;
    friend class Controller::PramEngine;
    friend class Controller::FifoAbort;
    void beginGroup(WireBudget* budget = nullptr) noexcept;
    void reserveGroup(unsigned reads, unsigned writes, unsigned hostWrites = 0,
                      unsigned hostReads = 0, bool currentWrite = false, unsigned extraHoldUs = 0) noexcept;
    detail::CoreReply advanceGroup(detail::CoreRequest field, std::uint16_t polls,
                                   unsigned laterReads, unsigned laterWrites,
                                   std::optional<std::uint32_t> expectedIdle = {},
                                   unsigned finalHostWrite = 0, unsigned finalHostReads = 0,
                                   unsigned extraHoldUs = 0) noexcept;
    WireBudget* budget_{};
    bool grouped_{}; // Named operation owns release across several fields.
    enum class Key { None, Intermediate, Final };
    Key key_{};
    enum class Step { Idle, Running, Pending, WriteReady, Ended };
    detail::CoreReply launchCore(std::optional<std::uint32_t> expectedIdle = {}) noexcept;
#if (defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI) || \
    (defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS) || \
    (defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI)
    detail::CoreReply writeDirect() noexcept;
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    CompatibilityResult advanceConfig(std::uint16_t remaining, std::uint32_t pauses) noexcept;
    CompatibilityResult checkWaitMux() noexcept;
#endif
    void checkpoint() noexcept;
    static StartupRecipe makeRecipe(const Controller& owner, std::uint16_t limit) noexcept;
    bool contradictsBinding(EscRegister field, std::uint32_t value, bool straps) const noexcept;
    void releaseDiscovery(const OperationResult& detail) noexcept;
    void releaseField(const OperationResult& detail) noexcept;
    detail::CoreReply publishCore(detail::SystemReply reply, OperationPhase phase,
                                  bool outstanding) noexcept;

    Controller& owner_;
    AccessState prior_;
    detail::SpiSystem system_;
    StartupRecipe recipe_;
    ProbeResult result_{};
    bool active_{};
    bool validating_{};
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    bool muxChecked_{};
#endif
    bool standalone_{};
    Step step_{Step::Idle};
    detail::CoreRequest field_{};
    std::uint16_t left_{};
    std::uint16_t writePolls_{};
    std::uint32_t mergeMask_{};
    std::uint32_t mergeValue_{};
    std::optional<std::uint32_t> command_{};
    detail::Discovery discovery_{};
    StartupLimits limits_{};
};

} // namespace lan925x
