#pragma once

#include <LAN925x/Controller.h>
#include "ChipModel.h"

namespace fixture {

inline lan925x::SpiProfile testSpi(lan925x::Device device, Map map, Word hz) {
    if (!hz) hz = map.pdi == 0x82 ? 12000000u : 40000000u;
    return {device,lan925x::SpiPdi(map.pdi),0x1234,3,hz,80000000,true};
}

// Keep the original static vectors. At 12 and 14.75 MHz the core
// FASTREAD and WRITE layouts still match them, but configured system
// READ has one extra initial dummy (tables 9-1 to 9-3 and §9.3.2.3).
enum class Pacing { Continuous, Pause, WaitAck };
struct RateCase {
    Word hz{};
    bool configure{}, longer{};
    Pacing pacing{};

    bool held() const { return pacing != Pacing::Continuous; }
    bool pin() const { return pacing == Pacing::WaitAck; }
};

template<class Part, class Run>
void eachRate(Part part, Run run) {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    constexpr RateCase rates[]{
        {12'000'000,true}, {12'000'000,false,true}, {14'750'000},
        {12'000'000,false,false,Pacing::Pause}, {12'000'000,false,false,Pacing::WaitAck},
        {14'750'000,true,true}, {14'750'000,true,true,Pacing::Pause}, {14'750'000,true,true,Pacing::WaitAck}
    };
    for (auto rate : rates) {
        part.rate = rate;
        run(part);
    }
#else
    (void)part;
    (void)run;
#endif
}

// Literal system READ after SETCFG in the two parity clock bands.
inline Bytes configuredRead(Byte hi, Byte lo) { return {3,hi,lo,0,0,0,0,255}; }

// Literal read/write pairs and initial dummies. Enter SQI from quad I/O.
struct LaneCase {
    Byte read{11}, write{2}, dummy{1};
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    lan925x::LaneFormat format{};
#endif
    bool sqi() const { return read == 11 && dummy == 3; }
    bool serialAddress() const { return (read == 11 && !sqi()) || read == 0x3B || read == 0x6B; }
    bool active() const { return read != 11 || sqi(); }
};

template<class Part, class Run>
void eachLane(Part part, Run run) {
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    using L = lan925x::LaneFormat;
    constexpr LaneCase cases[]{
        {0x3B,0x32,1,L::DualData}, {0xBB,0xB2,2,L::DualIo},
        {0x6B,0x62,1,L::QuadData}, {0xEB,0xE2,4,L::QuadIo}, {11,2,3,L::QuadIo}
    };
    for (auto test : cases) {
        part.lanes = test;
        run(part);
    }
#else
    (void)part;
    (void)run;
#endif
}

// One set of borrowed buffers per controller, including two-owner tests.
struct ParitySetup {
    lan925x::SpiPort port;
    lan925x::SpiProfile spi;
    lan925x::StartupBoard board;
    Bytes tx, rx;

    lan925x::Controller bind(ChipModel& chip, LaneCase lanes) const {
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
        if (lanes.active()) return lan925x::Controller(chip.lanePort(4,105,port.maxBytes),lanes.format,spi,board);
#else
        (void)chip;
        (void)lanes;
#endif
        return lan925x::Controller(port,spi,board);
    }

    ParitySetup(ChipModel& chip, RateCase rate, lan925x::SpiProfile profile,
                lan925x::StartupBoard setup, std::size_t capacity = 64)
        : port(chip.port(capacity)), spi(profile), board(setup) {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        if (!rate.hz) return;
        spi.clockHz = rate.hz;
        spi.higherDirectClock = rate.hz > 12'000'000;
        spi.setConfig = rate.configure;
        if (rate.configure) port.maxBytes = (std::max<std::size_t>)(40,capacity);
        if (rate.longer) {
            // The upper-mailbox planning case requests all 4096 bytes.
            port.maxBytes = 4096 + 6;
            tx.resize(port.maxBytes);
            rx.resize(port.maxBytes);
            spi.longFrames = lan925x::DirectBuffers{tx.data(),rx.data(),tx.size()};
        }
        if (rate.held()) {
            using namespace lan925x;
            spi.directWait = rate.pin() ? DirectWait::WaitAck : DirectWait::Pause;
            spi.segments = chip.segments(rate.pin() ? WaitPin::LowOpenDrain : WaitPin::None);
            chip.hooks.observing = [&chip] { if (chip.bus.selected) chip.bus.advance(1); };
            if (rate.pin()) {
                chip.loadedWaitPin = 1;
                chip.core[0x150] |= 1;
                board.spiConfiguration = Byte(board.spiConfiguration.value_or(0) | 1);
            }
        }
#else
        (void)rate;
#endif
    }
};

// Literal layouts independent of the planner and model decoder. DS00003421B
// sections 9.3.2.1-2, DS00003422B sections 9.3.2.1-2, reset dummy counts.
inline Bytes directFrame(unsigned address, unsigned width, const Byte* data = nullptr, LaneCase lanes = {}) {
    const unsigned header = data ? 3 : 4u + lanes.dummy + address % 4;
    Bytes bytes(header + width);
    bytes[0] = data ? lanes.write : lanes.read;
    bytes[1] = Byte((data && width > 1 ? 0xC0u : 0x40u) | (address >> 8));
    bytes[2] = Byte(address);
    if (data) std::copy_n(data, width, bytes.data()+header);
    else bytes[3] = Byte(width);
    return bytes;
}

inline Bytes directWord(unsigned address, unsigned width, std::optional<Word> value = {}) {
    const Word v = value.value_or(0);
    const Byte bytes[]{Byte(v),Byte(v>>8),Byte(v>>16),Byte(v>>24)};
    return directFrame(address,width,value ? bytes : nullptr);
}

// One-based failing CS in a trace with one CSR poll or one direct frame
// per field. The short case omits the final byte. Commands start only
// after their high byte. A failed CS release is resolved by the test.
struct ServiceFault {
    std::size_t index;
    bool issued, outstanding, uncertainWrite, accepted;
    ServiceFault(bool direct, const std::vector<Bytes>& frames, std::size_t n, unsigned fault)
        : index((n-1)/(direct ? 1u : 4u)) {
        const auto offset = (n-1)%4;
        const auto& f = frames[direct ? index : 4*index+1];
        const bool write = f[0] == 2 && (direct || f[2] == 0);
        const auto launch = write ? 2u : 1u;
        outstanding = !direct && ((fault && offset == launch) || offset == launch+1);
        issued = direct ? fault != 0 : outstanding;
        uncertainWrite = direct ? write && issued :
                         (fault && (offset == launch || (write && offset == 1))) ||
                         (write && offset == 3);
        accepted = direct ? fault >= 2 : offset > launch || (offset == launch && fault >= 2);
    }

    lan925x::CoreEffect effect(std::size_t field, std::size_t completion) const {
        using E = lan925x::CoreEffect;
        if (index > completion) return E::Completed;
        return index > field || (index == field && issued) ? E::Possible : E::None;
    }
    lan925x::CoreEffect effect(std::size_t field) const { return effect(field,field); }
    bool committed(std::size_t field) const { return index > field || (index == field && accepted); }
};

template<class Part>
constexpr Part directParts[]{{lan925x::Device::Lan9253,direct53},{lan925x::Device::Lan9254,direct54}};

} // namespace fixture
