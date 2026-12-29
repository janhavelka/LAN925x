#if (defined(LAN925X_ENABLE_CONFIG_AREA) && LAN925X_ENABLE_CONFIG_AREA) || \
    (defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION)

#include "LAN925x/ConfigArea.h"
#include "LAN925x/StartupRecipe.h"

namespace lan925x {
namespace {
using Byte = std::uint8_t;
using Word = std::uint16_t;
using Status = ConfigStatus;

bool bit(unsigned value, unsigned position) noexcept {
    return (value & (1u << position)) != 0;
}

Word word(Byte low, Byte high) noexcept {
    return Word(low | (unsigned(high) << 8));
}

void put(ConfigImage& image, unsigned offset, Word value) noexcept {
    image[offset] = Byte(value);
    image[offset + 1] = Byte(value >> 8);
}

Byte pack(const SyncPinConfig& pin) noexcept {
    return Byte(unsigned(pin.drive) | (pin.syncOutput << 2) | (pin.mapToAlEvent << 3));
}

SyncPinConfig unpack(Byte value) noexcept {
    return {SyncDrive(value & 3), bit(value, 2), bit(value, 3)};
}

bool supported(Device device, Byte pdi) noexcept {
    // Share the startup matrix, excluding the unloaded reset value.
    return pdi != 0 && pdiName(device, pdi) != "undocumented";
}

// Tables 12-3 / 11-4 and the mode-specific definitions at 0150 and 0152.
// Validate the exact same bytes on both paths. Never mask a bad request into
// a valid one. 0141[3:2] are outside the EEPROM load, but inside the CRC.
ConfigCheck inspect(Device device, Byte pdi, const ConfigImage& image, Byte crc) noexcept {
    ConfigCheck result;
    result.expectedCrc = crc;
    result.unloadedClockBits = image[1] & 0x0C;
    if (!supported(device, pdi)) return result;
    if (image[0] != pdi) {
        result.status = Status::WrongPdi;
        return result;
    }
    result.hasHost = pdi != 4;
    const bool first = device == Device::Lan9252;
    auto& bad = result.reserved;
    bad[1] = image[1] & 0x80;
    const Byte mode = image[2];
    if (pdi == 4) {
        if ((mode >> 6) == 1) bad[2] = 0x40;
        if (bit(mode, 2)) bad[6] = image[6];
        if (bit(mode, 2) || device != Device::Lan9254) bad[7] = image[7];
    } else if (pdi == 0x80 || pdi == 0x82) {
        bad[2] = first ? mode : Byte(mode & 0xF8);
    } else if (pdi == 5) {
        bad[2] = mode & 0xCC;
    } else {
        // 53 p.320 and 54 p.342 exclude indexed HBI from BE polarity.
        const bool indexed = (pdi & 6) == 4;
        if (first) bad[2] = mode & 3;
        bad[6] = Byte(image[6] & (first ? 0xFF : indexed ? 0xFC : 0xF8));
        bad[7] = image[7];
    }
    bad[10] = Byte(image[10] & (first ? 0x7F : 0x3F));
    bad[11] = Byte(image[11] & (first ? 0x7F : 0x3F));
    bad[12] = image[12];
    bad[13] = image[13];
    bad[15] = image[15];
    result.status = image[14] == result.expectedCrc ? Status::Match : Status::BadChecksum;
    for (Byte mask : bad) {
        if (mask) result.status = Status::Reserved;
    }
    return result;
}

Status packInterface(Byte pdi, const ConfigArea& fields, ConfigImage& image) noexcept {
    const auto& layout = fields.pdiConfig;
    if (pdi == 4) {
        const auto* io = std::get_if<DigitalIoConfig>(&layout);
        if (!io) return Status::WrongLayout;
        if (unsigned(io->output) > 3 || unsigned(io->input) > 3) return Status::InvalidField;
        image[2] = Byte((unsigned(io->output) << 6) | (unsigned(io->input) << 4) |
                        (io->resetOnNextOutput << 3) | (io->bidirectional << 2) |
                        (io->outValidWatchdog << 1) | io->outValidActiveLow);
        put(image, 6, io->outputPairs);
    } else if (pdi == 0x80 || pdi == 0x82) {
        const auto* spi = std::get_if<MicrochipSpiConfig>(&layout);
        if (!spi) return Status::WrongLayout;
        image[2] = Byte((spi->eventStatus << 2) | (spi->waitActiveHigh << 1) | spi->waitOpenDrain);
        image[6] = spi->gpio.outputPairs;
        image[7] = spi->gpio.openDrainPairs;
    } else if (pdi == 5) {
        const auto* spi = std::get_if<BeckhoffSpiConfig>(&layout);
        if (!spi) return Status::WrongLayout;
        if (spi->mode > 3) return Status::InvalidField;
        image[2] = Byte((spi->lateSample << 5) | (spi->selectActiveHigh << 4) | spi->mode);
        image[6] = spi->gpio.outputPairs;
        image[7] = spi->gpio.openDrainPairs;
    } else {
        const auto* hbi = std::get_if<HbiConfig>(&layout);
        if (!hbi) return Status::WrongLayout;
        image[2] = Byte((hbi->qualifyAle << 7) | (hbi->directionEnable << 6) |
                        (hbi->selectActiveHigh << 5) | (hbi->invertRead << 4) |
                        (hbi->writeEnableActiveHigh << 3) | (hbi->aleActiveHigh << 2) |
                        (hbi->waitActiveHigh << 1) | hbi->waitOpenDrain);
        image[6] = Byte((hbi->byteEnableActiveHigh << 2) | (hbi->nonPostedWrite << 1) |
                        hbi->delayReadAck);
    }
    return Status::Match;
}
} // namespace

std::uint8_t configCrc(const ConfigImage& image) noexcept {
    Byte crc = 0xFF;
    for (unsigned i = 0; i < 14; ++i) {
        crc ^= image[i];
        for (unsigned j = 0; j < 8; ++j)
            crc = Byte((crc << 1) ^ ((crc & 0x80) ? 7 : 0));
    }
    return crc;
}

ConfigCheck encodeConfigArea(Device device, Byte pdi, const ConfigArea& fields,
                             ConfigImage& image) noexcept {
    if (!supported(device, pdi)) return {};
    if (fields.enhancedLinkPorts > 7 || (fields.unloadedClockBits & 0xF3) ||
        unsigned(fields.sync[0].drive) > 3 || unsigned(fields.sync[1].drive) > 3)
        return {Status::InvalidField};
    ConfigImage bytes{};
    const auto status = packInterface(pdi, fields, bytes);
    if (status != Status::Match) return {status};
    bytes[0] = pdi;
    bytes[1] = Byte((fields.enhancedLinkPorts << 4) | fields.unloadedClockBits |
                    (fields.enhancedLinkAll << 1) | fields.deviceEmulation);
    bytes[3] = Byte(pack(fields.sync[0]) | (pack(fields.sync[1]) << 4));
    put(bytes, 4, fields.pulseTicks);
    put(bytes, 8, fields.stationAlias);
    bytes[10] = Byte((fields.miWriteRegister9 << 7) | (fields.stateRunLed << 6));
    bytes[11] = Byte((fields.miLinkDetection << 7) | (fields.errLed << 6));
    bytes[14] = configCrc(bytes);
    const auto result = inspect(device, pdi, bytes, bytes[14]);
    if (result.ok()) image = bytes;
    return result;
}

ConfigCheck decodeConfigArea(Device device, Byte pdi, const ConfigImage& image,
                             ConfigArea& fields) noexcept {
    const auto result = inspect(device, pdi, image, configCrc(image));
    if (!result.ok()) return result;
    fields.deviceEmulation = bit(image[1], 0);
    fields.enhancedLinkAll = bit(image[1], 1);
    fields.enhancedLinkPorts = image[1] >> 4;
    fields.unloadedClockBits = result.unloadedClockBits;
    const Byte m = image[2];
    const Byte ext = image[6];
    if (pdi == 4) {
        fields.pdiConfig = DigitalIoConfig{DigitalOutput(m >> 6), DigitalInput((m >> 4) & 3),
            bit(m, 3), bit(m, 2), bit(m, 1), bit(m, 0), word(ext, image[7])};
    } else if (pdi == 0x80 || pdi == 0x82) {
        fields.pdiConfig = MicrochipSpiConfig{bit(m, 2), bit(m, 1), bit(m, 0), {ext, image[7]}};
    } else if (pdi == 5) {
        fields.pdiConfig = BeckhoffSpiConfig{bit(m, 5), bit(m, 4), Byte(m & 3), {ext, image[7]}};
    } else {
        fields.pdiConfig = HbiConfig{bit(m, 7), bit(m, 6), bit(m, 5), bit(m, 4), bit(m, 3),
            bit(m, 2), bit(m, 1), bit(m, 0), bit(ext, 2), bit(ext, 1), bit(ext, 0)};
    }
    fields.sync[0] = unpack(image[3]);
    fields.sync[1] = unpack(image[3] >> 4);
    fields.pulseTicks = word(image[4], image[5]);
    fields.stationAlias = word(image[8], image[9]);
    fields.miWriteRegister9 = bit(image[10], 7);
    fields.stateRunLed = bit(image[10], 6);
    fields.miLinkDetection = bit(image[11], 7);
    fields.errLed = bit(image[11], 6);
    return result;
}

ConfigCheck compareConfigArea(Device device, Byte pdi, const ConfigArea& expected,
                              const ConfigImage& image) noexcept {
    ConfigImage bytes{};
    auto result = encodeConfigArea(device, pdi, expected, bytes);
    if (!result.ok()) return result;
    result = inspect(device, pdi, image, configCrc(image));
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        result.differences[i] = bytes[i] ^ image[i];
        if (result.ok() && result.differences[i]) result.status = Status::Different;
    }
    return result;
}

std::optional<Byte> digitalPin(Device device, std::size_t signal) noexcept {
    // Digital I/O column of table 3-1 (also 3-2 for the 52 TQFP-EP).
    constexpr Byte small[]{36,39,40,49,23,22,21,16,15,33,29,26,27,28,30,31};
    constexpr Byte wide[]{49,52,53,62,30,29,28,20,19,41,36,33,34,35,37,38,
                          12,13,17,18,23,24,25,40,42,44,45,46,47,64,65,66};
    if (device == Device::Lan9254 && signal < 32) return wide[signal];
    if ((device == Device::Lan9252 || device == Device::Lan9253) && signal < 16)
        return small[signal];
    return std::nullopt;
}

} // namespace lan925x

#endif
