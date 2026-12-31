/// @file Controller.h
/// One caller-serialized LAN925x controller and its access state.
#pragma once

#include "LAN925x/FifoPlan.h"
#include "LAN925x/StartupRecipe.h"
#include "LAN925x/ConfigArea.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>

namespace lan925x {
namespace detail { class SpiSystem; }

enum class AccessState : std::uint8_t {
    Closed,     ///< No validated configuration.
    Validating, ///< An exclusive operation is in progress.
    Ready,      ///< Complete startup in the current reset generation.
    Uncertain   ///< Possible device effects or failed bus release. Inspect the result.
};

/// Nonzero limits for each host polling phase, DL/EEPROM pairs and each CSR command.
struct StartupLimits {
    std::uint16_t host{};
    std::uint16_t eeprom{};
    std::uint16_t csr{};
};

/// Only detail.code == Success opens access. All samples are diagnostic.
struct CompatibilityResult {
    OperationResult detail{}; ///< Last physical phase and cumulative wire counts.
    std::optional<std::uint32_t> hostValue{}; ///< Host sample during discovery.
    std::optional<StartupRead> target{}; ///< Current core read, even if the reply was lost.
    std::optional<std::uint32_t> lastCommand{}; ///< Last trustworthy CMD sample for target.
    StartupResult validation{}; ///< Includes the first mismatching field and raw value.
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    std::optional<std::uint16_t> earlyAlEvents{}; ///< Address phase after verified event enable.
    std::optional<std::uint8_t> earlyStatus{}; ///< Packed INT_STS during the first dummy.
#endif
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    std::optional<BeckhoffEventSample> beckhoffEvents{};
#endif
};

/// A selector preserves its address space. There is no numeric address form.
using FieldSelector = std::variant<SystemRegister, EscRegister, PhyRegister>;

struct FieldResult {
    OperationResult detail{}; ///< Last physical phase and cumulative progress.
    std::optional<RegisterInfo> target{}; ///< Selected field, distinct from the host port.
    std::optional<std::uint32_t> value{}; ///< Only on success, in place under mask.
    std::uint32_t mask{}; ///< Reviewed bits. Zero for a refused selector.
    std::optional<std::uint32_t> lastCommand{}; ///< Last trustworthy CSR command sample.
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    std::optional<std::uint16_t> earlyAlEvents{}; ///< Address phase after verified event enable.
    std::optional<std::uint8_t> earlyStatus{}; ///< Packed INT_STS during the first dummy.
#endif
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    std::optional<BeckhoffEventSample> beckhoffEvents{};
#endif
};

/// Sequential observations, not a simultaneous sample. Bit n in each
/// port mask denotes ESC port n, independent of physical PHY routing.
struct LinkSnapshot {
    std::uint8_t descriptor{}, portCount{};
    std::uint16_t stationAddress{}, stationAlias{};
    std::uint32_t dlControl{};
    std::uint16_t dlStatus{};
    bool aliasEnabled{};
    std::uint8_t physicalLink{}, loopClosed{}, communication{};
};

/// Progress of the named core access, independent of system DATA staging.
/// Completed denotes a matching completion, not readback or a pending event.
enum class CoreEffect : std::uint8_t { None, Possible, Completed };

enum class PinPackage : std::uint8_t { Unknown, Qfn64, Tqfp64, Tqfp80 };

/// SPI with GPIO. Pair i controls logical pins 2i and 2i+1.
struct GpioRouting {
    PinPackage package{};
    std::uint16_t connected{}; ///< Individually verified GPIOs. Exclude disputed nets.
    std::uint8_t outputPairs{}, openDrainPairs{}; ///< Exact EEPROM word 3, low then high byte.
};

struct GpioSnapshot {
    std::uint16_t outputs{}, openDrain{}; ///< Decoded pair settings expanded to individual bits.
    std::uint16_t gpo{}, gpi{}; ///< Raw register samples, in order. Neither proves wiring.
};

enum class Indicator : std::uint8_t { Run, Error };

/// STATE_RUNLED mode couples the indications. Declare how the two drivers are wired.
enum class StateLed : std::uint8_t { Separate, MatchingPolarity, OneInverter, IndependentDrivers };

struct LedRouting {
    PinPackage package{};
    /// Electrically verified nets in HW_CFG order, LINK0/1/2, RUN, ERR.
    /// Omit ERR on a grounded pad. Global enable/disable needs every affected net.
    std::uint8_t connected{};
    StateLed state{}; ///< Separate means STATE_RUNLED is disabled.
};

struct LedSnapshot {
    bool disabled{}, overridden{};
    std::uint8_t code{}; ///< Current indication, even after automatic cancellation.
    std::optional<std::uint8_t> activeHigh{}; ///< HW_CFG polarity mask on 53/54 only.
};

struct PinResult {
    OperationResult detail{};
    std::optional<std::uint32_t> lastCommand{};
    std::optional<GpioSnapshot> gpio{};
    std::optional<LedSnapshot> led{};
    CoreEffect write{}; ///< Target only. DATA staging alone never sets this.
};

enum class MiiPhy : std::uint8_t { A, B, External };

/// Standard 100BASE-TX registers 0-8 or LAN9252 external 100BASE-FX
/// registers 0-3. Confirm TX register 4 and its pause bits before writing.
struct ExternalPhy {
    enum class Medium : std::uint8_t { Copper, Fiber };
    std::uint32_t address{0xFFFFFFFFu};
    bool pauseAdvertisement{};
    Medium medium{Medium::Copper};
};

/// One ESC port, independent of the PHY address. All four bytes saturate.
struct PortErrors {
    std::uint8_t invalidFrames{}, receive{}, forwarded{}, lostLink{};
    std::optional<std::uint8_t> status{}; ///< 0518+n, only with MI link detection active.
};

struct PhyPortSnapshot {
    std::uint8_t portCount{}, processingErrors{};
    std::array<PortErrors,3> ports{}; ///< Only indices below portCount are present.
    bool linkDetection{};
};

struct PhyPortResult {
    OperationResult detail{};
    std::uint32_t generation{};
    std::uint16_t address{};
    std::optional<std::uint32_t> lastCommand{};
    std::optional<PhyPortSnapshot> snapshot{};
};

/// Interpret 030E only with the loaded PDI. Raw includes reserved bits.
enum class ReadTermination : std::uint8_t { None, Missing, Continued, WrongLength };
struct MicrochipError {
    ReadTermination termination{};
    bool incomplete{}, commandDuringWrite{}, readNotReady{}, writeOverrun{};
};
struct BeckhoffError {
    std::uint8_t commandBits21{}, clocksModulo8{};
    bool terminationError{}, terminationMissing{}, readBusy{};
};
struct DirectHbiError {
    bool writeAddress{}, readAddress{}, writeBusy{}, readBusy{};
};
struct PdiError {
    std::uint8_t raw{};
    std::variant<std::monostate, MicrochipError, BeckhoffError, DirectHbiError> decoded{};
};

/// Offline. LAN9252 reserves all bits. Undocumented layouts on 53/54 retain only raw.
[[nodiscard]] std::optional<PdiError> decodePdiError(Device device, std::uint8_t loadedPdi,
                                                     std::uint8_t raw) noexcept;

enum class DiagnosticState : std::uint8_t { Unavailable, Unread, Observed, Stale, Failed };
struct DiagnosticSample {
    std::uint32_t raw{}; ///< Only Observed and Stale have a sample.
    std::uint16_t address{};
    RegisterPath path{};
    std::uint8_t widthBytes{};
    DiagnosticState state{};
};

/// Ordered register observations. Keep the generation with any cached copy.
struct DiagnosticSnapshot {
    Device device{};
    std::uint32_t generation{};
    std::array<DiagnosticSample, 34> samples{};
    /// Decode from this capture alone. No value if either field is missing or stale.
    [[nodiscard]] std::optional<PdiError> pdiError() const noexcept;
};

struct DiagnosticResult {
    OperationResult detail{};
    std::optional<std::uint32_t> lastCommand{};
    std::uint8_t index{}; ///< Current or last slot in samples.
    DiagnosticSnapshot snapshot{};
};

/// Decode successful samples from one PHY in one generation, in order.
struct PhyIdentity {
    std::uint16_t msb{}, lsb{}; ///< Registers 2 and 3. Writable, not proof of the fitted part.
    constexpr std::uint32_t identifier() const noexcept { return (std::uint32_t{msb} << 16) | lsb; }
    constexpr unsigned model() const noexcept { return (lsb >> 4) & 63u; }
    constexpr unsigned revision() const noexcept { return lsb & 15u; }
};

/// Keep both register 1 samples. Either can include an intervening drop.
struct PhyLinkEvidence {
    std::uint16_t first{}, current{};
    constexpr bool firstUp() const noexcept { return (first & 4) != 0; }
    constexpr bool currentUp() const noexcept { return (current & 4) != 0; }
    constexpr bool remoteFault() const noexcept { return ((first | current) & 16) != 0; }
    constexpr bool jabber() const noexcept { return ((first | current) & 2) != 0; }
};

struct PhyMode {
    enum class Speed { Unknown, Mbps10, Mbps100 };
    Speed speed{};
    std::optional<bool> fullDuplex{}, reversedPolarity{}, resolvedMdix{};
    bool autoDone{}; ///< Without this, speed describes configuration only.
};

/// Integrated register 31 and optional register 27. Ignore reserved bits.
[[nodiscard]] PhyMode phyMode(std::uint16_t special,
                              std::optional<std::uint16_t> indication = {}) noexcept;

enum class MmdDevice : std::uint32_t { Pcs = 3, AutoNegotiation = 7, Vendor1 = 30 };
struct MmdSelector {
    MmdDevice device{};
    std::uint32_t index{}; ///< Decimal register number, validated before narrowing.
};

#if (defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE) || \
    (defined(LAN925X_ENABLE_PHY_MMD) && LAN925X_ENABLE_PHY_MMD) || \
    (defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY)
enum class MmdPhase : std::uint8_t {
    CheckEnable, AddressMode, CheckAddressMode, Index, CheckIndex, DataMode, CheckDataMode, Transfer
};
struct MmdProgress {
    MmdSelector selector{};
    // One entry per MmdPhase. CheckEnable applies only to advertisement writes.
    std::array<CoreEffect,8> commands{};
};
#endif

#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
/// Bit 0 is PHY A, bit 1 is B. Includes commands whose replies were lost.
struct SignalQualityState {
    std::uint8_t touched{}, testMode{};
    bool prepared{};
    std::uint8_t captured{}; ///< PHYs with a successful capture since preparation.
};

/// LAN9253/54 square mode. Defaults follow the register descriptions.
struct SignalQualitySettings {
    std::uint32_t mseFilter{14}, mseScale{}, peakFilter{5}, peakScale{};
    std::array<std::uint32_t,7> thresholds{163,130,103,82,65,52,41}; ///< SQI 1 through 7.
    /// Validate every field before narrowing. Returns the final enabled PHY_DCQ_CFG word.
    [[nodiscard]] std::optional<std::uint16_t> enabledWord() const noexcept;
};

enum class PeakStatus : std::uint8_t { Valid, Invalid, NotReady };
struct SignalQualityReading {
    std::uint16_t mse{}; ///< Nine data bits even when invalid.
    bool mseValid{};
    std::uint8_t index{}; ///< SQI has no validity indication.
    std::uint8_t peak{}; ///< Raw code, including invalid and not-ready values.
    PeakStatus peakStatus{PeakStatus::NotReady};
};

/// One captured channel, raw MMD 30 words 16 through 20 in decimal order.
struct SignalQuality {
    std::uint16_t meanError{}, mseWord{}, worstMseWord{}, indexWord{}, peakWord{};
    [[nodiscard]] SignalQualityReading current() const noexcept;
    [[nodiscard]] SignalQualityReading worst() const noexcept;
};

struct SignalQualityProgress {
    SignalQualityState state{};
    unsigned completed{}; ///< Completed MI commands including selector checks.
    std::optional<SignalQuality> sample{}; ///< Only after a successful five-word read and release.
};
#endif

#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
enum class PhyAction : std::uint8_t {
    None, SoftReset, Restart, Force10Half, Force10Full, Force100Half, Force100Full,
    Near10, Near100, Connector10, Connector100, TdrTx, TdrRx, MatchedLength,
    Advertisement, NextPage, TdrPattern, Crossover, LinkDefaults
};
enum class PhyLink : std::uint8_t { Unknown, Down, Up10, Up100 };
struct PhyMaintenanceRequest {
    MiiPhy phy{MiiPhy::External}; ///< Explicit integrated A or B.
    ExternalPhy::Medium medium{static_cast<ExternalPhy::Medium>(255)};
    PhyLink link{};
    PhyAction action{};
    std::uint32_t value{}; ///< Only for explicit configuration operations.
};

struct PhyMaintenanceProgress {
    PhyAction action{};
    std::optional<std::uint16_t> originalControl{}, originalIndication{}, originalSetting{};
    std::optional<std::uint32_t> originalHardware{};
    std::uint16_t polls{};
    CoreEffect crossover{}, control{}, trigger{}, setting{}, restoreControl{}, restoreCrossover{};
    bool testActive{}; ///< Verified loopback. Next check starts restoration.
    bool restoreRequired{}, settingsRestored{};
    std::optional<std::uint8_t> faultType{}, distance{}, matchedLength{}; ///< Raw codes on success.
    std::optional<OperationCode> releaseFailure{}; ///< Independent failure of the final MI cleanup.
};
namespace detail { enum class PhyStep : std::uint8_t; }
#endif

struct MiiResult {
    OperationResult detail{};
    std::uint32_t generation{};
    std::uint8_t chipMode{}, phyAddress{}, registerNumber{};
    std::uint16_t address{}; ///< Current ESC register.
    std::optional<std::uint32_t> lastCommand{}; ///< CSR CMD sample.
    std::optional<std::uint16_t> initialStatus{}, lastStatus{};
    std::optional<std::uint16_t> readStatus{}, writeStatus{}; ///< Last poll per MI command.
    std::optional<std::uint8_t> ecatAccess{}, pdiAccess{};
    CoreEffect claim{}, release{}; ///< CSR effects. Check the owner bits separately.
    CoreEffect read{}, write{}; ///< MI command progress, including possible consuming reads.
    std::uint16_t readPolls{}, writePolls{};
    bool restored{}; ///< Verified prior selector and data words before release.
    std::optional<std::uint16_t> data{}; ///< Successful read or word sent by a successful update.
    CoreEffect portClear{}; ///< One CSR write can clear bits 5 and 3 across ALL ports.
    std::optional<std::uint8_t> port{}; ///< Requested single port. Empty for a whole-bank clear.
    std::array<std::optional<std::uint8_t>,3> beforeClear{};
#if (defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE) || \
    (defined(LAN925X_ENABLE_PHY_MMD) && LAN925X_ENABLE_PHY_MMD) || \
    (defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY)
    std::optional<MmdProgress> mmd{}; ///< With MMD, read/write above describe only Transfer.
#endif
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    std::optional<PhyMaintenanceProgress> maintenance{};
#endif
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    std::optional<SignalQualityProgress> signal{};
#endif
};

struct EepromReadResult {
    OperationResult detail{};
    std::uint32_t generation{}, wordAddress{};
    std::uint16_t address{}; ///< Current ESC register, distinct from the EEPROM word.
    std::optional<std::uint32_t> lastCommand{}; ///< CSR CMD sample.
    std::optional<std::uint16_t> dlStatus{}, initialStatus{}, lastStatus{};
    std::optional<std::uint8_t> configuration{}, access{}; ///< Latest ownership observations.
    CoreEffect claim{}, addressWrite{}, command{}, release{}; ///< CSR effects only.
    std::uint16_t polls{}; ///< Post-command EEPROM status observations.
    bool sawReadBusy{};
    std::uint8_t windowBytes{};
    std::optional<std::array<std::uint8_t, 8>> data{}; ///< First windowBytes valid on success.
};

enum class DcSource : std::uint8_t {
    System, SystemLow, Receive0, Receive1, Receive2, Processing,
    EcatBufferChange, PdiBufferStart, PdiBufferChange, TimeDifference, SpeedDifference
};

/// Nanoseconds modulo the width of the selected register. No implicit
/// conversion between local time and the ESC's copy of system time.
template<class UInt> struct LocalTime { UInt ns{}; };
template<class UInt> struct SystemTime { UInt ns{}; };

struct SystemTimeDifference {
    std::uint32_t raw{};
    bool localCopySmaller{}; ///< Relative to received system time, even at zero magnitude.
    [[nodiscard]] constexpr std::uint32_t magnitudeNs() const noexcept { return raw & 0x7FFFFFFFu; }
};

struct SpeedDifference {
    std::uint16_t raw{};
    [[nodiscard]] constexpr std::int32_t counts() const noexcept {
        return static_cast<std::int32_t>(raw) - ((raw & 0x8000) ? 65536 : 0);
    }
};

/// The generation dates the read. A capture may be old or uninitialized.
/// A successful read establishes neither freshness nor synchronization.
struct DcSample {
    DcSource source{};
    std::uint32_t generation{};
    std::variant<SystemTime<std::uint64_t>, SystemTime<std::uint32_t>,
                 LocalTime<std::uint64_t>, LocalTime<std::uint32_t>,
                 SystemTimeDifference, SpeedDifference> value{};
};

struct DcResult {
    OperationResult detail{};
    std::uint16_t address{}; ///< Current indirect target, including the selected half.
    std::optional<std::uint32_t> lastCommand{};
    CoreEffect snapshotRead{}; ///< Low-byte latch at 0910 or a buffer timestamp.
    std::optional<DcSample> sample{}; ///< Only on complete success.
};

#if (defined(LAN925X_ENABLE_CLOCK_CONTROLS) && LAN925X_ENABLE_CLOCK_CONTROLS) || \
    (defined(LAN925X_ENABLE_SYNC_START) && LAN925X_ENABLE_SYNC_START)
struct ClockWriteResult {
    OperationResult detail{};
    std::uint32_t generation{};
    std::uint16_t address{}; ///< Current indirect target, including guards.
    std::optional<std::uint32_t> lastCommand{};
    CoreEffect low{}, high{}; ///< Separate effects, even on failure between halves.
    /// Discard previous DC observations, including differences, even while pending.
    [[nodiscard]] bool discardObservations() const noexcept {
        return low != CoreEffect::None || high != CoreEffect::None;
    }
};
#endif

#if defined(LAN925X_ENABLE_CLOCK_CONTROLS) && LAN925X_ENABLE_CLOCK_CONTROLS
enum class ClockSetting : std::uint8_t {
    CompareLatch0, TimeOffset, TimeDelay, SpeedStart, TimeFilter, SpeedFilter
};
#endif

enum class SyncChannel : std::uint8_t { Sync0, Sync1 };
enum class LatchRoute : std::uint8_t { SharedPad, Unavailable, HeldLow, AlternatePad };
enum class LatchChannel : std::uint8_t { Latch0, Latch1 };
enum class LatchEdge : std::uint8_t { Rising, Falling };
enum class LatchMode : std::uint8_t { Continuous, SingleEvent };

/// Expected assignment. The caller also confirms the board routes this pad.
struct LatchInput {
    LatchChannel channel{};
    LatchRoute route{LatchRoute::Unavailable};
    bool pdiOwned{};
};

struct LatchModes {
    LatchMode rising{}, falling{};
};

struct LatchStatus {
    LatchModes modes{};
    bool pinHigh{}, risingPending{}, fallingPending{};
};

struct LatchResult {
    OperationResult detail{};
    std::uint16_t address{};
    std::optional<std::uint32_t> lastCommand{};
    std::uint32_t generation{};
    LatchInput input{};
    std::optional<LatchEdge> edge{};
    CoreEffect controlWrite{}, timeRead{}; ///< timeRead tracks the low command only.
    std::uint8_t possibleEventMask{}; ///< Selected status byte, bit 0 rising or 1 falling.
    std::optional<LatchStatus> status{}; ///< Successful status or pre-capture observation.
    std::optional<SystemTime<std::uint64_t>> time{}; ///< Complete pair, no freshness guarantee.
    [[nodiscard]] constexpr bool overwriteRisk() const noexcept {
        return status && edge && (*edge == LatchEdge::Rising ? status->modes.rising :
                                  status->modes.falling) == LatchMode::Continuous;
    }
};

/// Complete Activation byte. Never merge a readback into a new write.
namespace syncActivation {
inline constexpr std::uint8_t active = 1, generate0 = 2, generate1 = 4, autoActivate = 8,
                              extendStart = 16, checkStart = 32, shortHorizon = 64, debugPulse = 128;
}

struct SyncRoute {
    std::uint8_t packagePin{}; ///< Shared pad on the ESC package, independent of board wiring.
    SyncDrive drive{};
    bool outputSelected{}, mappedToAl{}, pmeSelected{};
    LatchRoute latch{};
    [[nodiscard]] constexpr bool outputRouted() const noexcept { return outputSelected && !pmeSelected; }
};

/// Sequential observations. First pending flags describe activation, not signal levels.
struct SyncSnapshot {
    std::uint8_t control{}, activation{}, activationStatus{};
    std::uint16_t pulseLength10Ns{};
    std::uint32_t interval0Ns{}, offset1Ns{};
    SyncRoute sync0{}, sync1{};
    [[nodiscard]] constexpr bool pdiOwned() const noexcept { return (control & 1) != 0; }
    [[nodiscard]] constexpr LatchInput latchInput(LatchChannel channel) const noexcept {
        if (channel == LatchChannel::Latch0) return {channel, sync0.latch, (control & 16) != 0};
        if (channel == LatchChannel::Latch1) return {channel, sync1.latch, (control & 32) != 0};
        return {channel, LatchRoute::Unavailable, false};
    }
    [[nodiscard]] constexpr bool first0Pending() const noexcept { return (activationStatus & 1) != 0; }
    [[nodiscard]] constexpr bool first1Pending() const noexcept { return (activationStatus & 2) != 0; }
    [[nodiscard]] constexpr bool outsideHorizon() const noexcept { return (activationStatus & 4) != 0; }
    [[nodiscard]] constexpr bool singleShot() const noexcept { return interval0Ns == 0; }
    [[nodiscard]] constexpr bool acknowledgeMode() const noexcept { return pulseLength10Ns == 0; }
    [[nodiscard]] constexpr std::uint32_t pulseNs() const noexcept {
        return std::uint32_t{10} * pulseLength10Ns;
    }
};

struct SyncResult {
    OperationResult detail{};
    std::uint16_t address{}; ///< Current indirect target, zero during PMT_CTRL.
    std::optional<std::uint32_t> lastCommand{};
    std::uint32_t generation{};
    std::optional<SyncChannel> channel{};
    std::optional<SyncSnapshot> snapshot{};
    std::optional<SystemTime<std::uint64_t>> next{};
    std::optional<bool> wasAsserted{}; ///< Status sampled by this acknowledgement only.
    CoreEffect statusRead{}, controlWrite{};
};

/// Sequential PDI observations. Diagnostic reads can themselves reload the PDI timer.
struct WatchdogSnapshot {
    std::uint16_t dlStatus{}, divider{}, pdiTicks{}, processTicks{};
    std::uint8_t processExpiries{}, pdiExpiries{}; ///< 255 is a lower bound.

    [[nodiscard]] constexpr bool pdiReloaded() const noexcept { return (dlStatus & 2) != 0; }
    [[nodiscard]] constexpr std::uint32_t tickNs() const noexcept {
        return (std::uint32_t{divider} + 2) * 40;
    }
    [[nodiscard]] constexpr std::optional<std::uint64_t> pdiIntervalNs() const noexcept {
        if (!pdiTicks) return std::nullopt;
        return std::uint64_t{pdiTicks} * tickNs();
    }
    /// The process disable note names the PDI count in all three editions.
    [[nodiscard]] constexpr std::optional<std::uint64_t> processIntervalNs() const noexcept {
        if (!pdiTicks || !processTicks) return std::nullopt;
        return std::uint64_t{processTicks} * tickNs();
    }
};

enum class ProcessWatchdogState : std::uint8_t { Expired, ActiveOrDisabled };

struct WatchdogResult {
    OperationResult detail{};
    EscRegister target{};
    std::optional<std::uint32_t> lastCommand{};
    std::optional<WatchdogSnapshot> snapshot{};
    std::optional<ProcessWatchdogState> processStatus{};
    CoreEffect statusRead{}; ///< Possible acknowledgement even without usable status.
};

enum class SmDirection : std::uint8_t { PdiWrite, PdiRead, Reserved };
enum class SmMode : std::uint8_t { Buffered, Mailbox, Reserved };
enum class SmAction : std::uint8_t { Deactivate, Reactivate, AcknowledgeLow, AcknowledgeHigh };

/// One image. Buffered mode reserves three lengths in device RAM.
struct ManagerSpan {
    std::size_t manager{};
    SmDirection direction{SmDirection::Reserved};
    SmMode mode{SmMode::Reserved};
    std::uint32_t start{}, length{};
};

/// Sequential observations only. Enable and Repeat Request are unknown here.
struct ManagerSnapshot {
    ManagerSpan span{};
    std::uint8_t control{}, status{};
    bool watchdog{}, pdiInterrupt{}, ecatInterrupt{};
    bool writeOpen{}, readOpen{}, interruptRead{}, interruptWrite{};
    std::optional<bool> mailboxFull{};
    std::optional<std::uint8_t> lastBuffer{}; ///< Buffered mode, 0..2 if written.
};

struct ManagerActivation {
    std::uint8_t raw{};
    bool enabled{}, repeatRequest{};
    [[nodiscard]] constexpr bool latchEcat() const noexcept { return (raw & 0x40) != 0; }
    [[nodiscard]] constexpr bool latchPdi() const noexcept { return (raw & 0x80) != 0; }
};

/// Absolute bit numbers, inclusive. Physical addresses may include registers.
struct MappingBits {
    std::uint64_t logicalFirst{}, logicalLast{};
    std::uint32_t physicalFirst{}, physicalLast{};
};

struct FmmuSnapshot {
    std::uint32_t logicalStart{};
    std::uint16_t length{}, physicalStart{};
    std::uint8_t logicalStartBit{}, logicalStopBit{}, physicalStartBit{};
    bool ecatRead{}, ecatWrite{}, enabled{};
    std::optional<MappingBits> bits{}; ///< Absent for empty, reversed or overflowing ranges.
};

struct MappingResult {
    OperationResult detail{};
    std::size_t index{};
    EscRegister target{};
    std::optional<std::uint32_t> lastCommand{};
    std::optional<ManagerSnapshot> manager{};
    std::optional<ManagerActivation> activation{};
    std::optional<FmmuSnapshot> fmmu{};
    CoreEffect activationRead{}, pdiWrite{};
};

/// Caller-validated description. Copies expire together on revocation.
/// Discard all copies before destroying the controller.
class MappingToken {
public:
    [[nodiscard]] ManagerSpan span() const noexcept { return span_; }
private:
    friend class Controller;
    const class Controller* owner_{};
    std::uint64_t epoch_{};
    std::uint32_t generation_{};
    ManagerSpan span_{};
};

/// Storage for this span only. Supply exactly one pointer. Planning never dereferences it.
struct RamBuffer {
    std::uint8_t* destination{};   ///< PDI read.
    const std::uint8_t* source{}; ///< PDI write.
    std::size_t capacity{};
};

struct RamSpan {
    std::size_t address{}, length{}; ///< Absolute ESC byte address and byte count.
    RamBuffer storage{};
};

/// The caller verifies that the entire region is free of manager reservations.
struct ScratchWindow {
    std::size_t start{}, length{};
    SmDirection direction{SmDirection::Reserved};
    FifoWindow range{FifoWindow::Lower};
};

/// One declared image. Retain the successor after each span.
class ImageWindow {
public:
    ImageWindow(MappingToken token, ManagerSpan expected,
                FifoWindow range = FifoWindow::Lower) noexcept
        : token_(token), image_(expected), range_(range) {}

    /// First and last byte effects for this session. Offline plans are projections.
    [[nodiscard]] CoreEffect opened() const noexcept { return opened_; }
    [[nodiscard]] CoreEffect closed() const noexcept { return closed_; }
    /// An ambiguous span ends planning, even if neither boundary was touched.
    [[nodiscard]] bool uncertain() const noexcept { return uncertain_; }

private:
    friend class Controller;
    MappingToken token_;
    ManagerSpan image_;
    FifoWindow range_;
    std::size_t next_{};
    CoreEffect opened_{}, closed_{};
    bool uncertain_{};
};

struct AlDlResult {
    OperationResult detail{};
    EscRegister target{}; ///< Current or last attempted core field.
    std::optional<std::uint32_t> lastCommand{};
    std::optional<LinkSnapshot> link{}; ///< Only on a successful snapshot.
    std::optional<std::uint16_t> control{}; ///< Only on a successful consume.
    CoreEffect controlRead{}, aliasWrite{}, codeWrite{}, statusWrite{};
};

/// The caller declares the verified IRQ pad and its electrical mode.
/// IsolatedClock requires push-pull capability and no interrupt input connected.
enum class IrqPin : std::uint8_t { Disabled, OpenDrainLow, PushPullLow, PushPullHigh, IsolatedClock };

namespace irq {
inline constexpr std::uint32_t software = 0x80000000u;
inline constexpr std::uint32_t ready = 0x40000000u;
inline constexpr std::uint32_t phyB = 0x08000000u;
inline constexpr std::uint32_t phyA = 0x04000000u;
inline constexpr std::uint32_t timer = 0x00080000u;
inline constexpr std::uint32_t power = 0x00020000u;
inline constexpr std::uint32_t etherCat = 1;
inline constexpr auto reflected = phyA | phyB | etherCat;
inline constexpr auto clearable = ready | timer | power | software;
inline constexpr auto sources = ready | timer | power | reflected;
} // namespace irq

struct IrqSnapshot {
    std::uint32_t config{}, enabled{}, status{}; ///< Raw IRQ_CFG, INT_EN, INT_STS in read order.
    /// Earlier observations on the INT_STS exchange only. Never use as an acknowledgement mask.
    std::optional<std::uint16_t> earlyAlEvents{};
    std::optional<std::uint8_t> earlyStatus{};
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    std::optional<BeckhoffEventSample> beckhoffEvents{}; ///< Three earlier bytes on the INT_STS read.
#endif

    [[nodiscard]] std::uint32_t pending() const noexcept {
        return enabled & status & (irq::sources | irq::software);
    }
    [[nodiscard]] bool intervalActive() const noexcept { return (config & 0x2000) != 0; }
    [[nodiscard]] bool internalIrq() const noexcept { return (config & 0x1000) != 0; }
    [[nodiscard]] std::uint32_t intervalUs() const noexcept { return (config >> 24) * 10; }
};

struct IrqResult {
    OperationResult detail{};
    std::optional<IrqSnapshot> snapshot{}; ///< Only on success. Registers can change between reads.
};

struct FreeRunInterval {
    std::uint32_t ticks{};
    bool wrapped{};
    [[nodiscard]] constexpr std::uint64_t nanoseconds() const noexcept {
        return std::uint64_t{ticks} * 40;
    }
};

class Controller;

struct FreeRunSample {
    std::uint32_t ticks{}, generation{};
    const Controller* owner{}; ///< Compare only within the lifetime of the binding.
    static constexpr std::uint64_t wrapNs = (std::uint64_t{1} << 32) * 40;

    /// Ordered samples fewer than 2^32 increments apart. Full turns are invisible.
    [[nodiscard]] std::optional<FreeRunInterval> elapsedSince(const FreeRunSample& earlier) const noexcept {
        if (!owner || owner != earlier.owner || generation != earlier.generation) return {};
        return FreeRunInterval{static_cast<std::uint32_t>(ticks - earlier.ticks), ticks < earlier.ticks};
    }
};

struct FreeRunResult {
    OperationResult detail{};
    std::optional<FreeRunSample> sample{};
};

/// Separate observations of GPT_CFG, GPT_CNT and INT_STS. Pending includes masked events.
struct TimerSnapshot {
    std::uint32_t generation{};
    std::uint16_t load{}, count{};
    bool enabled{}, pending{};
    static constexpr std::uint32_t tickUs = 100;
    static constexpr std::uint32_t wrapTicks = 65536;

    /// Decrements until underflow if left running. The current tick can be partial.
    [[nodiscard]] std::optional<std::uint32_t> ticksToWrap() const noexcept {
        if (!enabled) return {};
        return std::uint32_t{count} + 1;
    }
};

struct TimerResult {
    OperationResult detail{};
    std::optional<TimerSnapshot> snapshot{};
};

struct AlEvents {
    std::uint32_t mask{}, request{}; ///< Raw 0204 and 0220, sampled in order.
    std::uint32_t causes{}; ///< Implemented request bits, including masked events.
    [[nodiscard]] std::uint32_t pending() const noexcept { return causes & mask; }
};

struct EcatEvents {
    std::uint16_t mask{}, request{}; ///< Network side only, 0200 and 0210.
};

struct EventRegisterResult {
    OperationResult detail{};
    EscRegister target{};
    std::optional<std::uint32_t> lastCommand{};
    std::optional<AlEvents> al{};
    std::optional<EcatEvents> network{};
    CoreEffect maskWrite{};
    std::optional<std::uint32_t> readback{}; ///< Also available on a comparison mismatch.
};

using ActivationBytes = std::array<std::uint8_t, 8>;
struct ActivationChanges {
    ActivationBytes raw{}; ///< Valid only for captured managers.
    std::uint8_t changed{}; ///< Differences from the supplied baseline in bits 7,6,1,0.
    std::uint8_t captured{}, consumed{}, possible{}; ///< Manager bitmaps. Possible excludes completed.
};

enum class OwnerEvent : std::uint8_t { PowerLoss, ExternalReset, BusLoss };
enum class ResetScope : std::uint8_t { Chip, Digital, EtherCatCore, PhyA, PhyB, Network };
enum class StrapSampling : std::uint8_t { Unchanged, All, ExceptClock };

struct ResetResult {
    OperationResult detail{};
    ResetScope scope{};
    StrapSampling straps{}; ///< Expected for this request, not measured.
    std::uint8_t key{}; ///< Current PDI command byte, or zero outside the sequence.
    std::optional<std::uint32_t> lastCommand{}; ///< Last reliable CSR sample.
    std::optional<std::uint32_t> sample{}; ///< Current recovery register, if valid.
    std::optional<std::int64_t> checkAfterUs{}; ///< Earliest chip recovery read. 80 ms plus 1 us for clock rounding.
};

struct FifoAbortResult {
    OperationResult detail{};
    std::optional<FifoDirection> direction{};
    std::optional<std::uint32_t> lastCommand{};
};

/// Progress counts are diagnostic even when all requested bytes arrived.
struct FifoResult {
    OperationResult detail{};
    std::size_t address{}, length{}; ///< Original span, never a silicon cursor.
    std::optional<std::uint32_t> lastCommand{};
    std::size_t hostWords{}, hostBytes{}; ///< FIFO words (zero on direct SPI) and confirmed valid bytes.
    std::size_t coreBytes{}, possibleBytes{}; ///< Bounds on core progress in this span.
    CoreEffect opened{}, closed{}; ///< First and last manager bytes touched by this span.
    std::optional<ImageWindow> next{}; ///< Only after a successful managed span.
    bool handshakePossiblyConsumed{}; ///< First-byte notification may be gone, including earlier spans.
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    std::optional<BeckhoffEventSample> beckhoffEvents{}; ///< Earlier observation from the latest frame.
#endif

    /// Only a completed read makes the requested destination usable.
    [[nodiscard]] bool spanValid() const noexcept {
        return detail.operation == Operation::PramRead && detail.code == OperationCode::Success;
    }
    /// A single read covered the entire mapped image, without gaps.
    [[nodiscard]] bool imageValid() const noexcept {
        return spanValid() && opened == CoreEffect::Completed && closed == CoreEffect::Completed;
    }
};

/// Explicit opt-ins for a stack access. A mask never grants field ownership.
namespace spanEffect {
inline constexpr std::uint32_t alControl = 1, activation = 2, watchdog = 4,
    snapshot = 8, sync0 = 16, sync1 = 32, latch = 64, managerControl = 128,
    bufferStart = 256, bufferEnd = 512;
}

struct SpanOptions {
    std::uint32_t effects{};
    /// Use a token at the base, then the last successful fifo.next for continuation.
    std::variant<std::monostate, MappingToken, ImageWindow> window{};
    GpioRouting gpio{}; ///< Required for a whole GPO write.
    LatchInput latch{}; ///< Required for LATCH accesses.
};

struct SpanResult {
    OperationResult detail{};
    std::size_t completed{}; ///< Returned read bytes or confirmed target writes. Discard failed reads.
    std::size_t possible{}; ///< Upper bound on bytes accessed at the target.
    std::uint32_t possibleEffects{}, completedEffects{}; ///< Cumulative, including lost DATA.
    std::optional<std::uint32_t> lastCommand{};
    FifoResult fifo{}; ///< Full handoff and recovery detail for process RAM only.
};

#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
/// Switch the physical port with CS inactive. No bus cycles. A successful
/// callback leaves the requested endpoint selected in the same time domain.
struct EmulationPortSwitch {
    void* context{};
    OperationResult (*select)(void*, bool loaded, std::int64_t deadlineUs){};
};
struct EmulationSpiPorts {
    SpiPort boot{}, loaded{};
    SpiProfile bootProfile{}, loadedProfile{};
    EmulationPortSwitch change{};
    std::uint16_t csrTailUs{}; ///< Declared completion bound after the final 80h CSR launch.
};
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
struct EmulationParallelPorts {
    ParallelBinding* boot{};
    ParallelBinding* loaded{};
    std::uint16_t designRevision{};
    EmulationPortSwitch change{};
};
#endif
using EmulationPorts = std::variant<EmulationSpiPorts
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
                                  , EmulationParallelPorts
#endif
                                  >;
#endif

/// Bind one physical chip. Copies the declarations and port without calling it.
/// The caller owns serialization and keeps the context and callbacks alive.
/// Advance the generation on reset or loss of ownership. Never reuse a generation
/// while a controller, operation or result can still refer to its previous use.
class Controller final {
public:
    Controller(SpiPort port, SpiProfile profile, StartupBoard board) noexcept
        : port_(port), profile_(spiBindingProfile(profile)), board_(board) {
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
        if (board.emulationSelector) bindEmulation();
#endif
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
        if (profile.lanes != LaneFormat::Serial) profile_.lanes = LaneFormat::Invalid;
#endif
    }
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
    /// The caller initially selects boot and keeps both endpoint declarations alive.
    Controller(const EmulationPorts& ports, StartupBoard board) noexcept;
    Controller(const EmulationPorts&&, StartupBoard) = delete;
#endif
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    /// Select a dual or quad SPI format on a reset chip. No I/O.
    Controller(LanePort port, LaneFormat format, SpiProfile profile, StartupBoard board) noexcept;
    /// One EQIO or RSTQIO on a ready binding. Uncertain execution requires reset.
    [[nodiscard]] OperationResult setSqi(bool enable, std::int64_t deadlineUs) noexcept;
#endif
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    /// Compatible or direct mapped HBI with an explicit design revision and
    /// external EEPROM straps. Indexed mode reserves pair 1 and reads index 0 as
    /// the startup signature. Construction performs no I/O.
    Controller(ParallelBinding& bus, std::uint16_t designRevision, StartupBoard board) noexcept;
#endif
    Controller(const Controller&) = delete;
    Controller& operator=(const Controller&) = delete;
    Controller(Controller&&) = delete;
    Controller& operator=(Controller&&) = delete;

    /// Diagnostic snapshot. Recheck a ready generation with one observation, no CS.
    [[nodiscard]] AccessState state() noexcept;

    /// Close access without I/O. During a call, advance the port generation instead.
    /// Returns false on reentry. Does not retire a transfer or restore the bus.
    [[nodiscard]] bool invalidate() noexcept;

    /// Notify between operations. Advance generation even when busy, so the
    /// active operation detects the loss at its next observation.
    [[nodiscard]] bool notify(OwnerEvent event) noexcept;
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    /// Last known state on this binding. No bus observation.
    [[nodiscard]] SignalQualityState signalQualityState() const noexcept;
#endif
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    class Power;
#endif
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
    class Wake;
#endif
    class Reset;
    class FifoAbort;
    class FifoRead;
    class FifoWrite;
    class BufferTransfer;
    class EventRegisters;
    class EventPass;
    class Watchdogs;
    class DcRead;
#if defined(LAN925X_ENABLE_CLOCK_CONTROLS) && LAN925X_ENABLE_CLOCK_CONTROLS
    class ClockControls;
#endif
#if defined(LAN925X_ENABLE_SYNC_START) && LAN925X_ENABLE_SYNC_START
    class SyncStart;
#endif
    class SyncPulses;
    class PinFunctions;
    class LatchCapture;
    class EepromRead;
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
    class EepromEmulation;
#endif
#if defined(LAN925X_ENABLE_EEPROM_WRITE) && LAN925X_ENABLE_EEPROM_WRITE
    class EepromMaintenance;
#endif
    class Mii;
    class PhyPorts;
    class Diagnostics;
    class SpanAccess;
    /// Blocking forms. Supply destination for read or immutable source for write.
    [[nodiscard]] SpanResult readSpan(RamSpan span, std::int64_t deadlineUs, std::uint16_t polls,
                                      SpanOptions options = {}) noexcept;
    [[nodiscard]] SpanResult writeSpan(RamSpan span, std::int64_t deadlineUs, std::uint16_t polls,
                                       SpanOptions options = {}) noexcept;

    /// Read-only host check with external EEPROM, at most
    /// 2 * pollsPerPhase + 1 mapped exchanges, plus one PDI read for Beckhoff SPI.
    /// A match cannot open access.
    [[nodiscard]] ProbeResult probeHost(std::int64_t deadlineUs, std::uint16_t pollsPerPhase) noexcept;

    class Startup;
    /// Blocking equivalent of Startup::start followed by check while Pending.
    [[nodiscard]] CompatibilityResult startup(std::int64_t deadlineUs, StartupLimits limits) noexcept;

    class FieldRead;
    /// One passive field after startup. One system or direct exchange or at most polls + 3 for CSR.
    /// A successful sample that contradicts startup closes access and retains its value.
    [[nodiscard]] FieldResult readField(FieldSelector reg, std::int64_t deadlineUs,
                                        std::uint16_t polls, std::size_t index = 0) noexcept;

    /// Three reads. Recheck under the caller's deadline even when the pin is inactive.
    [[nodiscard]] IrqResult readIrq(std::int64_t deadlineUs) noexcept;
    /// One complete pin setting. Restart clears the counter and begins a new interval.
    [[nodiscard]] OperationResult configureIrq(IrqPin pin, bool outputEnabled, std::uint8_t interval10Us,
                                               bool restart, std::int64_t deadlineUs) noexcept;
    /// Replace the ordinary source enables, preserving the software bit. Two exchanges.
    [[nodiscard]] OperationResult setIrqSources(std::uint32_t mask, std::int64_t deadlineUs) noexcept;
    /// Enable generates one rising edge. Busy if already enabled. Disable before another edge.
    [[nodiscard]] OperationResult setSoftwareIrq(bool enable, std::int64_t deadlineUs) noexcept;
    /// One W1C write. For PME first check PMT_CTRL, returning Busy for any unmasked source.
    [[nodiscard]] OperationResult clearIrq(std::uint32_t mask, std::int64_t deadlineUs) noexcept;
    class IrqClockTest;

    /// One DWORD. Every value is legal, including all ones.
    [[nodiscard]] FreeRunResult readFreeRun(std::int64_t deadlineUs) noexcept;
    /// Three reads. Acknowledge only the timer with clearIrq(irq::timer, deadlineUs).
    [[nodiscard]] TimerResult readTimer(std::int64_t deadlineUs) noexcept;
    /// Read then write. Replace the live count and preserve the run state. Range 0..65535.
    [[nodiscard]] OperationResult loadTimer(std::uint32_t ticks, std::int64_t deadlineUs) noexcept;
    /// Read then enable with the current preload. Busy without writing if already running.
    [[nodiscard]] OperationResult enableTimer(std::int64_t deadlineUs) noexcept;
    /// One write. Disable and set preload to 65535 even if already stopped.
    [[nodiscard]] OperationResult stopTimer(std::int64_t deadlineUs) noexcept;

    class AlDl;
    /// Five passive reads. Each command takes at most polls + 3 exchanges.
    [[nodiscard]] AlDlResult readLink(std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    /// One read can release AL Control even if the reply is lost. An 8-bit direct
    /// host bus reads the low byte alone and reports the reserved bits 15:8 as zero.
    [[nodiscard]] AlDlResult consumeAlControl(std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    /// One word write. The network owns alias enable.
    [[nodiscard]] AlDlResult writeStationAlias(std::uint32_t alias, std::int64_t deadlineUs,
                                               std::uint16_t polls) noexcept;
    /// Check device emulation, write code, then status. The caller chooses both.
    [[nodiscard]] AlDlResult writeAlStatus(std::uint32_t status, std::uint32_t code,
                                           std::int64_t deadlineUs, std::uint16_t polls) noexcept;

    class Mappings;
    /// Read +0 through +5 only. Four indirect reads.
    [[nodiscard]] MappingResult readManager(std::size_t index, std::int64_t deadlineUs,
                                            std::uint16_t polls) noexcept;
    /// Read +6 once, acknowledging this manager even if DATA is lost.
    [[nodiscard]] MappingResult consumeActivation(std::size_t index, std::int64_t deadlineUs,
                                                  std::uint16_t polls) noexcept;
    /// Read +7 then write +7 once. Acknowledge the caller's captured repeat level.
    [[nodiscard]] MappingResult controlManager(std::size_t index, SmAction action,
                                               std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    /// Eight passive fields. Check bits separately from enabled and direction.
    [[nodiscard]] MappingResult readFmmu(std::size_t index, std::int64_t deadlineUs,
                                         std::uint16_t polls) noexcept;

    /// Call after the stack checks the configuration. No CS or remap detection.
    [[nodiscard]] std::optional<MappingToken> bindMapping(ManagerSpan span) noexcept;
    [[nodiscard]] bool mappingValid(const MappingToken& token, ManagerSpan expected) noexcept;
    /// Revoke all copies on activation change, AL transition, remap or reset.
    void revokeMappings() noexcept { ++mappingEpoch_; }

    /// Zero exchanges and at most one observation. Project a core outcome, never perform it.
    /// A first-byte span starts afresh. Otherwise advance without overlap, allowing gaps.
    [[nodiscard]] std::optional<ImageWindow> planSpan(ImageWindow window, RamSpan span,
        CoreEffect outcome = CoreEffect::Completed) noexcept;
    [[nodiscard]] std::optional<ImageWindow> planImage(ImageWindow window, RamBuffer storage,
        CoreEffect outcome = CoreEffect::Completed) noexcept;
    /// Independent scratch spans have no first or last byte handshake.
    [[nodiscard]] bool planScratch(ScratchWindow window, RamSpan span) noexcept;

    class UserRam;
    /// One naturally aligned 1, 2 or 4 byte access at byte index 0..127 after startup.
    /// Initial contents are undefined. At most polls + 3 exchanges per command.
    [[nodiscard]] FieldResult readUserRam(std::size_t index, std::size_t width,
                                          std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    /// Omit mask to replace the whole value. Bits outside the mask must be zero.
    /// A partial mask requires two commands. Exclude network writers throughout.
    [[nodiscard]] FieldResult writeUserRam(std::size_t index, std::size_t width, std::uint32_t value,
                                           std::int64_t deadlineUs, std::uint16_t polls,
                                           std::optional<std::uint32_t> mask = {}) noexcept;

private:
    friend struct ControllerTest;
    class Session;
    class PramEngine;
    class FifoTransfer;
    // Shared by actions within one event pass, wake or power operation. Each action still
    // reports its own OperationResult and owns its own session.
    struct WireBudget {
        std::int64_t startUs{};
        std::uint32_t sent{};
        std::uint32_t elapsedHoldUs{};
    };

    friend class detail::SpiSystem;
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    // Copy callbacks once. The SPI adapter holds the capacity and the
    // declaration checks below retain only the result for SQI entry.
    void* laneContext_{};
    decltype(LanePort::observe) laneObserve_{};
    decltype(LanePort::exchange) laneExchange_{};
    void restoreSpi() noexcept;
    static SpiTransfer exchangeLanes(void*, const std::uint8_t*, std::uint8_t*,
                                     std::size_t, std::int64_t) noexcept;
#endif
    SpiPort port_;
    SpiProfile profile_;
    static SpiProfile spiBindingProfile(SpiProfile profile) noexcept {
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS && \
    (!defined(LAN925X_ENABLE_DIRECT_SPI) || !LAN925X_ENABLE_DIRECT_SPI)
        // The direct register map is compiled for HBI. A SPI binding
        // can only use it when the SPI transport is also compiled.
        if (profile.pdi == SpiPdi::Direct) profile.pdi = SpiPdi{};
#endif
        return profile;
    }
    StartupBoard board_;
    bool usesEmulation() const noexcept {
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
        return board_.emulationSelector.has_value();
#else
        return false;
#endif
    }
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
    void bindEmulation() noexcept;
    void selectEmulationPort(bool loaded) noexcept;
    const EmulationPorts* emulationPorts_{};
    bool emulationBound_{};
    bool emulationLoaded_{};
    bool emulationPortUncertain_{};
    bool emulationReloaded_{}; // The loaded endpoint served a reload not yet counted.
    std::uint32_t emulationPortGeneration_{};
    std::optional<std::uint32_t> emulationGeneration_{};
#endif
    std::uint32_t maxPollFrames() const noexcept;
    // Validate a group with byte fields before any preceding word or host access.
    bool supportsCoreBytes() const noexcept {
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
        if (const auto* bus = parallelBinding()) return !bus->direct() || bus->supportsCore(0, 1);
#endif
        return true;
    }
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    static SpiObservation observeParallel(void* context) noexcept;
    ParallelBinding* parallelBinding() const noexcept;
#endif
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    LaneFormat spiFormat_{};
    bool sqiAllowed_{};
    std::uint32_t sqiGeneration_{}; // Valid in SQI or after a possible mode change.
#endif
    SpiObservation last_{};
    AccessState state_{AccessState::Closed};
    bool busy_{};
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    bool modeUncertain_{};
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    bool directPending_{}; // Re-establish the write gap after recovery, even before discovery.
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    // A possible SETCFG locks this generation until both checks succeed.
    std::optional<std::uint32_t> configGeneration_{};
    bool configConfirmed_{};
#endif
#endif
    std::optional<std::uint32_t> revokedGeneration_{};
    std::uint64_t mappingEpoch_{};
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
    std::array<std::uint64_t,2> wakeEpoch_{};
#endif
    std::uint64_t startupEpoch_{}; ///< A new startup also ends any paused event pass.
    bool deviceEmulation_{true}; // Valid only in Ready, refreshed by startup.
    std::optional<FifoDirection> abortable_{};
    OpenConditions fifoOpen_{};
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    enum class PowerHold { None, Sleep, Core, ResetRequired };
    PowerHold powerHold_{};
#endif
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    SignalQualityState signal_{};
    void resetSignalQuality(std::uint8_t mask) noexcept;
#endif
};

/// One explicit recovery attempt on the unresolved direction of this binding.
/// Restore the bus first. Success still requires a new startup and resolution
/// of any buffer or write effects. At most one exchange per call.
class Controller::FifoAbort final {
public:
    explicit FifoAbort(Controller& owner) noexcept : owner_(owner) {}
    ~FifoAbort();
    FifoAbort(const FifoAbort&) = delete;
    FifoAbort& operator=(const FifoAbort&) = delete;
    [[nodiscard]] FifoAbortResult start(std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] FifoAbortResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    FifoAbortResult result_{};
    std::uint16_t left_{};
    bool running_{};
    FifoAbortResult publish() noexcept;
};

// Shared stepping and storage. The named operations select direction.
class Controller::FifoTransfer {
public:
    FifoTransfer(const FifoTransfer&) = delete;
    FifoTransfer& operator=(const FifoTransfer&) = delete;
    [[nodiscard]] FifoResult startScratch(ScratchWindow window, RamSpan span,
                                           std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] FifoResult startSpan(ImageWindow window, RamSpan span,
                                        std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] FifoResult startImage(ImageWindow window, RamBuffer storage,
                                         std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] FifoResult check() noexcept;

protected:
    ~FifoTransfer();

private:
    friend class FifoRead;
    friend class FifoWrite;
    friend class BufferTransfer;
    FifoTransfer(Controller& owner, Operation operation) noexcept
        : owner_(owner), operation_(operation) {}
    Controller& owner_;
    Operation operation_;
    alignas(std::max_align_t) std::byte storage_[1024];
    PramEngine* engine_{};
    bool running_{};
    FifoResult start(std::variant<ScratchWindow, ImageWindow> window, RamSpan span,
                     std::int64_t deadlineUs, std::uint16_t polls, WireBudget* budget = nullptr) noexcept;
    FifoResult publish(FifoResult result) noexcept;
};

/// A direct SPI binding uses one FASTREAD per step, at most one per payload byte.
/// On compatibility SPI use the FIFO. Keep destination exclusive until termination.
/// Discard all bytes on error or abandonment. A launch alone may acknowledge
/// a manager notification (opened != None), even without a single host byte.
/// For live continuation use only the last successful read's next window.
/// Offline projections cannot establish that an earlier access occurred.
/// Start takes up to three exchanges, check up to two. With W padded DWORDs
/// and N polls per wait the total is at most 3 + W + (W + 1) * N.
class Controller::FifoRead final : public FifoTransfer {
public:
    explicit FifoRead(Controller& owner) noexcept : FifoTransfer(owner, Operation::PramRead) {}
};

/// A direct SPI binding uses one WRITE per step, at most one per payload byte.
/// On compatibility SPI use the FIFO. Keep the source alive and immutable through
/// the last check. Use only a successful result's next window to continue.
/// Even a lost burst can reach the ESC. Never replay on failure or abandonment.
/// Start takes up to three exchanges, check up to two. With W padded DWORDs
/// and N polls per wait the total is at most 3 + W + (W + 1) * N.
class Controller::FifoWrite final : public FifoTransfer {
public:
    explicit FifoWrite(Controller& owner) noexcept : FifoTransfer(owner, Operation::PramWrite) {}
};

/// One mapped manager. Check readManager() or direct SmStatus and supply permission
/// for each span. No implicit status read, repeat acknowledgement or retry.
/// Same lifetime and exchange bounds per start/check as FifoRead and FifoWrite.
class Controller::BufferTransfer final {
public:
    BufferTransfer(Controller& owner, MappingToken token, ManagerSpan expected,
                   FifoWindow range = FifoWindow::Lower) noexcept
        : window_(token, expected, range),
          fifo_(owner, expected.direction == SmDirection::PdiRead ?
                       Operation::PramRead : Operation::PramWrite) {}
    /// Begin at the base, continue forward or explicitly restart at the base.
    [[nodiscard]] FifoResult startMailbox(RamSpan span, bool permitted,
                                          std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    /// One entire buffered image, with no access to the other two copies.
    [[nodiscard]] FifoResult startProcessImage(RamBuffer storage, bool permitted,
                                               std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] FifoResult check() noexcept;

private:
    friend class EventPass;
    ImageWindow window_;
    FifoTransfer fifo_;
    bool stopped_{};
    FifoResult start(SmMode mode, RamSpan span, bool permitted,
                     std::int64_t deadlineUs, std::uint16_t polls, WireBudget* budget = nullptr) noexcept;
    FifoResult publish(FifoResult result) noexcept;
};

/// Keep the controller and bus exclusive across Pending. A start or check
/// takes at most three exchanges. Abandonment leaves access uncertain.
class Controller::Mappings final {
public:
    explicit Mappings(Controller& owner) noexcept : owner_(owner) {}
    ~Mappings();
    Mappings(const Mappings&) = delete;
    Mappings& operator=(const Mappings&) = delete;

    [[nodiscard]] MappingResult startManager(std::size_t index, std::int64_t deadlineUs,
                                             std::uint16_t polls) noexcept;
    [[nodiscard]] MappingResult startActivation(std::size_t index, std::int64_t deadlineUs,
                                                std::uint16_t polls) noexcept;
    [[nodiscard]] MappingResult startControl(std::size_t index, SmAction action,
                                             std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] MappingResult startFmmu(std::size_t index, std::int64_t deadlineUs,
                                          std::uint16_t polls) noexcept;
    [[nodiscard]] MappingResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    MappingResult result_{};
    std::uint32_t samples_[8]{};
    std::uint16_t polls_{};
    unsigned step_{};
    SmAction action_{};
    bool running_{};
    friend class EventPass;
    unsigned laterManagers_{};
    MappingResult start(Operation op, std::size_t index, std::int64_t deadlineUs,
                        std::uint16_t polls, SmAction action = {}, unsigned laterManagers = 0,
                        WireBudget* budget = nullptr) noexcept;
};

/// One exclusive operation. Keep ownership across Pending and retain the
/// last result on abandonment. At most three exchanges per start or check.
class Controller::AlDl final {
public:
    explicit AlDl(Controller& owner) noexcept : owner_(owner) {}
    ~AlDl();
    AlDl(const AlDl&) = delete;
    AlDl& operator=(const AlDl&) = delete;

    [[nodiscard]] AlDlResult startLink(std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] AlDlResult startConsume(std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] AlDlResult startAlias(std::uint32_t alias, std::int64_t deadlineUs,
                                       std::uint16_t polls) noexcept;
    [[nodiscard]] AlDlResult startStatus(std::uint32_t status, std::uint32_t code,
                                        std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] AlDlResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    AlDlResult result_{};
    LinkSnapshot link_{};
    std::uint16_t polls_{}, value_{}, code_{};
    unsigned index_{};
    bool running_{};
    friend class EventPass;
    AlDlResult start(Operation op, std::int64_t deadlineUs, std::uint16_t polls,
                     std::uint32_t value = 0, std::uint32_t code = 0, WireBudget* budget = nullptr) noexcept;
    void observe(std::uint32_t value) noexcept;
};

/// One deadline, at most three exchanges per call. Allow polls + 3 per CSR.
/// GPIO uses three CSRs. LEDs use at most two CSRs and three host words.
/// Exclude other writers through the last check, including the network.
class Controller::PinFunctions final {
public:
    explicit PinFunctions(Controller& owner) noexcept : owner_(owner) {}
    ~PinFunctions();
    PinFunctions(const PinFunctions&) = delete;
    PinFunctions& operator=(const PinFunctions&) = delete;
    [[nodiscard]] PinResult startGpio(GpioRouting route, std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    /// Merge bits in place. The read and write are not atomic against ECAT.
    [[nodiscard]] PinResult startGpo(GpioRouting route, std::uint32_t mask, std::uint32_t bits,
                                     std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] PinResult startLed(LedRouting route, Indicator led, std::int64_t deadlineUs,
                                     std::uint16_t polls) noexcept;
    /// Codes 0..15. An empty code returns control to the automatic indication.
    [[nodiscard]] PinResult startOverride(LedRouting route, Indicator led, std::optional<unsigned> code,
                                          std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] PinResult startDisable(LedRouting route, bool disable, std::int64_t deadlineUs,
                                        std::uint16_t polls) noexcept;
    [[nodiscard]] PinResult startPolarity(LedRouting route, std::uint32_t mask, std::uint32_t activeHigh,
                                         std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] PinResult check() noexcept;

private:
    struct Request {
        Operation op;
        GpioRouting gpio{};
        LedRouting leds{};
        Indicator led{};
        std::uint32_t mask{}, bits{};
    };
    PinResult start(Request request, std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    OperationResult hostRead(SystemRegister reg, unsigned reads, unsigned writes) noexcept;
    void observe(EscRegister reg, std::uint32_t value) noexcept;
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    Request request_{};
    PinResult result_{};
    GpioSnapshot gpio_{};
    LedSnapshot led_{};
    std::uint32_t hostWord_{};
    std::uint16_t polls_{};
    unsigned step_{};
    bool running_{};
};

#if defined(LAN925X_ENABLE_CLOCK_CONTROLS) && LAN925X_ENABLE_CLOCK_CONTROLS
/// LAN9253/54 only. The caller coordinates exclusive access with the network.
/// One CSR, two for offset. Allow polls + 3 exchanges per CSR, three per call.
class Controller::ClockControls final {
public:
    explicit ClockControls(Controller& owner) noexcept : owner_(owner) {}
    ~ClockControls();
    ClockControls(const ClockControls&) = delete;
    ClockControls& operator=(const ClockControls&) = delete;
    [[nodiscard]] ClockWriteResult start(ClockSetting setting, std::uint64_t value,
        bool networkLeavesToHost, std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] ClockWriteResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    ClockWriteResult result_{};
    std::uint64_t value_{};
    std::uint16_t address_{}, polls_{};
    unsigned width_{};
    bool upper_{}, running_{};
};
#endif

#if defined(LAN925X_ENABLE_SYNC_START) && LAN925X_ENABLE_SYNC_START
/// Bench-unverified. Hold 0980[0] and 0981[4,3,0] clear with the peer.
/// Fourteen CSRs. Allow polls + 3 exchanges per CSR, three per call.
class Controller::SyncStart final {
public:
    explicit SyncStart(Controller& owner) noexcept : owner_(owner) {}
    ~SyncStart();
    SyncStart(const SyncStart&) = delete;
    SyncStart& operator=(const SyncStart&) = delete;
    [[nodiscard]] ClockWriteResult start(std::uint64_t ns, bool networkLeavesToHost,
        std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] ClockWriteResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    ClockWriteResult result_{};
    std::uint64_t ns_{};
    std::uint16_t polls_{};
    unsigned step_{};
    bool running_{};
};
#endif

/// Keep exclusive access and stable assignment through the final check.
/// One deadline, at most three exchanges per call, polls + 3 per CSR.
/// Snapshot takes seven CSRs, next and acknowledge three, writes two.
/// On a direct host bus next takes four core reads.
/// Snapshot and acknowledge add one PMT_CTRL read on LAN9253/54.
class Controller::SyncPulses final {
public:
    explicit SyncPulses(Controller& owner) noexcept : owner_(owner) {}
    ~SyncPulses();
    SyncPulses(const SyncPulses&) = delete;
    SyncPulses& operator=(const SyncPulses&) = delete;
    [[nodiscard]] SyncResult startSnapshot(std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] SyncResult startNext(SyncChannel channel, std::int64_t deadlineUs,
                                       std::uint16_t polls) noexcept;
    [[nodiscard]] SyncResult startAcknowledge(SyncChannel channel, std::int64_t deadlineUs,
                                              std::uint16_t polls) noexcept;
    [[nodiscard]] SyncResult startCycle(SyncChannel channel, std::uint32_t ns,
                                        std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    /// Set active only after start time is prepared. Debug can emit immediately.
    [[nodiscard]] SyncResult startActivation(std::uint32_t bits, std::int64_t deadlineUs,
                                             std::uint16_t polls) noexcept;
    [[nodiscard]] SyncResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    SyncResult result_{};
    SyncSnapshot sample_{};
    std::uint32_t value_{}, high_{};
    std::uint16_t polls_{};
    unsigned step_{}, pme_{};
    bool running_{}, readPower_{}, split_{};
    SyncResult start(Operation op, std::optional<SyncChannel> channel, std::uint32_t value,
                     std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    void observe(EscRegister reg, unsigned index, std::uint32_t word) noexcept;
};

/// Hold exclusive PDI access and stable assignment through the final check.
/// At most three exchanges per call. Allow polls + 3 per CSR, plus one
/// PMT_CTRL read on LAN9253/54. Configure uses three CSRs, status four,
/// consume six. An edge can arrive between status and the low-byte read.
class Controller::LatchCapture final {
public:
    explicit LatchCapture(Controller& owner) noexcept : owner_(owner) {}
    ~LatchCapture();
    LatchCapture(const LatchCapture&) = delete;
    LatchCapture& operator=(const LatchCapture&) = delete;
    [[nodiscard]] LatchResult startConfigure(LatchInput input, LatchModes modes,
                                             std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] LatchResult startStatus(LatchInput input, std::int64_t deadlineUs,
                                          std::uint16_t polls) noexcept;
    [[nodiscard]] LatchResult startConsume(LatchInput input, LatchEdge edge,
                                           std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] LatchResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    LatchResult result_{};
    LatchStatus status_{};
    std::uint32_t low_{};
    std::uint16_t polls_{};
    unsigned step_{}, pme_{};
    bool running_{}, readPower_{};
    LatchResult start(Operation op, LatchInput input, LatchModes modes, std::optional<LatchEdge> edge,
                      std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    void observe(EscRegister reg, std::uint32_t word) noexcept;
};

/// One passive pass. No MI claim or event acknowledgement. May reload the
/// PDI watchdog. At most two exchanges per call, 2 + 32*(csrPolls+3) total.
class Controller::Diagnostics final {
public:
    explicit Diagnostics(Controller& owner) noexcept : owner_(owner) {}
    ~Diagnostics();
    Diagnostics(const Diagnostics&) = delete;
    Diagnostics& operator=(const Diagnostics&) = delete;
    [[nodiscard]] DiagnosticResult startSnapshot(std::int64_t deadlineUs, std::uint16_t csrPolls) noexcept;
    [[nodiscard]] DiagnosticResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    DiagnosticResult result_{};
    std::uint16_t polls_{};
    unsigned remaining_{};
    bool running_{};
};

/// Sequential ESC counters and optional MI scan results. No management claim.
class Controller::PhyPorts final {
public:
    explicit PhyPorts(Controller& owner) noexcept : owner_(owner) {}
    ~PhyPorts();
    PhyPorts(const PhyPorts&) = delete;
    PhyPorts& operator=(const PhyPorts&) = delete;
    [[nodiscard]] PhyPortResult startSnapshot(std::int64_t deadlineUs, std::uint16_t csrPolls) noexcept;
    [[nodiscard]] PhyPortResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    PhyPortResult result_{};
    PhyPortSnapshot sample_{};
    std::uint16_t polls_{};
    unsigned index_{};
    bool running_{};
};

/// One managed PHY register by number, never a scan. Keep the network
/// assignment stable through release. Allow at least two MI status polls
/// per command. Each start or check uses at most three SPI exchanges.
class Controller::Mii final {
public:
    /// Omit external unless a compatible third-port PHY is fitted.
    explicit Mii(Controller& owner, std::optional<ExternalPhy> external = {}) noexcept
        : owner_(owner), external_(external) {}
    ~Mii();
    Mii(const Mii&) = delete;
    Mii& operator=(const Mii&) = delete;
    [[nodiscard]] MiiResult startRead(MiiPhy phy, std::uint32_t number, std::int64_t deadlineUs,
                                      std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
    /// Explicitly allow a latched status or interrupt read.
    [[nodiscard]] MiiResult startConsume(MiiPhy phy, std::uint32_t number, std::int64_t deadlineUs,
                                         std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
    /// Read and merge selected bits under one claim. No automatic replay.
    [[nodiscard]] MiiResult startWrite(MiiPhy phy, std::uint32_t number, std::uint32_t mask,
                                       std::uint32_t value, std::int64_t deadlineUs,
                                       std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
    [[nodiscard]] MiiResult startConsumeLink(MiiPhy phy, std::int64_t deadlineUs,
                                              std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
    [[nodiscard]] MiiResult startConsumeExpansion(MiiPhy phy, std::int64_t deadlineUs,
                                                   std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
    [[nodiscard]] MiiResult startConsumeInterrupts(MiiPhy phy, std::int64_t deadlineUs,
                                                    std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
    [[nodiscard]] MiiResult startInterruptMask(MiiPhy phy, std::uint32_t mask, std::uint32_t value,
                                               std::int64_t deadlineUs, std::uint16_t miPolls,
                                               std::uint16_t csrPolls) noexcept;
    /// Requires a quiescent bank. Refuse observed peer latches. A racing
    /// event on ANY port can still be lost to the single byte write.
    [[nodiscard]] MiiResult startClearPortErrors(std::uint32_t port, std::int64_t deadlineUs,
                                                 std::uint16_t csrPolls) noexcept;
    /// Explicitly acknowledge all observed ports together through 0518.
    [[nodiscard]] MiiResult startClearPortBank(std::int64_t deadlineUs, std::uint16_t csrPolls) noexcept;
#if defined(LAN925X_ENABLE_PHY_ID_WRITE) && LAN925X_ENABLE_PHY_ID_WRITE
    /// Replace one full integrated PHY identifier word (2 or 3). No pair atomicity.
    [[nodiscard]] MiiResult startWriteIdentity(MiiPhy phy, std::uint32_t number, std::uint32_t value,
                                               std::int64_t deadlineUs, std::uint16_t miPolls,
                                               std::uint16_t csrPolls) noexcept;
#endif
#if defined(LAN925X_ENABLE_PHY_ALTINT) && LAN925X_ENABLE_PHY_ALTINT
    [[nodiscard]] MiiResult startAlternateInterrupts(MiiPhy phy, bool enable, std::int64_t deadlineUs,
                                                     std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
    /// Bench-unverified. Remove the selected sources first.
    [[nodiscard]] MiiResult startInterruptRecheck(MiiPhy phy, std::uint32_t flags, std::int64_t deadlineUs,
                                                  std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
#endif
#if defined(LAN925X_ENABLE_PHY_MMD) && LAN925X_ENABLE_PHY_MMD
    /// Presence, vendor status or EEE observations. Never clears a counter.
    [[nodiscard]] MiiResult startMmdRead(MiiPhy phy, MmdSelector selector, std::int64_t deadlineUs,
                                         std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
    /// Explicit read and clear of LAN9253/54 PCS 22.
    [[nodiscard]] MiiResult startConsumeWakeErrors(MiiPhy phy, std::int64_t deadlineUs,
                                                   std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
    [[nodiscard]] MiiResult startEdpdRead(MiiPhy phy, std::int64_t deadlineUs,
                                          std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
    /// Update NLP and crossover fields only. Does not enter power down.
    [[nodiscard]] MiiResult startEdpdUpdate(MiiPhy phy, std::uint32_t mask, std::uint32_t value,
                                            std::int64_t deadlineUs, std::uint16_t miPolls,
                                            std::uint16_t csrPolls) noexcept;
#if defined(LAN925X_ENABLE_PHY_EEE_WRITE) && LAN925X_ENABLE_PHY_EEE_WRITE
    [[nodiscard]] MiiResult startEeeEnable(MiiPhy phy, bool enable, std::int64_t deadlineUs,
                                           std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
    /// Setting the advertisement requires live PHY register 16 bit 2.
    [[nodiscard]] MiiResult startEeeAdvertisement(MiiPhy phy, bool advertise, std::int64_t deadlineUs,
                                                  std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
#endif
#endif
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    /// One isolated PHY. Keep the link partner and wiring under caller control.
    [[nodiscard]] MiiResult startMaintenance(PhyMaintenanceRequest request, std::int64_t deadlineUs,
                                              std::uint16_t phyPolls, std::uint16_t miPolls,
                                              std::uint16_t csrPolls) noexcept;
#endif
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    /// Integrated PHY only. Power-up resets the transceiver and retains its registers.
    [[nodiscard]] MiiResult startPhyPowerDown(MiiPhy phy, bool down, std::int64_t deadlineUs,
                                              std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
#endif
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    /// Both integrated PHYs. Declare the confirmed direct PHY_TSTWRITE register explicitly.
    [[nodiscard]] MiiResult startSignalQualityPreparation(
        std::optional<std::uint32_t> testWriteRegister, const SignalQualitySettings& settings,
        std::int64_t deadlineUs, std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
    /// Latch one prepared PHY and restart its worst-value interval.
    [[nodiscard]] MiiResult startSignalQualityCapture(MiiPhy phy, std::int64_t deadlineUs,
                                                      std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
    /// Read the last successful capture without triggering another one.
    [[nodiscard]] MiiResult startSignalQualityRead(MiiPhy phy, std::int64_t deadlineUs,
                                                   std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
#endif
    [[nodiscard]] MiiResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    std::optional<ExternalPhy> external_{};
    MiiResult result_{};
    std::uint16_t limit_{}, csrPolls_{}, mask_{}, value_{}, word_{}, savedData_{};
    std::uint8_t savedPhy_{}, savedRegister_{};
    unsigned step_{};
    bool running_{};
    OperationCode outcome_{};
    MiiResult start(Operation op, MiiPhy phy, std::uint32_t number, std::uint32_t mask,
                    std::uint32_t value, std::int64_t deadlineUs,
                    std::uint16_t miPolls, std::uint16_t csrPolls, MmdSelector selector = {}) noexcept;
#if defined(LAN925X_ENABLE_PHY_MMD) && LAN925X_ENABLE_PHY_MMD
    bool validExtended(Operation op, MmdSelector selector, std::uint32_t mask, std::uint32_t value) const noexcept;
    OperationCode observeExtended(std::uint16_t data) noexcept;
#endif
#if (defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE) || \
    (defined(LAN925X_ENABLE_PHY_MMD) && LAN925X_ENABLE_PHY_MMD) || \
    (defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY)
    void selectMmd(MmdPhase phase) noexcept;
    OperationCode observeMmd(std::uint16_t data) noexcept;
    MmdPhase phase_{};
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
    friend class Controller::Wake;
    WireBudget* wakeBudget_{};
    unsigned laterReads_{}, laterWrites_{}, hostReads_{}, hostWrites_{};
#endif
#endif
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    std::uint8_t testWrite_{};
    std::uint16_t enabled_{};
    std::array<std::uint16_t,7> thresholds_{};
    unsigned signalReads_{}, signalWrites_{};
    std::array<std::uint16_t,5> signalWords_{};
    void selectSignal(unsigned field) noexcept;
    void signalEffect(CoreEffect progress) noexcept;
    void selectSignalRead(unsigned field) noexcept;
    void publishSignalRead() noexcept;
#endif
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    PhyMaintenanceRequest maintenance_{};
    std::uint16_t phyLimit_{}, sample_{};
    detail::PhyStep phyStep_{};
    void selectMaintenance(detail::PhyStep step) noexcept;
    void maintenanceEffect(CoreEffect progress) noexcept;
    OperationCode observeMaintenance(std::uint16_t data) noexcept;
    OperationResult hardwareDefaults(bool write, unsigned reads, unsigned writes) noexcept;
    void publishMaintenance() noexcept;
#endif
    void commandEffect(bool write, CoreEffect progress) noexcept;
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    friend class Controller::Power;
    WireBudget* powerBudget_{};
    OperationCode preparePhyPower(std::uint16_t control) noexcept;
#endif
    void observe(std::uint16_t value) noexcept;
#if defined(LAN925X_ENABLE_PHY_ALTINT) && LAN925X_ENABLE_PHY_ALTINT
    bool prepareAlternate(std::uint16_t mode) noexcept;
#endif
};

#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
namespace wake {
inline constexpr std::uint32_t broadcast = 1, magic = 2, filter = 4, address = 8,
                               energy = 16, linkDown = 32, linkUp = 64;
}

struct WakeFilter {
    std::uint32_t bank{}, offset{}, length{}; ///< Bank zero. Sample begins at offset, length 1..128.
    std::array<std::uint8_t,128> sample{};
    std::array<std::uint8_t,16> mask{}; ///< Low bit of byte zero selects sample[0].
    bool matchAddress{}, anyMulticast{}, broadcast{};
};

enum class WakePin : std::uint8_t { Undeclared, Irq, ErrLed, WaitAck, Sync0Latch0, Sync1Latch1 };
struct WakeRouting {
    WakePin pin{};
    PinPackage package{};
    std::optional<std::uint8_t> occupied{}; ///< Other board/EEPROM functions, bits 0..3 in PME selector order.
    bool pushPull{}, activeHigh{}, pulse50ms{}; ///< PME only. IRQ uses configureIrq.
};

struct WakeRequest {
    MiiPhy phy{MiiPhy::External};
    std::uint32_t sources{}; ///< Replaces PHY interrupt enables. Zero disarms.
    WakeRouting route{};
    std::array<std::uint8_t,6> mac{}; ///< Destination in frame order.
    WakeFilter filter{};
};

struct WakeResult {
    OperationResult detail{};
    MiiPhy phy{MiiPhy::External};
    std::optional<MiiResult> access{}; ///< Latest claim, including any unresolved selector or command.
    std::optional<std::uint32_t> power{};
    std::optional<std::uint16_t> mode{}, mask{}, control{}, filter{}, interrupts{};
    CoreEffect disable{}, powerWrite{}, consumed{};
    unsigned completed{}; ///< Finished steps, including PMT accesses.
};

/// Use the same workspace to acknowledge a successful observation once.
class Controller::Wake final {
public:
    explicit Wake(Controller& owner) noexcept : owner_(owner), mi_(owner) {}
    ~Wake();
    Wake(const Wake&) = delete;
    Wake& operator=(const Wake&) = delete;
    [[nodiscard]] WakeResult startArm(const WakeRequest&, std::int64_t deadlineUs,
                                      std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
    /// Saves primary PHY 29 (read to clear). Leaves WoL reasons and PMT status intact.
    [[nodiscard]] WakeResult startObserve(MiiPhy phy, std::int64_t deadlineUs,
                                          std::uint16_t miPolls, std::uint16_t csrPolls) noexcept;
    [[nodiscard]] WakeResult startAcknowledge(std::int64_t deadlineUs, std::uint16_t miPolls,
                                              std::uint16_t csrPolls) noexcept;
    [[nodiscard]] WakeResult check() noexcept;
private:
    enum class Kind { Power, Disable, Commit, Verify, Mode, Energy, Mask, SetMask, Consume, Read, Write };
    struct Step { Kind kind; std::uint16_t index, value; };
    Controller& owner_;
    Mii mi_;
    WireBudget budget_{};
    std::array<Step,28> plan_{};
    unsigned count_{};
    WakeResult result_{};
    std::int64_t deadline_{};
    std::uint16_t polls_{}, csr_{};
    std::uint32_t attempts_{}, sent_{}, received_{}, route_{}, expected_{};
    std::uint64_t epoch_{}, startup_{};
    bool running_{}, active_{}, saved_{}, changed_{}, enable_{};
    void add(Kind, unsigned index = 0, unsigned value = 0) noexcept;
    WakeResult start(Operation, MiiPhy, std::int64_t, std::uint16_t, std::uint16_t) noexcept;
    void reserve(unsigned first) noexcept;
    OperationResult host(Kind) noexcept;
    OperationResult access(Step) noexcept;
};
#endif

#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
enum class PowerMode : std::uint8_t { D0, D1, D2, D3 };
struct SleepRequest {
    PowerMode mode{};
    bool automaticWake{};
    bool allowClockStop{}; ///< Required for D3 on LAN9253/54. Check CLK_25 users.
};

struct PowerResult {
    OperationResult detail{};
    std::optional<std::uint32_t> control{}; ///< Last usable PMT_CTRL sample.
    CoreEffect first{}, second{}; ///< PMT_CTRL write progress, not proof of sleep.
    std::optional<MiiResult> phy{}; ///< Latest D3 prerequisite, with its own progress.
};

/// Schedule check() while Pending. Exclusive across checks. Never sleeps by itself.
class Controller::Power final {
public:
    explicit Power(Controller& owner) noexcept : owner_(owner), mi_(owner) {}
    ~Power();
    Power(const Power&) = delete;
    Power& operator=(const Power&) = delete;
    /// Program PM_MODE and PM_WAKE only. D0 cancels the selection.
    [[nodiscard]] PowerResult startSelect(SleepRequest request, std::int64_t deadlineUs) noexcept;
    /// After wake setup and quiescence. D3 reads both integrated PHYs under separate claims.
    [[nodiscard]] PowerResult startSleep(SleepRequest request, std::int64_t deadlineUs,
                                        std::uint16_t miPolls = 2, std::uint16_t csrPolls = 1) noexcept;
    /// Return to D0 with the ignored SPI read or HBI write, then poll BYTE_TEST and READY.
    /// Requires fresh startup.
    [[nodiscard]] PowerResult startWake(std::int64_t deadlineUs, std::uint16_t pollsPerPhase) noexcept;
    /// Quiesce before disabling. Explicit enable and fresh startup restore access.
    [[nodiscard]] PowerResult startCoreDisable(bool disable, std::int64_t deadlineUs) noexcept;
    [[nodiscard]] PowerResult check() noexcept;
private:
    enum class Step { Idle, A, B, Control, Csr, Reader, Writer, First, Second, Verify,
                      Wake, Signature, Ready };
    Controller& owner_;
    Mii mi_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    PowerResult result_{};
    SleepRequest request_{};
    WireBudget budget_{};
    std::int64_t deadline_{};
    std::uint32_t word_{}, attempts_{}, sent_{}, received_{};
    std::uint16_t polls_{}, left_{}, csr_{};
    Step step_{};
    bool running_{};
    PowerResult start(Operation op, SleepRequest request, std::int64_t deadlineUs,
                      std::uint16_t polls, std::uint16_t csr) noexcept;
    void beginHost() noexcept;
    void advancePhy() noexcept;
    void advanceHost() noexcept;
};
#endif

#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
enum class EepromEmulatedCommand : std::uint8_t { Read = 1, Write = 2, Reload = 4 };
enum class EepromEmulatedError : std::uint16_t {
    None = 0, Checksum = 0x0800, TemporaryFailure = 0x2000, Both = 0x2800
};
struct EepromEmulatedRequest {
    EepromEmulatedCommand command{};
    std::uint32_t wordAddress{};
    std::optional<std::uint16_t> writeWord{};
};
struct EepromEmulationResult {
    OperationResult detail{};
    std::optional<EepromEmulatedRequest> request{};
    std::optional<std::int64_t> checkAfterUs{};
    std::uint8_t suppliedBytes{}; ///< Confirmed data bytes for this request.
};

/// Exclusive, stepped service of one pending command. The caller owns EEPROM content.
/// An empty successful poll leaves the binding idle. Release or finish a reported request.
/// With EmulationPorts, one generation advance after a finished RELOAD keeps the loaded
/// endpoint. Advance again or call notify for a reset, which returns to boot.
class Controller::EepromEmulation final {
public:
    explicit EepromEmulation(Controller& owner) noexcept : owner_(owner) {}
    ~EepromEmulation();
    EepromEmulation(const EepromEmulation&) = delete;
    EepromEmulation& operator=(const EepromEmulation&) = delete;
    [[nodiscard]] EepromEmulationResult poll(std::int64_t deadlineUs, std::uint16_t csrPolls) noexcept;
    /// Append 1–8 bytes from the caller's buffer, retained until this supply ends.
    [[nodiscard]] EepromEmulationResult supply(const std::uint8_t* bytes, std::size_t count) noexcept;
    /// Validate the complete immutable image before sending the requested half.
    /// Keep the same image through both halves of a configuration load.
    [[nodiscard]] EepromEmulationResult supplyConfiguration(const ConfigImage& image) noexcept;
    [[nodiscard]] EepromEmulationResult finish(EepromEmulatedError error = EepromEmulatedError::None) noexcept;
    /// Also checks expiry or reset without SPI traffic while awaiting a caller response.
    [[nodiscard]] EepromEmulationResult check() noexcept;
private:
    enum class Step : std::uint8_t { Signature, Event, IdleStatus, Status, Address, Word, AwaitAnswer,
                                    GuardSupply, Supply, DataGap, SwitchGap, SwitchSignature, SwitchCsr,
                                    GuardFinish, Finish };
    EepromEmulationResult startSupply(const std::uint8_t* bytes, std::size_t count) noexcept;
    bool changePort(bool loaded, std::int64_t deadlineUs, OperationResult& detail) noexcept;
    bool hold(unsigned extraUs = 0) noexcept;
    void release() noexcept;
    EepromEmulationResult advance() noexcept;
    Controller& owner_;
    Session* session_{};
    alignas(std::max_align_t) std::byte storage_[512];
    EepromEmulationResult result_{};
    const std::uint8_t* data_{};
    Step step_{};
    std::uint16_t polls_{};
    std::uint16_t error_{};
    std::uint16_t holdChecks_{};
    std::int64_t deadline_{};
    unsigned holdUs_{};
    std::uint8_t remaining_{};
    bool configuration_{};
    bool reloading_{}; // A configuration request on the loaded endpoint.
    bool running_{};
    bool mayHaveWritten_{};
};
#endif

/// One external EEPROM window. Keep network assignment and exclusive PDI
/// access stable. Both address and capacity count 16-bit words. Allow at
/// least two EEPROM polls to witness READ busy and then idle. At most
/// three exchanges per call. Command and claim rights are bench-unverified.
class Controller::EepromRead final {
public:
    explicit EepromRead(Controller& owner) noexcept : owner_(owner) {}
    ~EepromRead();
    EepromRead(const EepromRead&) = delete;
    EepromRead& operator=(const EepromRead&) = delete;
    [[nodiscard]] EepromReadResult start(std::uint32_t wordAddress, std::uint32_t capacityWords,
                                         std::int64_t deadlineUs, std::uint16_t eepromPolls,
                                         std::uint16_t csrPolls) noexcept;
    [[nodiscard]] EepromReadResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    EepromReadResult result_{};
    std::array<std::uint8_t, 8> bytes_{};
    std::uint16_t limit_{}, csrPolls_{};
    unsigned step_{};
    bool running_{};
    OperationCode outcome_{};
    void observe(std::uint32_t value) noexcept;
};

#if defined(LAN925X_ENABLE_EEPROM_WRITE) && LAN925X_ENABLE_EEPROM_WRITE
struct EepromCommandResult {
    CoreEffect addressWrite{}, launch{}; ///< CSR effects only. A launch can be ignored.
    std::uint16_t polls{};
    bool sawBusy{};
};

struct EepromMaintenanceResult {
    OperationResult detail{};
    std::uint32_t generation{}, wordAddress{};
    std::uint16_t address{}; ///< ESC register of the current step.
    std::optional<std::uint32_t> lastCommand{};
    std::optional<std::uint16_t> dlStatus{}, initialStatus{}, lastStatus{};
    std::optional<std::uint8_t> configuration{}, access{};
    CoreEffect claim{}, dataWrite{}, release{};
    EepromCommandResult preRead{}, change{}, verifyRead{};
    std::optional<std::uint16_t> before{}, after{}; ///< Observations, even on comparison failure.
    std::optional<OperationCode> refusal{}; ///< First failure requiring checked release.
    std::optional<OperationCode> releaseFailure{}; ///< Independent failure during checked release.
    std::uint8_t verifyReadRepeats{}; ///< Additional READ launches, including possible delivery. verifyRead is the last.
};

/// Bench-unverified external EEPROM commands. Hold assignment and exclude
/// other writers throughout. Use one exclusive deadline, at least two
/// polls per EEPROM command (E) and at least one poll per CSR (C).
/// At most (47 + 3E + 15(9 + E)) * (3 + C) exchanges for a write,
/// (13 + E) * (3 + C) for reload. Never repeat a WRITE or RELOAD.
/// Too little time for another verification READ ends in the checked
/// release and NotReady, too little for the release in Deadline. A clock
/// that stands still for maxStalledChecks checks before that READ also
/// ends in the checked release and NotReady. On SPI 82h a stopped clock
/// cannot confirm that release: releaseFailure and eepromClaimUnresolved
/// are set.
class Controller::EepromMaintenance final {
public:
    static constexpr unsigned maxVerifyReadRepeats = 15; ///< Only after an idle verification acknowledge error.
    static constexpr unsigned verifyReadIntervalUs = 1000; ///< Minimum wait after clearing the error.
    static constexpr std::uint16_t maxStalledChecks = 65535; ///< Consecutive checks of this wait at one clock value.
    explicit EepromMaintenance(Controller& owner) noexcept : owner_(owner) {}
    ~EepromMaintenance();
    EepromMaintenance(const EepromMaintenance&) = delete;
    EepromMaintenance& operator=(const EepromMaintenance&) = delete;

    /// Address and capacity count 16-bit words. Write enable must come from ECAT.
    [[nodiscard]] EepromMaintenanceResult startWrite(
        std::uint32_t wordAddress, std::uint32_t capacityWords,
        std::uint16_t expectedOld, std::uint16_t replacement,
        std::int64_t deadlineUs, std::uint16_t eepromPolls, std::uint16_t csrPolls) noexcept;
    /// After any possible reload, advance generation after the operation ends and start up again.
    [[nodiscard]] EepromMaintenanceResult startReload(
        std::int64_t deadlineUs, std::uint16_t eepromPolls, std::uint16_t csrPolls) noexcept;
    [[nodiscard]] EepromMaintenanceResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    EepromMaintenanceResult result_{};
    std::uint32_t readAddress_{};
    std::uint16_t expected_{}, replacement_{}, limit_{}, csrPolls_{};
    unsigned step_{};
    bool running_{};
    bool repeating_{};
    bool releasing_{}; // Too little time for the readback in progress.
    std::uint16_t stalled_{};
    std::int64_t waitStart_{-1};
    void advance() noexcept;
    EepromMaintenanceResult begin(Operation op, std::uint32_t word, std::uint32_t capacity,
                                   std::uint16_t expected, std::uint16_t replacement,
                                   std::int64_t deadline, std::uint16_t limit, std::uint16_t csr) noexcept;
    void observe(std::uint32_t value) noexcept;
};
#endif

/// Hold exclusive PDI ownership through the final check. For Processing,
/// exclude new receive captures. One deadline, two exchanges per call at
/// most. System takes two commands, Processing three, all others one.
/// Each command takes at most polls + 3 exchanges.
class Controller::DcRead final {
public:
    explicit DcRead(Controller& owner) noexcept : owner_(owner) {}
    ~DcRead();
    DcRead(const DcRead&) = delete;
    DcRead& operator=(const DcRead&) = delete;
    [[nodiscard]] DcResult start(DcSource source, std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] DcResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    DcResult result_{};
    RegisterInfo field_{};
    DcSource source_{};
    std::uint16_t polls_{};
    unsigned step_{};
    std::uint32_t low_{}, high_{};
    bool running_{};
    void observe(std::uint32_t word) noexcept;
};

/// One deadline, at most two exchanges per call. Check only while Pending.
class Controller::Watchdogs final {
public:
    explicit Watchdogs(Controller& owner) noexcept : owner_(owner) {}
    ~Watchdogs();
    Watchdogs(const Watchdogs&) = delete;
    Watchdogs& operator=(const Watchdogs&) = delete;
    /// Leaves AL event bit 6 alone. At most 6 * (polls + 3) exchanges.
    [[nodiscard]] WatchdogResult startSnapshot(std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    /// Read 0440 once, acknowledging AL bit 6. At most polls + 3 exchanges.
    [[nodiscard]] WatchdogResult startConsumeProcessStatus(std::int64_t deadlineUs,
                                                          std::uint16_t polls) noexcept;
    [[nodiscard]] WatchdogResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    WatchdogResult result_{};
    WatchdogSnapshot sample_{};
    std::uint16_t polls_{};
    unsigned index_{};
    bool running_{};
    WatchdogResult start(Operation op, std::int64_t deadlineUs, std::uint16_t polls) noexcept;
};

/// Two commands under one deadline. Maximum 2 * (polls + 3) exchanges,
/// at most three per call. Check only while Pending.
class Controller::EventRegisters final {
public:
    explicit EventRegisters(Controller& owner) noexcept : owner_(owner) {}
    ~EventRegisters();
    EventRegisters(const EventRegisters&) = delete;
    EventRegisters& operator=(const EventRegisters&) = delete;
    [[nodiscard]] EventRegisterResult startPoll(std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] EventRegisterResult startNetwork(std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    /// Full replacement of 0204 followed by readback. No network write form.
    [[nodiscard]] EventRegisterResult startMask(std::uint32_t mask, std::int64_t deadlineUs,
                                                std::uint16_t polls) noexcept;
    [[nodiscard]] EventRegisterResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    EventRegisterResult result_{};
    std::uint32_t mask_{};
    std::uint16_t polls_{};
    bool second_{}, running_{};
    friend class EventPass;
    EventRegisterResult start(Operation op, std::int64_t deadlineUs, std::uint16_t polls,
                              std::uint32_t mask = 0, WireBudget* budget = nullptr) noexcept;
};

/// One caller-driven pass. Start with poll, select each desired action once,
/// finish with recheck. Keep exclusive ownership. No background dispatch.
/// Each action returns its own progress. Call check only while Pending.
class Controller::EventPass final {
public:
    explicit EventPass(Controller& owner) noexcept : owner_(owner) {}
    [[nodiscard]] OperationResult poll(std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] OperationResult consumeControl() noexcept;
    /// Acknowledge +6 once per implemented manager. Supply previous raw levels.
    [[nodiscard]] OperationResult consumeActivations(ActivationBytes previous) noexcept;
    /// One explicitly approved buffered PDI read. Check manager status first.
    [[nodiscard]] OperationResult readImage(MappingToken token, ManagerSpan expected, RamBuffer storage,
                                            bool permitted, FifoWindow range = FifoWindow::Lower) noexcept;
    /// Withdraw this image while the read is pending. Still check through retirement.
    [[nodiscard]] bool discardImage() noexcept;
    [[nodiscard]] OperationResult recheck() noexcept;
    [[nodiscard]] OperationResult check() noexcept;

    [[nodiscard]] const std::optional<AlEvents>& initial() const noexcept { return initial_; }
    [[nodiscard]] const std::optional<AlEvents>& residual() const noexcept { return residual_; }
    [[nodiscard]] const AlDlResult& control() const noexcept { return control_; }
    [[nodiscard]] const ActivationChanges& activations() const noexcept { return changes_; }
    [[nodiscard]] const FifoResult& image() const noexcept { return image_; }

private:
    Controller& owner_;
    enum class Stage { Fresh, Poll, Select, Control, Activate, Image, Recheck, Done };
    Stage stage_{Stage::Fresh};
    WireBudget budget_{};
    std::variant<std::monostate, EventRegisters, AlDl, Mappings, BufferTransfer> work_{};
    std::optional<AlEvents> initial_{}, residual_{};
    AlDlResult control_{};
    ActivationBytes previous_{};
    ActivationChanges changes_{};
    FifoResult image_{};
    std::int64_t deadline_{};
    std::uint64_t epoch_{};
    std::uint16_t polls_{};
    bool running_{}, discarded_{};
    OperationCode admit(std::uint32_t cause) const noexcept;
    OperationResult sample(Stage stage) noexcept;
    OperationResult observe(EventRegisterResult r) noexcept;
    OperationResult record(MappingResult r) noexcept;
    OperationResult finish(OperationResult d) noexcept;
};

#if defined(LAN925X_ENABLE_IRQ_CLOCK_TEST) && LAN925X_ENABLE_IRQ_CLOCK_TEST
/// Keep the pad isolated and exclude other IRQ_CFG writers until restoration.
/// Retain the workspace for recovery. Destruction does no I/O.
class Controller::IrqClockTest final {
public:
    explicit IrqClockTest(Controller& owner) noexcept : owner_(owner) {}
    IrqClockTest(const IrqClockTest&) = delete;
    IrqClockTest& operator=(const IrqClockTest&) = delete;

    [[nodiscard]] OperationResult start(IrqPin pin, std::int64_t deadlineUs) noexcept;
    [[nodiscard]] OperationResult restore(IrqPin pin, std::int64_t deadlineUs) noexcept;
    [[nodiscard]] std::optional<std::uint32_t> previousConfig() const noexcept { return previous_; }

private:
    Controller& owner_;
    std::optional<std::uint32_t> previous_{};
    std::uint32_t generation_{};
};
#endif

/// One reset after compatibility startup. Never write the network reset.
/// Chip reset drives RST# for at least 80 ms and may restart the host.
/// Hold exclusive ownership across Pending. After a chip, digital or core
/// reset advance the generation and run a new startup, even on uncertainty.
class Controller::Reset final {
public:
    explicit Reset(Controller& owner) noexcept : owner_(owner) {}
    ~Reset();
    Reset(const Reset&) = delete;
    Reset& operator=(const Reset&) = delete;

    /// Nonzero polls per phase. At most three exchanges per call.
    [[nodiscard]] ResetResult start(ResetScope scope, std::int64_t deadlineUs,
                                    std::uint16_t polls) noexcept;
    [[nodiscard]] ResetResult check() noexcept;

private:
    enum class Step { Guard, Request, Key, WaitKey, Hold, ByteTest, Ready, Phy };
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    ResetResult result_{};
    std::int64_t beforePhyWriteUs_{};
    Step step_{};
    std::uint16_t limit_{}, left_{};
    std::uint8_t keyIndex_{};
    bool running_{};
    void guard() noexcept;
    void advanceKey() noexcept;
    std::uint16_t extraResetBytes(unsigned reads) const noexcept;
    void readPhyReset() noexcept;
    void recover() noexcept;
};

/// Keep the controller and exclusive bus ownership alive across Pending.
/// Destruction during Pending leaves access uncertain and the CSR unresolved.
class Controller::FieldRead final {
public:
    explicit FieldRead(Controller& owner) noexcept : owner_(owner) {}
    ~FieldRead();
    FieldRead(const FieldRead&) = delete;
    FieldRead& operator=(const FieldRead&) = delete;

    /// Nonzero poll limit. At most two exchanges here and per check.
    [[nodiscard]] FieldResult start(FieldSelector reg, std::int64_t deadlineUs,
                                    std::uint16_t polls, std::size_t index = 0) noexcept;
    [[nodiscard]] FieldResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    RegisterInfo target_{};
    std::uint32_t mask_{};
    EscRegister core_{};
    bool running_{};
    FieldResult finishStep(FieldResult result) noexcept;
};

/// Stepped User RAM access. Keep the controller and bus exclusive until done.
/// At most three exchanges per call. Abandoning Pending leaves access uncertain.
class Controller::UserRam final {
public:
    explicit UserRam(Controller& owner) noexcept : owner_(owner) {}
    ~UserRam();
    UserRam(const UserRam&) = delete;
    UserRam& operator=(const UserRam&) = delete;

    [[nodiscard]] FieldResult startRead(std::size_t index, std::size_t width,
                                        std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] FieldResult startWrite(std::size_t index, std::size_t width, std::uint32_t value,
                                         std::int64_t deadlineUs, std::uint16_t polls,
                                         std::optional<std::uint32_t> mask = {}) noexcept;
    [[nodiscard]] FieldResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    RegisterInfo target_{};
    std::uint32_t mask_{};
    Operation operation_{};
    bool running_{};
    FieldResult start(std::size_t index, std::size_t width, std::optional<std::uint32_t> value,
                      std::int64_t deadlineUs, std::uint16_t polls,
                      std::optional<std::uint32_t> mask) noexcept;
    FieldResult finishStep(FieldResult result) noexcept;
};

/// Caller-owned work space for a single controller. The controller must outlive it.
/// Keep exclusive ownership across Pending. Destruction while pending leaves
/// the controller uncertain. Retain the result for any recovery obligations.
class Controller::Startup final {
public:
    explicit Startup(Controller& owner) noexcept : owner_(owner) {}
    ~Startup();
    Startup(const Startup&) = delete;
    Startup& operator=(const Startup&) = delete;

    /// One read at most (PDI Control first for Beckhoff SPI). Use one exclusive deadline in microseconds.
    [[nodiscard]] CompatibilityResult start(std::int64_t deadlineUs, StartupLimits limits) noexcept;
    /// One host poll or one CSR step (at most two exchanges). No automatic retry.
    [[nodiscard]] CompatibilityResult check() noexcept;

private:
    Controller& owner_;
    // Keep the private bus and session types out of public headers.
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    bool running_{};
};

/// Stepped address access. Keep storage exclusive and the request immutable through Pending.
/// Up to three exchanges per call. See the architecture guide for complete bounds.
class Controller::SpanAccess final {
public:
    explicit SpanAccess(Controller& owner) noexcept : owner_(owner) {}
    ~SpanAccess();
    SpanAccess(const SpanAccess&) = delete;
    SpanAccess& operator=(const SpanAccess&) = delete;
    [[nodiscard]] SpanResult startRead(RamSpan span, std::int64_t deadlineUs, std::uint16_t polls,
                                       SpanOptions options = {}) noexcept;
    [[nodiscard]] SpanResult startWrite(RamSpan span, std::int64_t deadlineUs, std::uint16_t polls,
                                        SpanOptions options = {}) noexcept;
    [[nodiscard]] SpanResult check() noexcept;

private:
    struct Group { alignas(std::max_align_t) std::byte storage[512]; };
    Controller& owner_;
    std::variant<std::monostate, Group, FifoRead, FifoWrite, EventRegisters, SyncPulses,
                 PinFunctions, LatchCapture, DcRead> work_{};
    Session* session_{};
    RamSpan span_{};
    SpanResult result_{};
    std::uint16_t polls_{};
    unsigned remaining_{};
    bool running_{};
    bool upper_{};
    std::optional<EscRegister> guard_{};
    SpanResult start(bool write, RamSpan span, std::int64_t deadlineUs,
                     std::uint16_t polls, const SpanOptions& options) noexcept;
    auto resolve(std::size_t address, std::size_t left) const noexcept;
    void advanceCore() noexcept;
    void accept(const FifoResult&) noexcept;
    void accept(const EventRegisterResult&) noexcept;
    void accept(const SyncResult&) noexcept;
    void accept(const PinResult&) noexcept;
    void accept(const LatchResult&) noexcept;
    void accept(const DcResult&) noexcept;
    SpanResult publish() noexcept;
};

} // namespace lan925x
