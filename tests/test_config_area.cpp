#if defined(_WIN32) && defined(LAN925X_ENABLE_CONFIG_AREA) && LAN925X_ENABLE_CONFIG_AREA
// Windows consumers can have the COM "interface" macro in scope.
#include <windows.h>
#endif
#include <LAN925x/LAN925x.h>
#include "support/ChipModel.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace lan925x;
using fixture::Byte;
using D = Device;
constexpr D parts[]{D::Lan9252, D::Lan9253, D::Lan9254};

void require(bool ok, int line) {
    if (!ok) {
        std::fprintf(stderr, "config area failed at line %d\n", line);
        std::abort();
    }
}
#define CHECK(condition) require((condition), __LINE__)

// Independent of pdiName, including the unloaded default.
bool allowed(D part, unsigned code) {
    if (code == 4 || code == 0x80 || (code >= 0x88 && code <= 0x8D)) return true;
    if (part == D::Lan9252) return false;
    return code == 5 || code == 0x82 || (code >= 0x90 && code <= 0x95) ||
           (part == D::Lan9254 && (code == 0x8E || code == 0x8F || code == 0x96 || code == 0x97));
}

#if defined(LAN925X_ENABLE_CONFIG_AREA) && LAN925X_ENABLE_CONFIG_AREA
using S = ConfigStatus;

void vectors() {
    ConfigImage image{0x80,6,0x81,6};
    CHECK(configCrc(image) == 0xCD);
    image[14] = 0xCD;
    ConfigArea fields;
    auto check = decodeConfigArea(D::Lan9253, 0x80, image, fields);
    CHECK(check.status == S::Reserved && check.reserved[2] == 0x80);
    CHECK(check.expectedCrc == 0xCD && check.unloadedClockBits == 4);
    image = {0x80,2};
    CHECK(configCrc(image) == 0xC6);
    image[14] = 0xC6;
    for (D part : parts) {
        CHECK(decodeConfigArea(part, 0x80, image, fields).ok());
        CHECK(fields.enhancedLinkAll && !fields.pulseTicks && !fields.deviceEmulation);
        CHECK(compareConfigArea(part, 0x80, fields, image).ok());
        for (unsigned i = 0; i < 128; ++i) {
            ConfigImage broken = image;
            broken[i/8] ^= Byte(1u << (i%8));
            const auto result = compareConfigArea(part, 0x80, fields, broken);
            CHECK(!result.ok() && result.differences[i/8] == (1u << (i%8)));
            if (i < 120) CHECK(result.expectedCrc != broken[14]);
            if (i >= 112 && i < 120) CHECK(result.status == S::BadChecksum);
            if (i >= 120) CHECK(result.status == S::Reserved);
        }
    }
}

// Hand-built words, low byte first. CRC bytes from independent polynomial division.
void example(D part, Byte code, Byte mode, std::uint16_t ext, Byte crc) {
    const bool first = part == D::Lan9252;
    const Byte asic = first ? 0x80 : 0xC0;
    const ConfigImage literal{code, Byte(code == 4 ? 0x53 : 0x52), mode, 0x9E, 0x34, 0x12,
                              Byte(ext), Byte(ext >> 8), 0xCD, 0xAB, asic, asic, 0, 0, crc, 0};
    ConfigArea request;
    request.deviceEmulation = code == 4;
    request.enhancedLinkAll = true;
    request.enhancedLinkPorts = 5;
    request.sync[0] = {SyncDrive::PushPullHigh, true, true};
    request.sync[1] = {SyncDrive::OpenDrainLow, false, true};
    request.pulseTicks = 0x1234;
    request.stationAlias = 0xABCD;
    request.miLinkDetection = request.miWriteRegister9 = true;
    request.errLed = request.stateRunLed = !first;
    if (code == 4) {
        request.pdiConfig = DigitalIoConfig{DigitalOutput::Sync0, DigitalInput::LatchInRising,
            true, false, true, true, std::uint16_t(part == D::Lan9254 ? 0x8142 : 0x42)};
    } else if (code == 5) {
        request.pdiConfig = BeckhoffSpiConfig{true, true, 2, {0x5A,0xA5}};
    } else if (code == 0x80 || code == 0x82) {
        request.pdiConfig = MicrochipSpiConfig{!first, false, !first, {0x5A,0xA5}};
    } else {
        const bool multiplexed = code <= 0x8B || (code >= 0x90 && code <= 0x93);
        const bool direct = code >= 0x90;
        const bool be = code == 0x91 || code == 0x93 || code == 0x97;
        request.pdiConfig = HbiConfig{multiplexed, false, true, true, true, multiplexed,
                                      !first, false, be, direct, direct};
    }

    ConfigImage encoded{};
    CHECK(encodeConfigArea(part, code, request, encoded).ok() && encoded == literal);
    ConfigArea read;
    const auto decoded = decodeConfigArea(part, code, literal, read);
    CHECK(decoded.ok() && decoded.hasHost == (code != 4));
    CHECK(read.deviceEmulation == (code == 4) && read.enhancedLinkAll && read.enhancedLinkPorts == 5);
    CHECK(read.sync[0].syncOutput && read.sync[0].drive == SyncDrive::PushPullHigh &&
          read.sync[0].mapToAlEvent && read.sync[1].mapToAlEvent && !read.sync[1].syncOutput &&
          read.sync[1].drive == SyncDrive::OpenDrainLow);
    CHECK(read.pulseTicks == 0x1234 && read.stationAlias == 0xABCD);
    CHECK(read.miLinkDetection && read.miWriteRegister9 && read.errLed == !first && read.stateRunLed == !first);
    if (code == 4) {
        const auto& d = std::get<DigitalIoConfig>(read.pdiConfig);
        CHECK(d.output == DigitalOutput::Sync0 && d.input == DigitalInput::LatchInRising &&
              d.resetOnNextOutput && !d.bidirectional && d.outValidWatchdog && d.outValidActiveLow &&
              d.outputPairs == ext);
    } else if (code == 5) {
        const auto& s = std::get<BeckhoffSpiConfig>(read.pdiConfig);
        CHECK(s.mode == 2 && s.lateSample && s.selectActiveHigh &&
              s.gpio.outputPairs == 0x5A && s.gpio.openDrainPairs == 0xA5);
    } else if (code == 0x80 || code == 0x82) {
        const auto& s = std::get<MicrochipSpiConfig>(read.pdiConfig);
        CHECK(s.eventStatus == !first && !s.waitActiveHigh && s.waitOpenDrain == !first &&
              s.gpio.outputPairs == 0x5A && s.gpio.openDrainPairs == 0xA5);
    } else {
        const auto& h = std::get<HbiConfig>(read.pdiConfig);
        CHECK(h.qualifyAle == (mode >= 0x80) && h.aleActiveHigh == h.qualifyAle &&
              !h.directionEnable && h.selectActiveHigh && h.invertRead && h.writeEnableActiveHigh &&
              h.waitActiveHigh == !first && !h.waitOpenDrain && h.byteEnableActiveHigh == (ext == 7) &&
              h.nonPostedWrite == (code >= 0x90) && h.delayReadAck == h.nonPostedWrite);
    }
    CHECK(compareConfigArea(part, code, read, literal).ok());
    auto swapped = literal;
    for (unsigned i = 0; i < 16; i += 2) std::swap(swapped[i], swapped[i+1]);
    CHECK(!decodeConfigArea(part, code, swapped, read).ok());
    swapped = literal;
    std::swap(swapped[4], swapped[5]);
    CHECK(decodeConfigArea(part, code, swapped, read).status == S::BadChecksum);
    CHECK(read.pulseTicks == 0x1234);
    swapped[14] = configCrc(swapped);
    const auto diff = compareConfigArea(part, code, request, swapped);
    CHECK(diff.status == S::Different && diff.differences[4] == 0x26 && diff.differences[5] == 0x26 &&
          diff.differences[14] && !diff.differences[8]);
}

void images(D part) {
    const bool first = part == D::Lan9252;
    const bool wide = part == D::Lan9254;
    example(part, 4, 0x9B, wide ? 0x8142 : 0x42, first ? 0x47 : wide ? 0x0F : 0x5A);
    example(part, 0x80, first ? 0 : 5, 0xA55A, first ? 0x39 : 0x0A);
    if (first) {
        constexpr Byte crc[]{0x55,0xB0,0x98,0x7D,0xF1,0x14};
        for (Byte i = 0; i < 6; ++i) example(part, Byte(0x88+i), i < 4 ? 0xBC : 0x38, 0, crc[i]);
        return;
    }
    example(part, 0x82, 5, 0xA55A, 0xC7);
    example(part, 5, 0x32, 0xA55A, 0x65);
    constexpr Byte legacy[]{0xF2,0x17,0x3F,0xDA,0x56,0xB3,0x9B,0x7E};
    constexpr Byte direct[]{0x80,0x29,0x4D,0xE4,0x24,0xC1,0xE9,0x40};
    constexpr Byte extended[]{3,7,3,7,3,3,3,7};
    for (Byte i = 0; i < (wide ? 8 : 6); ++i) {
        example(part, Byte(0x88+i), i < 4 ? 0xBE : 0x3A, 0, legacy[i]);
        example(part, Byte(0x90+i), i < 4 ? 0xBE : 0x3A, extended[i], direct[i]);
    }
}

// Independently exercise every selector and reserved bit with a valid CRC.
void layouts(D part, Byte code) {
    const bool first = part == D::Lan9252;
    const bool digital = code == 4;
    const bool spi = code == 0x80 || code == 0x82;
    const bool hbi = code >= 0x88;
    const bool indexed = code == 0x8C || code == 0x8D || code == 0x94 || code == 0x95;
    ConfigImage image{code};
    ConfigArea fields;
    for (unsigned m = 0; m < 256; ++m) {
        image[2] = Byte(m);
        image[14] = configCrc(image);
        const auto check = decodeConfigArea(part, code, image, fields);
        const bool valid = digital ? (m < 64 || m >= 128) :
                           spi ? (m < (first ? 1u : 8u)) :
                           hbi ? (!first || m % 4 == 0) : (m < 52 && m % 16 < 4);
        if (!valid) {
            CHECK(check.status == S::Reserved && check.reserved[2]);
            continue;
        }
        CHECK(check.ok() && compareConfigArea(part, code, fields, image).ok());
        if (digital) {
            const auto& d = std::get<DigitalIoConfig>(fields.pdiConfig);
            CHECK(unsigned(d.output) == m/64 && unsigned(d.input) == m/16%4 &&
                  d.resetOnNextOutput == bool(m & 8) && d.bidirectional == bool(m & 4) &&
                  d.outValidWatchdog == bool(m & 2) && d.outValidActiveLow == bool(m & 1));
        } else if (spi) {
            const auto& s = std::get<MicrochipSpiConfig>(fields.pdiConfig);
            CHECK(s.eventStatus == bool(m & 4) && s.waitActiveHigh == bool(m & 2) &&
                  s.waitOpenDrain == bool(m & 1));
        } else if (hbi) {
            const auto& h = std::get<HbiConfig>(fields.pdiConfig);
            CHECK(h.qualifyAle == bool(m & 128) && h.directionEnable == bool(m & 64) &&
                  h.selectActiveHigh == bool(m & 32) && h.invertRead == bool(m & 16) &&
                  h.writeEnableActiveHigh == bool(m & 8) && h.aleActiveHigh == bool(m & 4) &&
                  h.waitActiveHigh == bool(m & 2) && h.waitOpenDrain == bool(m & 1));
        } else {
            const auto& s = std::get<BeckhoffSpiConfig>(fields.pdiConfig);
            CHECK(s.lateSample == bool(m & 32) && s.selectActiveHigh == bool(m & 16) && s.mode == m%4);
        }
    }
    ConfigImage reserved{};
    reserved[1] = 128;
    reserved[10] = reserved[11] = first ? 127 : 63;
    reserved[12] = reserved[13] = reserved[15] = 255;
    if (digital && part != D::Lan9254) reserved[7] = 255;
    if (hbi) {
        reserved[6] = first ? 255 : indexed ? 252 : 248;
        reserved[7] = 255;
    }
    for (unsigned i = 1; i < 16; ++i) {
        if (i == 2 || i == 14) continue;
        for (unsigned mask = 1; mask < 256; mask *= 2) {
            image = {code};
            image[i] = Byte(mask);
            image[14] = configCrc(image);
            const auto check = decodeConfigArea(part, code, image, fields);
            if (reserved[i] & mask) {
                CHECK(check.status == S::Reserved && check.reserved[i] == mask);
            } else {
                CHECK(check.ok() && compareConfigArea(part, code, fields, image).ok());
                CHECK(check.unloadedClockBits == (image[1] & 12));
                CHECK(fields.errLed == bool(image[11] & 64) && fields.stateRunLed == bool(image[10] & 64));
                CHECK(fields.miLinkDetection == bool(image[11] & 128) &&
                      fields.miWriteRegister9 == bool(image[10] & 128));
                for (unsigned channel = 0; channel < 2; ++channel) {
                    const unsigned nibble = unsigned(image[3]) >> (channel * 4);
                    CHECK(fields.sync[channel].mapToAlEvent == bool(nibble & 8) &&
                          fields.sync[channel].syncOutput == bool(nibble & 4) &&
                          unsigned(fields.sync[channel].drive) == nibble%4);
                }
                if (hbi) {
                    const auto& h = std::get<HbiConfig>(fields.pdiConfig);
                    CHECK(h.byteEnableActiveHigh == bool(image[6] & 4) &&
                          h.nonPostedWrite == bool(image[6] & 2) && h.delayReadAck == bool(image[6] & 1));
                }
                if (digital && (i == 6 || i == 7)) {
                    CHECK(std::get<DigitalIoConfig>(fields.pdiConfig).outputPairs ==
                          (mask << (i == 7 ? 8 : 0)));
                    image[2] = 4;
                    image[14] = configCrc(image);
                    CHECK(decodeConfigArea(part, code, image, fields).reserved[i] == mask);
                }
            }
        }
    }
}

void refusals() {
    ConfigImage image{0x80,2};
    image[14] = 0xC6;
    const ConfigImage original = image;
    ConfigArea fields;
    fields.stationAlias = 0xCAFE;
    CHECK(decodeConfigArea(D{}, 0x80, image, fields).status == S::UnsupportedPdi);
    CHECK(decodeConfigArea(D::Lan9254, 4, image, fields).status == S::WrongPdi);
    CHECK(fields.stationAlias == 0xCAFE);
    CHECK(encodeConfigArea(D::Lan9254, 4, fields, image).status == S::WrongLayout);
    DigitalIoConfig io;
    io.outputPairs = 0x0100;
    fields.pdiConfig = io;
    CHECK(encodeConfigArea(D::Lan9253, 4, fields, image).reserved[7] == 1);
    CHECK(encodeConfigArea(D::Lan9254, 5, fields, image).status == S::WrongLayout);
    io.bidirectional = true;
    fields.pdiConfig = io;
    CHECK(encodeConfigArea(D::Lan9254, 4, fields, image).reserved[7] == 1);
    io.outputPairs = 0;
    io.output = DigitalOutput(1);
    fields.pdiConfig = io;
    CHECK(encodeConfigArea(D::Lan9254, 4, fields, image).status == S::Reserved);
    io.output = DigitalOutput(4);
    fields.pdiConfig = io;
    CHECK(encodeConfigArea(D::Lan9254, 4, fields, image).status == S::InvalidField);
    fields.pdiConfig = BeckhoffSpiConfig{false, false, 4};
    CHECK(encodeConfigArea(D::Lan9253, 5, fields, image).status == S::InvalidField);
    fields.pdiConfig = MicrochipSpiConfig{true};
    CHECK(encodeConfigArea(D::Lan9252, 0x80, fields, image).reserved[2] == 4);
    fields.pdiConfig = HbiConfig{};
    fields.errLed = fields.stateRunLed = true;
    auto result = encodeConfigArea(D::Lan9252, 0x88, fields, image);
    CHECK(result.reserved[10] == 64 && result.reserved[11] == 64);
    fields.enhancedLinkPorts = 8;
    CHECK(encodeConfigArea(D::Lan9254, 0x88, fields, image).status == S::InvalidField);
    fields.enhancedLinkPorts = 0;
    fields.unloadedClockBits = 2;
    CHECK(encodeConfigArea(D::Lan9254, 0x88, fields, image).status == S::InvalidField);
    fields.unloadedClockBits = 0;
    fields.sync[1].drive = SyncDrive(4);
    CHECK(encodeConfigArea(D::Lan9254, 0x88, fields, image).status == S::InvalidField);
    CHECK(image == original);
}

void pins(D part) {
    // In package order, independently of the signal-indexed production map.
    struct Pin { Byte number, signal; };
    constexpr Pin small[]{{15,8},{16,7},{21,6},{22,5},{23,4},{26,11},{27,12},{28,13},
                          {29,10},{30,14},{31,15},{33,9},{36,0},{39,1},{40,2},{49,3}};
    constexpr Pin wide[]{{12,16},{13,17},{17,18},{18,19},{19,8},{20,7},{23,20},{24,21},
                         {25,22},{28,6},{29,5},{30,4},{33,11},{34,12},{35,13},{36,10},
                         {37,14},{38,15},{40,23},{41,9},{42,24},{44,25},{45,26},{46,27},
                         {47,28},{49,0},{52,1},{53,2},{62,3},{64,29},{65,30},{66,31}};
    const auto* map = part == D::Lan9254 ? wide : small;
    const unsigned count = part == D::Lan9254 ? 32 : 16;
    for (unsigned i = 0; i < count; ++i) CHECK(digitalPin(part, map[i].signal) == map[i].number);
    CHECK(!digitalPin(part, count) && !digitalPin(part, std::size_t(-1)) && !digitalPin(D{}, 0));
}

void firstLoad(D part, fixture::Map wiring, bool events) {
    fixture::ChipModel chip(wiring);
    ConfigArea fields;
    fields.pdiConfig = MicrochipSpiConfig{events, part != D::Lan9252, false, {0x13,0x24}};
    fields.enhancedLinkPorts = 3;
    fields.unloadedClockBits = 0x0C;
    fields.sync[1] = {SyncDrive::OpenSourceHigh, true, false};
    fields.pulseTicks = 0x3412;
    fields.stationAlias = 0x5678;
    fields.miLinkDetection = true;
    ConfigImage bytes{};
    const auto check = encodeConfigArea(part, wiring.pdi, fields, bytes);
    CHECK(check.ok() && check.unloadedClockBits == 12);
    ConfigImage other{4, 1};
    other[14] = configCrc(other);
    CHECK(!chip.initialSpiConfiguration(other) && chip.core[0x141] == 0);
    CHECK(bytes[1] == 0x3C && chip.initialSpiConfiguration(bytes));
    const auto& core = chip.core;
    CHECK(core[0x140] == wiring.pdi && core[0x141] == 0x30 && core[0x142] == 0 &&
          core[0x143] == 0x80 && core[0x510] == 6);
    CHECK(chip.interruptOutput == events);
    CHECK(core[0x150] == (part == D::Lan9252 ? 0 : events ? 6 : 2) && core[0x151] == 0x70 &&
          core[0x152] == 0x13 && core[0x153] == 0x24);
    CHECK(core[0x982] == 0x12 && core[0x983] == 0x34 && core[0x12] == 0x78 && core[0x13] == 0x56);
    CHECK(chip.bus.sessions == 0 && chip.log.empty());
}
#endif
} // namespace

int main() {
    for (D part : parts) {
        for (unsigned code = 0; code < 256; ++code) {
            const auto name = pdiName(part, Byte(code));
            CHECK((name != "undocumented" && name != "unloaded") == allowed(part, code));
#if defined(LAN925X_ENABLE_CONFIG_AREA) && LAN925X_ENABLE_CONFIG_AREA
            if (allowed(part, code)) {
                layouts(part, Byte(code));
            } else {
                ConfigArea fields;
                ConfigImage bytes{Byte(code)};
                bytes[14] = configCrc(bytes);
                CHECK(decodeConfigArea(part, Byte(code), bytes, fields).status == S::UnsupportedPdi);
                CHECK(encodeConfigArea(part, Byte(code), fields, bytes).status == S::UnsupportedPdi);
            }
#endif
        }
#if defined(LAN925X_ENABLE_CONFIG_AREA) && LAN925X_ENABLE_CONFIG_AREA
        images(part);
        pins(part);
#endif
    }
#if defined(LAN925X_ENABLE_CONFIG_AREA) && LAN925X_ENABLE_CONFIG_AREA
    firstLoad(D::Lan9252, fixture::compat52, false);
    for (bool events : {false, true}) {
        firstLoad(D::Lan9253, fixture::compat53, events);
        firstLoad(D::Lan9254, fixture::compat54, events);
        firstLoad(D::Lan9253, fixture::direct53, events);
        firstLoad(D::Lan9254, fixture::direct54, events);
    }
    vectors();
    refusals();
#endif
}
