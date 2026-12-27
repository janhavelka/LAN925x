#pragma once

#include "FixtureCases.h"
#include <LAN925x/Version.h>

#include <cstdio>

namespace lan925x::examples {

// One serialized line processor per owner. The sink consumes one whole
// line synchronously, including LF. No input bytes are echoed.
class Lan925xCli {
public:
    using Sink = void (*)(void*, std::string_view);
    static constexpr unsigned maxLine = 96, maxToken = 16;
#if defined(LAN925X_CLI_MAINTENANCE) && LAN925X_CLI_MAINTENANCE
    static constexpr bool maintenance = true;
#else
    static constexpr bool maintenance = false;
#endif

    Lan925xCli(FixtureCases& owner, std::uint32_t& generation, std::uint64_t boot,
               std::uint32_t firmware, Sink sink, void* context) noexcept
        : owner_(owner), generation_(generation), boot_(boot), firmware_(firmware),
          sink_(sink), context_(context) {}
    Lan925xCli(const Lan925xCli&) = delete;
    Lan925xCli& operator=(const Lan925xCli&) = delete;

    // Pass a fresh owner declaration only at LF if scratch is currently
    // initialized and reserved. A command cannot create this declaration.
    void feed(char ch, Range scratch = {}) noexcept {
        if (!sink_) return;
        if (ch != '\n') {
            if (size_ < sizeof line_) line_[size_++] = ch;
            else overflow_ = true;
            return;
        }
        if (!overflow_ && size_ && line_[size_-1] == '\r') --size_;
        process(scratch);
        size_ = 0;
        overflow_ = false;
    }

private:
    FixtureCases& owner_;
    std::uint32_t& generation_;
    std::uint64_t boot_;
    std::uint32_t firmware_;
    Sink sink_;
    void* context_;
    char line_[maxLine + 1]{}; // Optional CR
    unsigned size_{};
    bool overflow_{};
    std::uint32_t id_{}, last_{};

    static bool number(std::string_view token, std::uint32_t& out) noexcept {
        if (token.empty() || token.size() > maxToken) return false;
        std::uint32_t n{};
        for (char c : token) {
            if (c < '0' || c > '9') return false;
            const auto digit = static_cast<unsigned>(c - '0');
            if (n > (UINT32_MAX - digit) / 10) return false;
            n = n * 10 + digit;
        }
        out = n;
        return true;
    }

    template<class... Args>
    void emit(const char* format, Args... args) noexcept {
        char buf[384];
        const int prefix = std::snprintf(buf, sizeof buf, "%lu %llu ",
            static_cast<unsigned long>(id_), static_cast<unsigned long long>(boot_));
        const auto offset = static_cast<std::size_t>(prefix);
        const int n = std::snprintf(buf + offset, sizeof buf - offset, format, args...);
        if (n >= 0 && static_cast<std::size_t>(n) < sizeof buf - offset)
            sink_(context_, {buf, offset + static_cast<std::size_t>(n)});
    }

    void end(const char* result, std::uint32_t calls = 0) noexcept {
        emit("end %s generation=%lu calls=%lu\n", result, static_cast<unsigned long>(generation_),
             static_cast<unsigned long>(calls));
    }

    void version() noexcept {
        const auto& s = owner_.setup();
        const auto& p = s.profile;
        const auto& b = s.board;
        const auto part = capabilities(p.device) ? 9251u + unsigned(p.device) : 0u;
        const auto field = [](auto x) { return x ? int(*x) : -1; };
        emit("version firmware=%lu library=%s source=%s part=%u design=%d silicon=%d pdi=%u "
             "mode=%u hz=%lu limit=%lu external=%u addressBytes=%d words=%lu chipMode=%d "
             "spiConfig=%d maintenance=%u\n",
             static_cast<unsigned long>(firmware_), VERSION,
             owner_.source() == Source::Model ? "model" : owner_.source() == Source::Fixture ? "fixture" :
             owner_.source() == Source::Console ? "console" : "unknown",
             part, field(p.revision), field(b.siliconRevision), unsigned(p.pdi), unsigned(p.mode),
             static_cast<unsigned long>(p.clockHz), static_cast<unsigned long>(p.boardLimitHz),
             unsigned(p.externalEepromDefaults), field(b.addressBytes), static_cast<unsigned long>(s.eepromWords),
             field(b.chipMode), field(b.spiConfiguration), unsigned(maintenance));
        end("ok");
    }

    void selftest() noexcept {
        unsigned pass{}, fail{}, skip{};
        const auto test = [&](bool ok) { if (ok) ++pass; else ++fail; };
        const auto& s = owner_.setup();
        test(s.pinsVerified && !s.pinConflict && StartupRecipe(s.profile, s.board, 1).next().has_value());
        const auto cached = owner_.run("resources", Effect::Cached);
        test(cached.outcome == Outcome::Cached && cached.value && *cached.value && !cached.calls);
        for (const auto& c : cases) {
            const auto* selected = findCase(c.name, s.profile.pdi);
            test(selected && selected->pdi == s.profile.pdi && selected->id == c.id &&
                 c.name.size() <= maxToken && !c.expected.empty());
            if (c.effect != Effect::Cached) ++skip; // Never auto-run live cases.
        }
        emit("selftest pass=%u fail=%u skip=%u\n", pass, fail, skip);
        end(fail ? "failed" : "ok");
    }

    void report(const Record& r, const Samples& samples, unsigned count) noexcept {
        if (r.advanceGeneration) ++generation_;
        const auto& d = r.detail;
        const auto& o = d.open;
        if (d.operation != Operation::None) {
            emit("operation code=%u phase=%u offset=%lu tx=%lu rx=%lu native=%ld cleanup=%ld "
                 "late=%u effect=%u open=%u%u%u%u%u%u%u%u%u%u startGeneration=%lu maxCalls=%lu\n",
                 unsigned(d.code), unsigned(d.phase), static_cast<unsigned long>(d.offset),
                 static_cast<unsigned long>(d.sent), static_cast<unsigned long>(d.received),
                 static_cast<long>(d.nativeError), static_cast<long>(d.cleanupError),
                 unsigned(d.attempt.lateReturn()), unsigned(d.deviceEffectPossible),
                 unsigned(o.transferNotRetired), unsigned(o.busNotReleased), unsigned(o.csrCommandOutstanding),
                 unsigned(o.fifoEngineActive), unsigned(o.bufferPossiblyOpened), unsigned(o.writePossiblyCommitted),
                 unsigned(o.eepromClaimUnresolved), unsigned(o.eepromCommandOutstanding),
                 unsigned(o.miiClaimUnresolved), unsigned(o.miiCommandOutstanding),
                 static_cast<unsigned long>(r.generation), static_cast<unsigned long>(r.maxCalls));
            emit("progress esc=%ld cmd=%lld al=%u claim=%u address=%u command=%u release=%u "
                 "selectorsRestored=%u restore=%u original=%lld advance=%u case=%s index=%lu\n",
                 r.escAddress ? long(*r.escAddress) : -1L,
                 r.lastCommand ? static_cast<long long>(*r.lastCommand) : -1LL,
                 unsigned(r.controlRead), unsigned(r.claim), unsigned(r.addressWrite), unsigned(r.command),
                 unsigned(r.release), unsigned(r.selectorsRestored), unsigned(r.restore),
                 r.original ? static_cast<long long>(*r.original) : -1LL, unsigned(r.advanceGeneration),
                 r.test->name.data(), static_cast<unsigned long>(r.index));
        }
        if (r.reason != Reason::None) {
            constexpr const char* reasons[]{"none","unknown","unsupported","busy","stopped","declaration",
                "pins","equipment","range","effect","not-ready","generation","clock","operation","mismatch"};
            emit("reason %s\n", reasons[unsigned(r.reason)]);
        }
        if (r.outcome == Outcome::Cached || r.outcome == Outcome::Simulated ||
            r.outcome == Outcome::Measured || r.outcome == Outcome::Console) {
            for (unsigned i = 0; i < count; ++i) {
                const auto low = count == 1 ? *r.value : samples[i];
                const auto value = (static_cast<unsigned long long>(r.high) << 32) | low;
                emit("sample %u value=%llu windowBytes=%u\n", i, value, unsigned(r.bytes));
            }
        }
        constexpr const char* outcomes[]{"blocked","skipped","cached","simulated","measured","cancelled","failed","console"};
        end(outcomes[unsigned(r.outcome)], r.calls);
    }

    void process(Range scratch) noexcept {
        std::string_view tokens[4]{};
        unsigned n{};
        bool bad = overflow_ || size_ > maxLine;
        for (unsigned i = 0; i < size_;) {
            if (line_[i] == ' ' || line_[i] == '\t') { ++i; continue; }
            const auto start = i;
            while (i < size_ && line_[i] != ' ' && line_[i] != '\t') {
                if (line_[i] < '!' || line_[i] > '~') bad = true;
                ++i;
            }
            if (i - start > maxToken || n == 4) bad = true;
            // Never reserve a numeric prefix cut off by the input buffer.
            if (!n && overflow_ && i == size_) break;
            if (n < 4) tokens[n++] = {line_ + start, i - start};
        }
        id_ = 0;
        if (!number(tokens[0], id_) || !id_) return end("invalid");
        if (id_ <= last_) return end("stale");
        last_ = id_;
        if (bad || n < 2) return end("invalid");
        const auto cmd = tokens[1];
        if (n == 2 && cmd == "help") {
            emit("commands help version selftest probe validate field INDEX diagnostics phy INDEX "
                 "events clock eeprom WORD consume-al watch N stress N case NAME [CONFIRM] N=1..%u "
                 "progress=case,index\n",
                 unsigned(Samples{}.size()));
            for (const auto& c : cases) {
                const auto* selected = findCase(c.name, owner_.setup().profile.pdi);
                if (selected) emit("case %s effect=%u max=%u us=%lld\n", c.name.data(), unsigned(c.effect),
                                   selected->maxCalls, static_cast<long long>(c.budgetUs));
            }
            return end("ok");
        }
        if (n == 2 && cmd == "version") return version();
        if (n == 2 && cmd == "selftest") return selftest();

        std::string_view name;
        std::uint32_t index{}, count = 1;
        if (cmd == "case") {
            const auto* c = findCase(tokens[2], owner_.setup().profile.pdi);
            if (!c || c->effect == Effect::Consuming) return end("invalid");
            if (c->effect == Effect::Disruptive || c->effect == Effect::Reversible) {
                if (!maintenance || n != 4 || tokens[3] != "CONFIRM") return end("denied");
            } else if (n != 3) return end("invalid");
            name = c->name;
        } else if (cmd == "watch" || cmd == "stress") {
            if (n != 3 || !number(tokens[2], count) || !count || count > Samples{}.size())
                return end("invalid");
            name = cmd == "watch" ? "free-run" : "field";
        } else if (cmd == "field" || cmd == "phy" || cmd == "eeprom") {
            if (n != 3 || !number(tokens[2], index)) return end("invalid");
            name = cmd;
        } else if (n == 2 && (cmd == "probe" || cmd == "validate" || cmd == "diagnostics" ||
                              cmd == "events" || cmd == "clock" || cmd == "consume-al")) {
            name = cmd == "validate" ? "startup" : cmd;
        } else return end("invalid");

        const auto* c = findCase(name, owner_.setup().profile.pdi);
        if (!c) return end("invalid");
        Samples samples{};
        const auto r = owner_.run(name, c->effect, scratch, index, count, &samples);
        report(r, samples, count);
    }
};

} // namespace lan925x::examples
