#include <LAN925x/StartupRecipe.h>
#include "support/ChipModel.h"

#include <cstdio>
#include <vector>

namespace {
using namespace lan925x;
using namespace fixture;
using S = StartupStatus;
constexpr auto csr = RegisterPath::EscCsr;
unsigned failures{};

void check(bool ok, const char* message) {
    if (!ok) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", message);
    }
}

struct Part {
    Device device;
    Map map;

    SpiProfile profile() const {
        return {device, SpiPdi::Compatibility, 0x1234, 3, 40'000'000, 40'000'000, true};
    }

    StartupBoard board() const {
        StartupBoard b{0x5678, 0, 1};
        if (map.part != 0x9252) b.spiConfiguration = 0;
        return b;
    }
};

struct Sample {
    std::uint16_t address;
    Byte width;
    Word value;
    Word mask;
};
using Trace = std::vector<Sample>;

// Literal core offsets and masks, independent of registerInfo and the recipe.
Trace baseline(const Part& p) {
    ChipModel chip(p.map);
    const bool first = p.map.part == 0x9252;
    Trace fields{
        {0x140, 1, 0x80, 255}, {0x141, 1, 0, 0}, {0x150, 1, 0, 7},
        {0x110, 2, 1, 1}, {0x502, 2, first ? 0u : 64u, 0x98A0},
        {0, 1, 0xC0, 255}, {1, 1, first ? 2u : 3u, 255}, {2, 2, 0, 65535},
        {4, 1, first ? 3u : 8u, 255}, {5, 1, first ? 4u : 8u, 255},
        {6, 1, first ? 4u : 8u, 255}, {0xE00, 2, 0x5678, 65535},
        {0xE04, 2, first ? 0u : 0xC0u, first ? 7u : 0xEBu}
    };
    if (first) fields.erase(fields.begin() + 2);
    for (auto& f : fields) {
        Word value = chip.core[f.address];
        if (f.width == 2) value |= Word{chip.core[f.address + 1]} << 8;
        check(value == f.value, "loaded chip model against literal transcript");
        f.value = value;
    }
    return fields;
}

StartupResult replay(StartupRecipe recipe, const Trace& fields, bool verifyPlan = false) {
    for (const auto& f : fields) {
        const auto read = recipe.next();
        if (verifyPlan) {
            check(read && read->path == csr && read->address == f.address &&
                  read->widthBytes == f.width && read->mask == f.mask &&
                  read->expected == (f.value & f.mask), "exact read order, width and comparison");
        }
        const auto status = recipe.observe(csr, f.address, f.width, f.value);
        if (status != S::Pending) {
            check(!recipe.next(), "terminal state has no next read");
            break;
        }
    }
    return recipe.result();
}

void mutations(const Part& p, const Trace& trace) {
    const StartupRecipe fresh(p.profile(), p.board(), 1);
    const auto ok = replay(fresh, trace, true);
    check(ok.status == S::Matched && ok.deviceEmulation == false && ok.polls == 1 &&
          ok.straps == trace.back().value, "complete transcript");

    StartupRecipe prefix = fresh;
    for (std::size_t i = 0; i < trace.size(); ++i) {
        const auto& f = trace[i];
        check(prefix.result().status == S::Pending, "no truncated prefix succeeds");
        auto missing = trace;
        missing.erase(missing.begin() + static_cast<Trace::difference_type>(i));
        check(replay(fresh, missing).status != S::Matched, "missing observation");
        for (const auto extra : {7, 8, 0x150, 0xE02}) {
            if (extra == f.address) continue;
            auto bad = prefix;
            check(bad.observe(csr, static_cast<std::uint16_t>(extra), 1, 0) == S::InvalidSample &&
                  !bad.next(), "no extra read during validation");
        }
        auto bad = prefix;
        check(bad.observe(RegisterPath::System, f.address, f.width, f.value) == S::InvalidSample &&
              bad.observe(csr, f.address, f.width, f.value) == S::InvalidSample, "wrong space sticks");
        bad = prefix;
        check(bad.observe(csr, f.address, 4, f.value) == S::InvalidSample, "wrong width");
        bad = prefix;
        check(bad.observe(csr, f.address, f.width, 1u << (8 * f.width)) == S::InvalidSample,
              "unextracted high bits");
        for (Word bit = 1; bit < (1u << (8 * f.width)); bit <<= 1) {
            auto changed = trace;
            changed[i].value ^= bit;
            const auto r = replay(fresh, changed);
            if (bit & f.mask) {
                const bool busy = f.address == 0x502 && bit == 0x8000;
                check(r.status == (busy ? S::BusyLimit : S::Mismatch) &&
                      r.field.address == f.address && r.value == changed[i].value,
                      "every mandatory bit and raw failure");
            } else {
                check(r.status == S::Matched, "unrelated bit cannot veto");
                if (f.address == 0x141) check(r.deviceEmulation == (bit == 1), "device emulation");
                if (f.address == 0x502) check(r.eepromStatus == changed[i].value, "stale command error");
                if (f.address == 0xE04) check(r.straps == changed[i].value, "other straps reported");
            }
        }
        check(prefix.observe(csr, f.address, f.width, f.value) ==
              (i + 1 == trace.size() ? S::Matched : S::Pending), "only last observation completes");
    }
    check(prefix.observe(csr, 0x150, 1, 0) == S::InvalidSample, "no trailing fields");
}

void declarations(const Part& p, const Trace& trace) {
    const auto profile = p.profile();
    const auto board = p.board();
    const bool first = p.map.part == 0x9252;
    const auto invalid = [](SpiProfile spi, StartupBoard b, std::uint16_t limit = 1) {
        StartupRecipe recipe(spi, b, limit);
        check(!recipe.next() && recipe.observe(csr, 0x140, 1, 0x80) == S::InvalidDeclaration,
              "invalid declaration never starts");
    };
    invalid(profile, board, 0);
    auto spi = profile;
    spi.revision.reset();
    invalid(spi, board);
    spi = profile;
    spi.externalEepromDefaults = false;
    invalid(spi, board);
    spi = profile;
    spi.pdi = SpiPdi::Direct;
    invalid(spi, board);
    spi = profile;
    spi.device = Device{};
    invalid(spi, board);
    auto b = board;
    b.siliconRevision.reset();
    invalid(profile, b);
    b = board;
    b.chipMode.reset();
    invalid(profile, b);
    b.chipMode = 4;
    invalid(profile, b);
    b = board;
    b.addressBytes.reset();
    invalid(profile, b);
    b.addressBytes = 0;
    invalid(profile, b);
    b.addressBytes = 3;
    invalid(profile, b);
    b = board;
    if (first) b.spiConfiguration = 0;
    else b.spiConfiguration.reset();
    invalid(profile, b);
    b.spiConfiguration = 8;
    invalid(profile, b);

    for (Byte mode = 0; mode < 4; ++mode) {
        b = board;
        b.chipMode = mode;
        if (first && mode == 1) {
            invalid(profile, b);
            continue;
        }
        for (Byte size : {Byte{1}, Byte{2}}) {
            b.addressBytes = size;
            for (Byte config = 0; config < (first ? 1 : 8); ++config) {
                auto fields = trace;
                if (!first) b.spiConfiguration = config;
                for (auto& f : fields) {
                    if (f.address == 0x150) f.value = config;
                    if (f.address == 0x502 && size == 2) f.value |= 0x80;
                    if (f.address == 0xE04) {
                        f.value |= mode;
                        if (size == 2) f.value |= first ? 4u : 0x28u;
                    }
                }
                check(replay({profile, b, 1}, fields, true).status == S::Matched,
                      "valid strap, address size and SPI configuration");
            }
        }
    }
}

void polling(const Part& p, const Trace& trace) {
    const auto dl = p.map.part == 0x9252 ? 2u : 3u;
    auto fields = trace;
    fields[dl + 1].value |= 0x6000;
    fields.insert(fields.begin() + dl, {{0x110, 2, 0, 1}, {0x502, 2, 0x9F20, 0x98A0}});
    auto r = replay({p.profile(), p.board(), 2}, fields);
    check(r.status == S::Matched && r.polls == 2 && r.dlStatus == 1 &&
          r.eepromStatus == fields[dl + 3].value, "refresh pair on final allowed poll");
    auto skipped = fields;
    skipped.erase(skipped.begin() + dl + 2);
    r = replay({p.profile(), p.board(), 2}, skipped);
    check(r.status == S::InvalidSample && r.polls == 1 && r.field.address == 0x110 &&
          r.eepromStatus == 0x9F20, "busy requires another DL sample before EEPROM status");
    auto failed = fields;
    failed[dl + 2].value = 0;
    failed[dl + 3].value |= 0x0800;
    r = replay({p.profile(), p.board(), 3}, failed);
    check(r.status == S::Mismatch && r.polls == 2 && r.field.address == 0x110 &&
          r.value == 0 && r.dlStatus == 0 && r.eepromStatus == failed[dl + 3].value,
          "idle pair retains simultaneous DL and checksum failures");
    for (Word fault : {0x1000u, 0x0800u, 0x0020u, 0x0080u}) {
        auto stale = fields;
        stale[dl + 3].value |= fault;
        r = replay({p.profile(), p.board(), 3}, stale);
        check(r.status == S::Mismatch && r.polls == 2 && r.dlStatus == 1 &&
              r.eepromStatus == stale[dl + 3].value, "idle fault fails without extra poll");
    }
    StartupRecipe stalled(p.profile(), p.board(), 65535);
    for (unsigned i = 0; i < dl; ++i) {
        const auto f = fields[i];
        check(stalled.observe(csr, f.address, 1, f.value) == S::Pending, "advance to status");
    }
    for (unsigned i = 1; i <= 65535; ++i) {
        check(stalled.observe(csr, 0x110, 2, 0) == S::Pending &&
              stalled.observe(csr, 0x502, 2, 0x9F20) == (i == 65535 ? S::BusyLimit : S::Pending),
              "bounded busy even with load pending");
    }
    check(!stalled.next() && stalled.result().polls == 65535 && stalled.result().dlStatus == 0 &&
          stalled.result().eepromStatus == 0x9F20, "exhaustion retains both words");
}

void modes(const Part& p) {
    const bool first = p.map.part == 0x9252;
    const bool wide = p.map.part == 0x9254;
    for (unsigned i = 0; i < 256; ++i) {
        const bool known = i == 0 || i == 4 || i == 0x80 || (i >= 0x88 && i <= 0x8D) ||
                           (!first && (i == 5 || i == 0x82 || (i >= 0x90 && i <= 0x95))) ||
                           (wide && (i == 0x8E || i == 0x8F || i == 0x96 || i == 0x97));
        const auto name = pdiName(p.device, static_cast<Byte>(i));
        StartupRecipe recipe(p.profile(), p.board(), 1);
        check((name != "undocumented") == known && !name.empty() &&
              recipe.observe(csr, 0x140, 1, i) == (i == 0x80 ? S::Pending : S::Mismatch) &&
              recipe.result().pdi == name, "part-specific PDI diagnostic and admission");
    }
    check(pdiName(p.device, 0) == "unloaded" && pdiName(p.device, 4) == "digital I/O" &&
          (first || (pdiName(p.device, 5) == "Beckhoff SPI" &&
                     pdiName(p.device, 0x95) == "direct HBI indexed 16-bit")) &&
          (!wide || pdiName(p.device, 0x97) == "direct HBI demultiplexed 16-bit"),
          "named unloaded, digital, Beckhoff, indexed and demultiplexed modes");
}

void wrongImage(const Part& p, Trace fields) {
    // A LAN9252 SPI image with zero sub-configuration (CRC byte E9 for
    // 80 and thirteen zeros). Only the loaded fields enter the recipe.
    constexpr Byte area[]{0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xE9, 0};
    fields[0].value = area[0];
    fields[1].value = area[1];
    const bool first = p.map.part == 0x9252;
    if (!first) fields[2].value = area[2];
    auto b = p.board();
    const auto loaded = replay({p.profile(), b, 1}, fields);
    check(loaded.status == S::Matched && loaded.eepromStatus == (first ? 0 : 0x40),
          "clean image matches the intended 52 and indistinguishable loaded settings");
    if (first) return;
    b.spiConfiguration = 4;
    const auto r = replay({p.profile(), b, 1}, fields);
    check(r.status == S::Mismatch && r.field.address == 0x150 && r.value == 0 && !r.polls,
          "same PDI but missing event output on 53/54 fails before status polling");
}
} // namespace

int main() {
    for (const Part& p : {Part{Device::Lan9252, compat52}, Part{Device::Lan9253, compat53},
                          Part{Device::Lan9254, compat54}}) {
        const auto trace = baseline(p);
        declarations(p, trace);
        mutations(p, trace);
        polling(p, trace);
        modes(p);
        wrongImage(p, trace);
    }
    return failures ? 1 : 0;
}
