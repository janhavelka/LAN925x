/// @file OperationResult.h
/// Bounded operation outcomes and remaining work for the bus owner.
#pragma once

#include "LAN925x/Registers.h"

#include <cstddef>
#include <cstdint>

namespace lan925x {

/// Stable primary outcomes. Pending requires a later check by the caller.
enum class OperationCode : std::uint8_t {
    InvalidRequest = 0,
    Success = 1,
    Pending = 2,
    InvalidPort = 3,
    FrameTooLarge = 4,
    ClockError = 5,
    Deadline = 6,
    Invalidated = 7,
    TransferError = 8,
    LengthMismatch = 9,
    CleanupError = 10,
    ByteOrder = 11,
    NotReady = 12,
    FloatingBus = 13,
    WrongDevice = 14,
    WrongRevision = 15,
    Busy = 16,
    ConfigurationMismatch = 17
};

enum class Operation : std::uint8_t { None, HostProbe, CoreRead, CompatibilityStartup, FieldRead,
                                      CoreWrite, UserRamRead, UserRamWrite, Reset,
                                      LinkRead, AlControlConsume, StationAliasWrite, AlStatusWrite,
                                      ManagerRead, ActivationConsume, ManagerControl, FmmuRead,
                                      PramRead, PramWrite, FifoAbort,
                                      IrqRead, IrqConfigure, IrqSources, SoftwareIrq, IrqClear,
                                      IrqClockStart, IrqClockRestore,
                                      AlEventRead, AlEventMaskWrite, EcatEventRead,
                                      WatchdogRead, ProcessWatchdogConsume, DcRead,
                                      SyncRead, SyncNext, SyncAcknowledge, SyncCycleWrite,
                                      SyncActivationWrite, LatchConfigure, LatchStatusRead,
                                      LatchConsume, EepromRead, MiiRead, MiiConsume, MiiWrite,
                                      PhyPortsRead, PhyPortClear, PhyInterruptMode, PhyInterruptRecheck,
                                      PhyBankClear, PhyIdentityWrite,
                                      FreeRunRead, TimerRead, TimerLoad, TimerEnable, TimerStop,
                                      GpioRead, GpoWrite, LedRead, LedOverride, LedDisable, LedPolarity,
                                      DiagnosticRead, SpanRead, SpanWrite, EepromWrite, EepromReload,
                                      ClockWrite, SyncStartWrite, MmdRead, MmdConsume,
                                      EdpdRead, EdpdWrite, EeeEnable, EeeAdvertisement, PhyMaintenance,
                                      SignalQualityPrepare, SignalQualityCapture, SignalQualityRead,
                                      PhyPower, PhyPowerCheck, PowerSelect, Sleep, Wake, CoreDisable, CoreEnable,
                                      WakeArm, WakeObserve, WakeAcknowledge, WakeMode, WakeRead, WakeWrite,
                                      DirectStartup,
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
                                      LaneMode,
#endif
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
                                      EmulationPoll, EmulationSupply, EmulationFinish,
#endif
};
enum class OperationPhase : std::uint8_t {
    Preflight, ByteTest, HwCfg, IdRev, CsrIdle, CsrLaunch, CsrWait, CsrData, SystemRead, CsrStage,
    ResetRequest, ResetHold, ResetPoll, FifoIdle, FifoStage, FifoLaunch, FifoCredits,
    FifoData, FifoComplete, FifoAbort, SystemWrite, DirectRead, DirectWrite, SetConfig
};

/// Only a positive refusal before CS rules out both clocks and a wake cycle.
enum class ClockActivity : std::uint8_t {
    Unknown,    ///< No guarantee, even with zero known bytes.
    NotStarted, ///< Adapter guarantees no CS assertion and no clocks.
    Possible    ///< Some or all clocks may have occurred.
};

/// Independent obligations. Satisfy all applicable conditions before normal use.
struct OpenConditions {
    bool transferNotRetired{};     ///< Isolate the port and retain storage until retirement.
    bool busNotReleased{};         ///< Restore CS and exclusive bus ownership before more traffic.
    bool csrCommandOutstanding{};  ///< Resolve the command or reset before reusing the CSR port.
    bool fifoEngineActive{};       ///< Finish or abort the engine before starting another transfer.
    bool bufferPossiblyOpened{};   ///< Resolve the buffer handoff before starting another image.
    bool writePossiblyCommitted{}; ///< Verify device state before any repeat of the write.
    bool eepromClaimUnresolved{};  ///< A local claim may remain. Coordinate with the master.
    bool eepromCommandOutstanding{}; ///< A local EEPROM command may still be executing.
    bool miiClaimUnresolved{};      ///< Reconcile PDI ownership with the master.
    bool miiCommandOutstanding{};   ///< A management command may still be executing.
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    bool parallelResetRequired{}; ///< Restore the bus and reset through the external chip pin.
#endif
};

/// Current attempt or failed admission to the next attempt. No history allocation.
struct AttemptResult {
    std::size_t requested{}; ///< Wire bytes in each direction, zero before exchange.
    std::size_t sent{};     ///< Raw reported TX count.
    std::size_t received{}; ///< Raw reported RX count.
    ClockActivity clocks{};
    bool lengthMismatch{};
    bool clockConflict{}; ///< Reported progress contradicts NotStarted.
    bool deviceEffectPossible{};
    bool generationChanged{};
    bool invalidTime{}; ///< Negative or decreasing clock sample.
    bool deadlineReached{}; ///< Sample at or beyond the exclusive deadline.
    bool deadlineAfterReturn{}; ///< First reached after a timely exchange completion sample.

    [[nodiscard]] bool lateReturn() const noexcept {
        return requested != 0 && deadlineReached && !deadlineAfterReturn;
    }
};

/// First failure, cumulative wire progress and independent terminal observations.
struct OperationResult {
    OperationCode code{OperationCode::InvalidRequest};
    Operation operation{};
    OperationPhase phase{};
    RegisterPath space{}; ///< Invalid until a location is selected.
    std::uint32_t offset{};
    std::uint32_t attempts{}; ///< Exchange callbacks entered.
    std::uint32_t sent{};     ///< Known TX bytes, including framing and failed attempts.
    std::uint32_t received{}; ///< Known RX bytes, not a count of usable payload bytes.
    std::int32_t nativeError{};
    std::int32_t cleanupError{};
    bool deviceEffectPossible{}; ///< Sticky across the entire operation.
    AttemptResult attempt{};
    OpenConditions open{};
};

} // namespace lan925x
