#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS

#include "LAN925x/ParallelBus.h"
#include "LAN925x/StartupRecipe.h"

#include <algorithm>

namespace lan925x {
namespace {

constexpr std::uint16_t strobeRecoveryNs = 13;

bool valid(const ParallelProfile& p) noexcept {
    if (p.pdi < 0x88 || p.pdi > 0x97 || pdiName(p.device, p.pdi) == "undocumented" ||
        p.chipMode > (p.device == Device::Lan9252 ? 0 : 1) ||
        p.dataBits != ((p.pdi & 1) ? 16 : 8) ||
        unsigned(p.addressing) != ((p.pdi & 7u) >> 1) ||
        unsigned(p.strobes) > unsigned(ParallelStrobes::DirectionEnable) ||
        unsigned(p.order) > unsigned(ParallelOrder::Big) ||
        unsigned(p.wait) > unsigned(ParallelWait::OpenDrain)) return false;

    const bool mux = p.addressing <= ParallelAddressing::DualLatch;
    const bool direct = p.pdi >= 0x90;
    const bool externalBe = direct && p.dataBits == 16 && p.addressing != ParallelAddressing::Indexed;
    return (mux || (!p.qualifyAle && !p.aleHigh)) &&
           (p.device != Device::Lan9252 || p.wait == ParallelWait::Fixed) &&
           // Both 53/54 pin tables (p. 22) disable WAIT_ACK for 00. Open drain is active low.
           (p.waitHigh == (p.wait == ParallelWait::PushPull)) &&
           (direct || (!p.delayReadAck && !p.nonPostedWrite)) &&
           (externalBe || (!p.byteEnableHigh && !p.byteEnablesConnected)) &&
           (!p.byteEnableHigh || p.byteEnablesConnected);
}

bool pollingAddress(const ParallelProfile& p, std::uint16_t address) noexcept {
    using S = SystemRegister;
    const auto map = p.pdi >= 0x90 ? SpiPdi::Direct : SpiPdi::Compatibility;
    for (auto reg : {S::ByteTest, S::HwCfg, S::PmtCtrl, S::ResetCtl}) {
        const auto info = registerInfo(p.device, map, reg);
        if (info && info->address == (address & ~3u)) return true;
    }
    return false;
}

bool completeDword(const ParallelAccess& a, unsigned bytes) noexcept {
    const unsigned required = 4 / bytes;
    if (a.unitCount != required || (a.address & 3u)) return false;
    unsigned seen = 0;
    for (unsigned i = 0; i < required; ++i) {
        const unsigned unit = a.units[i];
        if (unit >= required || (seen & (1u << unit))) return false;
        seen |= 1u << unit;
    }
    return true;
}

bool valid(const ParallelProfile& p, const ParallelAccess& a, unsigned bytes) noexcept {
    const bool indexed = p.addressing == ParallelAddressing::Indexed;
    const bool direct = p.pdi >= 0x90;
    if (unsigned(a.direction) > unsigned(ParallelDirection::Write) ||
        a.pair >= parallelIndex.size() || (!indexed && a.pair) ||
        (a.target != ParallelTarget::CoreUnit && a.coreBytes)) return false;
    switch (a.target) {
    case ParallelTarget::SystemDword:
        return a.address >= (direct ? 0x3050 : 0) && a.address <= (direct ? 0x3FFC : 0x03FC) &&
               completeDword(a, bytes);
    case ParallelTarget::SystemPoll:
        return a.direction == ParallelDirection::Read && a.unitCount == 1 &&
               a.address % bytes == 0 && pollingAddress(p, a.address);
    case ParallelTarget::FifoDword:
        return !direct && a.address == 0 && completeDword(a, bytes);
    case ParallelTarget::CoreUnit:
        return direct && a.unitCount == 1 && a.address < 0x3000 &&
               (a.direction == ParallelDirection::Read || a.value <= (a.coreBytes == 1 ? 0xFFu : 0xFFFFu)) &&
               (a.coreBytes == 1 ? bytes == 1 || indexed || p.byteEnablesConnected :
                a.coreBytes == 2 && bytes == 2 && !(a.address & 1u));
    case ParallelTarget::IndexedLocal:
        return indexed && a.unitCount == 1 && a.address < 0x20 && a.address % bytes == 0 &&
               ((a.address < 0x18 && !(a.address & 4u)) || a.address >= parallelByteOrder) &&
               (a.direction == ParallelDirection::Read || a.value <= (bytes == 1 ? 0xFFu : 0xFFFFu));
    }
    return false;
}

ParallelTiming timing(const ParallelProfile& p, bool read, bool pending) noexcept {
    // DS00001909A Tables 9-1/2, 9-4/5. DS00003421B Tables 8-4..13.
    // DS00003422B Tables 8-4..18; its middle five tables describe demultiplexed cycles.
    const bool mux = p.addressing <= ParallelAddressing::DualLatch;
    const bool direct = p.pdi >= 0x90;
    const bool handshaked = direct && (read || p.nonPostedWrite);
    ParallelTiming t;
    t.alePulseNs = mux ? 10 : 0;
    t.addressSetupNs = mux ? 10 : 0;
    t.addressHoldNs = mux ? 5 : 0;
    t.aleToStrobeNs = mux ? 5 : 0;
    t.directionSetupHoldNs = p.strobes == ParallelStrobes::DirectionEnable ? 5 : 0;
    t.dataSetupNs = read || (direct && p.nonPostedWrite) ? 0 :
                    p.device == Device::Lan9252 ? 7 : 10;
    t.strobeMinNs = handshaked ? 0 : 32;
    t.cycleMinNs = handshaked ? 0 : 45;
    t.recoveryNs = strobeRecoveryNs;
    t.dataReleaseNs = read ? 9 : 0;
    t.waitReleaseNs = p.wait == ParallelWait::Fixed ? 0 : 9;
    t.fixedActiveNs = t.strobeMinNs;
    if (direct) {
        const unsigned writeWait = p.dataBits == 16 ? 280u : 200u;
        if (read) {
            const unsigned readWait = p.dataBits == 16 ? 315u : 235u;
            // Read tables add 260/200 ns for a pending 16/8-bit write.
            const unsigned priorWait = pending ? (p.dataBits == 16 ? 260u : 200u) : 0u;
            t.fixedActiveNs = static_cast<std::uint16_t>(readWait + priorWait + 5u +
                                                         (p.delayReadAck ? 20u : 0u));
            t.ackToDataNs = p.delayReadAck ? 0 : 5;
        } else if (p.nonPostedWrite || pending) {
            t.fixedActiveNs = static_cast<std::uint16_t>(writeWait);
        }
        // An early ACK can be the idle level before the device asserts WAIT.
        t.ackSampleAfterNs = 10;
    }
    return t;
}

void addressPins(ParallelCycle& c, const ParallelProfile& p, unsigned address, bool fifo) noexcept {
    const bool wide = p.dataBits == 16;
    const bool big = p.order == ParallelOrder::Big;
    const bool direct = p.pdi >= 0x90;
    if (p.addressing <= ParallelAddressing::DualLatch) {
        const unsigned endianBit = (direct ? 14u : 10u) - unsigned(wide);
        const unsigned encoded = (address >> unsigned(wide)) | (unsigned(big) << endianBit) |
                                 (unsigned(fifo) << (endianBit + 1));
        const unsigned mask = (1u << (endianBit + (direct ? 1u : 2u))) - 1u;
        if (p.addressing == ParallelAddressing::DualLatch) {
            c.address[c.addressCount++] = {ParallelAddressPin::AleHigh,
                static_cast<std::uint16_t>(encoded >> 8), static_cast<std::uint16_t>(mask >> 8)};
        }
        const unsigned lowMask = p.addressing == ParallelAddressing::DualLatch ? 0xFFu : mask;
        c.address[c.addressCount++] = {ParallelAddressPin::AleLow,
            static_cast<std::uint16_t>(encoded & lowMask), static_cast<std::uint16_t>(lowMask)};
        c.selectDuringAddress = p.qualifyAle;
    } else {
        const unsigned mask = (p.addressing == ParallelAddressing::Indexed ? 0x1Fu : 0xFFFFu) &
                              ~unsigned(wide);
        c.address[c.addressCount++] = {ParallelAddressPin::Address,
            static_cast<std::uint16_t>(address & mask), static_cast<std::uint16_t>(mask)};
        c.endSelHigh = p.addressing == ParallelAddressing::Separate && big;
    }
}

std::uint16_t swapWord(std::uint16_t value) noexcept {
    return static_cast<std::uint16_t>((unsigned(value) << 8) | (unsigned(value) >> 8));
}

void append(ParallelPlan& plan, const ParallelProfile& p, ParallelDirection direction,
            unsigned address, bool fifo, bool swap, unsigned valueByte,
            std::uint32_t value, unsigned enables = 0) noexcept {
    auto& c = plan.cycles[plan.count++];
    const bool read = direction == ParallelDirection::Read;
    c.direction = direction;
    c.dataBytes = static_cast<std::uint8_t>(p.dataBits / 8);
    c.payloadBytes = c.dataBytes;
    c.valueByte = static_cast<std::uint8_t>(valueByte);
    const auto unit = static_cast<std::uint16_t>((value >> (8 * valueByte)) &
                                                (c.dataBytes == 2 ? 0xFFFFu : 0xFFu));
    c.swapDataBytes = swap;
    c.output = swap ? swapWord(unit) : unit;
    c.selectHigh = p.selectHigh;
    c.rdLevel = read == p.readHigh;
    c.wrLevel = p.strobes == ParallelStrobes::DirectionEnable || !read ? p.writeHigh : !p.writeHigh;
    if (enables && p.byteEnablesConnected) {
        c.beMask = 3;
        c.beLevels = static_cast<std::uint8_t>(p.byteEnableHigh ? enables : enables ^ 3u);
    }
    c.waitForAck = p.pdi >= 0x90 && p.wait != ParallelWait::Fixed;
    c.waitHigh = p.waitHigh;
    c.dataBeforeStrobe = !read && p.pdi >= 0x90 && p.nonPostedWrite;
    c.requireWait = c.waitForAck && (read || p.nonPostedWrite);
    c.timing = timing(p, read, plan.postedWritePending);
    // WAIT can assert at the end of *each* posted strobe, including an
    // index write (DS00003421B pp. 112-115, DS00003422B pp. 123-126).
    plan.postedWritePending = !read && p.pdi >= 0x90 && !p.nonPostedWrite;
    addressPins(c, p, address, fifo);
}

} // namespace

ParallelPlan planParallel(const ParallelProfile& p, const ParallelAccess& a,
                          const ParallelHistory& h) noexcept {
    if (!valid(p)) return {};
    const unsigned bytes = p.dataBits / 8;
    if (!valid(p, a, bytes)) return {ParallelStatus::InvalidAccess};

    const bool indexed = p.addressing == ParallelAddressing::Indexed;
    const bool big = p.order == ParallelOrder::Big;
    const bool swap = big && bytes == 2;
    const bool dword = a.target == ParallelTarget::SystemDword || a.target == ParallelTarget::FifoDword;
    const bool fifo = a.target == ParallelTarget::FifoDword;
    const bool core = a.target == ParallelTarget::CoreUnit;
    const bool local = a.target == ParallelTarget::IndexedLocal;
    const bool setup = indexed && !fifo && !local;
    const bool write = a.direction == ParallelDirection::Write;
    if ((write || setup) && !h.readCompleted) return {ParallelStatus::FirstReadRequired};
    if (h.idleNs && (*h.idleNs < strobeRecoveryNs || *h.idleNs < h.priorRecoveryNs))
        return {ParallelStatus::RecoveryRequired};

    ParallelPlan plan{ParallelStatus::Ready};
    plan.postedWritePending = h.postedWritePending;
    unsigned address = a.address;
    unsigned enables = 0;
    std::uint32_t coreValue = a.value;
    if (core && bytes == 2) {
        const unsigned lane = a.address & 1u;
        enables = a.coreBytes == 2 ? 3u : 1u << (lane ^ unsigned(big));
        if (a.coreBytes == 1) coreValue = (a.value & 0xFFu) << (8 * lane);
        address &= ~1u;
    }

    unsigned physical = address;
    if (setup) {
        std::uint32_t index = a.target == ParallelTarget::SystemPoll ? address & ~3u : address;
        if (core && bytes == 2)
            index |= ((enables & 1u) ? 0u : 1u) | ((enables & 2u) ? 0u : 0x10000u);
        for (unsigned offset = 0; offset < 4; offset += bytes) {
            append(plan, p, ParallelDirection::Write, parallelIndex[a.pair] + offset, false,
                   swap, big ? 4 - bytes - offset : offset, index);
            plan.cycles[plan.count - 1].indexSetup = true;
        }
        physical = parallelData[a.pair] + (a.target == ParallelTarget::SystemPoll ? address & 3u : 0u);
    } else if (fifo) {
        physical = indexed ? parallelFifo : 0u;
        if (p.addressing == ParallelAddressing::Separate) {
            const auto alias = registerInfo(p.device, SpiPdi::Compatibility,
                write ? SystemRegister::PramWriteData : SystemRegister::PramReadData);
            physical = alias->address;
        }
    }

    for (unsigned i = 0; i < a.unitCount; ++i) {
        const unsigned offset = dword ? a.units[i] * bytes : 0u;
        const unsigned physicalByte = dword ? offset : address & 3u;
        const bool config = local && address >= parallelByteOrder;
        const unsigned valueByte = core ? 0u : local && write ? 0u :
                                   big && !config ? 4 - bytes - physicalByte : physicalByte;
        append(plan, p, a.direction, physical + offset, fifo && p.addressing <= ParallelAddressing::DualLatch,
               swap && !config, valueByte, core ? coreValue : a.value, enables);
        auto& cycle = plan.cycles[plan.count - 1];
        cycle.completesDword = dword && i + 1 == a.unitCount;
        if (core) {
            // AN3764 Table 7 note 1 gives a longer WR-to-WR interval for
            // multiplexed core registers. Retain it before any next cycle.
            if (write && address < 0x1000 && p.addressing <= ParallelAddressing::DualLatch)
                cycle.timing.recoveryNs = 160;
            cycle.payloadBytes = a.coreBytes;
            cycle.readShift = a.coreBytes == 1 && bytes == 2 && (a.address & 1u) ? 8 : 0;
        }
    }
    return plan;
}

} // namespace lan925x

#endif
