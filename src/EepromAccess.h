#pragma once

#include "FieldAccess.h"

namespace lan925x::detail {

inline bool eepromCapacity(std::optional<std::uint8_t> size, std::uint32_t capacity) noexcept {
    return size == 1 ? capacity >= 64 && capacity <= 1024 :
           size == 2 && capacity >= 2048 && capacity <= 262144;
}

// Validate the entire register before selecting a DWORD of the read
// window or staging the only writable word at its base.
inline bool eepromField(const SpiProfile& p, EscRegister reg, WriteEffect effect,
                        unsigned window) noexcept {
    using E = EscRegister;
    using Write = WriteEffect;
    const auto rule = fieldRule(p.device, p.pdi, reg, 0);
    const auto& info = rule.field;
    const unsigned width = reg == E::EepromData ? window : reg == E::EepromAddress ? 4u :
                           reg == E::EepromControlStatus || reg == E::DlStatus ? 2u : 1u;
    if (info.path != RegisterPath::EscCsr || info.widthBytes != width ||
        info.address % width || info.address > 0x1000u - width) return false;
    if (effect != Write::Unavailable)
        return rule.writer == FieldOwner::Eeprom && info.writeEffect == effect;
    return rule.reader == (reg == E::DlStatus ? FieldOwner::Passive : FieldOwner::Eeprom) &&
           info.readEffect == ReadEffect::Observe;
}

} // namespace lan925x::detail
