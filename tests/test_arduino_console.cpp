#include "Console.h"
#include "IrqModel.h"
#include "SpiVectors.h"

#include <cstdio>
#include <string>

namespace {
using namespace lan925x;
using fixture::Byte;
using fixture::Bytes;
unsigned failures{};
void check(bool good, const char* message) {
    if (!good && ++failures < 20) std::fprintf(stderr, "FAIL %s\n", message);
}

struct Part {
    Device device;
    fixture::Map map;
    bool direct() const { return map.pdi == 0x82; }
};
constexpr Part parts[]{{Device::Lan9252,fixture::compat52}, {Device::Lan9253,fixture::compat53},
                       {Device::Lan9254,fixture::compat54}};

arduino_cli::Declaration declaration(Part p, bool fast) {
    return {{{p.device,SpiPdi(p.map.pdi),0x1234,0,
              p.direct() ? 10'000'000u : fast ? 40'000'000u : 20'000'000u,
              40'000'000,true},12,11,13,10},
            p.device == Device::Lan9252 ? StartupBoard{0x5678,0,1} : StartupBoard{0x5678,0,1,0},
            64,41,true};
}

struct Fake {
    fixture::IrqModel chip;
    std::uint32_t& generation{chip.generation};
    std::string_view input;
    std::string output, trace;
    std::uint64_t boot{0x100000001ULL};
    int khz{}, frequencyError{}, releaseError{};
    bool shortWrite{};
    SpiTransfer transfer{};

    explicit Fake(Part p) : chip(p.map) {}
    std::uint64_t bootId() { trace += 'B'; return boot; }
    int begin(const bringup::Board& b) {
        trace += 'S';
        khz = static_cast<int>(b.profile.clockHz / 1000);
        return 0;
    }
    int frequencyKHz(int& actual) { trace += 'F'; actual = khz + frequencyError; return 0; }
    void beginSerial() { trace += 'U'; }
    int read() {
        if (input.empty()) return -1;
        const auto c = input.front();
        input.remove_prefix(1);
        return c;
    }
    std::size_t write(std::string_view line) {
        output.append(line);
        return line.size() - unsigned(shortWrite);
    }
    SpiObservation observe() const { return {chip.bus.nowUs,generation}; }
    int acquire() { trace += 'A'; return 0; }
    int select(bool active) {
        trace += active ? 'L' : 'H';
        return active ? 0 : releaseError;
    }
    void delayUs(unsigned us) { trace += '.'; chip.bus.advance(us); }
    int start(const Byte* tx, Byte* rx, std::size_t size) {
        trace += 'T';
        const auto port = chip.port();
        transfer = port.exchange(port.context,tx,rx,size,100000);
        chip.advanceTimers(1); // Distinguish consecutive FREE_RUN samples.
        return 0;
    }
    SpiTransfer finish() const { return transfer; }
    int release() { trace += 'R'; return 0; }
};

struct Rig {
    Fake io;
    arduino_cli::Console<Fake> app{io};
    explicit Rig(Part p) : io(p) {}
    void send(std::string_view input) {
        io.input = input;
        io.output.clear();
        for (unsigned i = 0; i < 16 && !io.input.empty(); ++i) app.poll();
    }
    bool has(std::string_view text) const { return io.output.find(text) != std::string::npos; }
};

void silent() {
    auto first = declaration(parts[0],false);
    first.startup.spiConfiguration = 0;
    check(!arduino_cli::admitted(&first), "LAN9252 must omit SPI configuration");
    for (int pin : {0,3,19,20,26,32,33,34,38,43,44,45,46,48}) {
        auto d = declaration(parts[2],false);
        d.board.miso = pin;
        check(!arduino_cli::admitted(&d), "absent or reserved header pin");
    }
    for (unsigned i = 0; i < 18; ++i) {
        auto d = declaration(parts[1],true);
        switch (i) {
        case 0: break; // Absent
        case 1: d.board.sck = d.board.mosi; break;
        case 2: d.board.miso = 24; break;
        case 3: d.board.cs = -1; break;
        case 4: d.board.mosi = 43; break;
        case 5: d.board.cs = 44; break;
        case 6: d.board.sck = 30; break;
        case 7: d.board.profile.pdi = SpiPdi::Direct; break;
        case 8: d.board.profile.revision.reset(); break;
        case 9: d.startup.siliconRevision.reset(); break;
        case 10: d.startup.spiConfiguration.reset(); break;
        case 11: d.board.profile.externalEepromDefaults = false; break;
        case 12: d.board.profile.boardLimitHz = 39'999'999; break;
        case 13: d.words = 2048; break;
        case 14: d.firmware = 0; break;
        case 15: d.wiringVerified = false; break;
        case 16: d.startup.chipMode.reset(); break;
        case 17: d.startup.addressBytes.reset(); break;
        }
        Rig r(parts[1]);
        r.app.begin(i ? &d : nullptr);
        r.send("1 probe\n");
        check(r.io.trace.empty() && r.io.output.empty() && r.io.input.size() == 8 &&
              r.io.chip.log.empty(), "no initialization or traffic");
    }
}

void run(Part p, bool fast) {
    const auto d = declaration(p,fast);
    Rig r(p);
    r.app.begin(&d);
    r.send("1 version\n2 selftest\n3 probe\r");
    check(r.io.trace == "BSFU" && r.io.chip.log.empty() && r.has("1 4294967297 version firmware=41") &&
          r.has("source=console") && r.has("fail=0") && !r.has("3 4294967297"), "silent through CR");
    r.send("\n");
    const auto id = (std::uint32_t{p.map.part} << 16) | 0x1234u;
    check(r.has("3 4294967297 sample 0 value=" + std::to_string(id) + " "), "probe ID and revision");
    check(r.has("end console generation=4 calls=3") && !r.has("measured") && !r.has("simulated") &&
          r.io.trace == "BSFUAL.T.H.RAL.T.H.RAL.T.H.R", "one CS per frame, console only");
    auto& log = r.io.chip.log;
    check(log.size() == 3, "three probe frames");
    const bool first = p.device == Device::Lan9252;
    for (std::size_t i = 0; i < log.size(); ++i) {
        const Byte offset = i == 0 ? 0x64 : i == 1 ? 0x74 : 0x50;
        Bytes frame{3,Byte(p.direct() ? 0x30 : 0),offset,0,0,0,0};
        if (fast) {
            frame = {11,0,offset,0,0,0,0,0};
            if (!first) frame.insert(frame.begin()+3,4);
        } else if (!first) frame.back() = 0xFF;
        check(log[i].requested == frame && log[i].miso.size() == frame.size() &&
              log[i].released && !log[i].launched && !log[i].coreWrite, "exact full duplex probe");
    }
    log.clear();
    r.send("4 validate\n");
    check(r.has("end console") && log.size() == (p.direct() ? 16u : first ? 51u : 55u), "validate controller");
    log.clear();
    r.send("5 case scratch CONFIRM\n6 consume-al\n7 phy 0\n8 eeprom 0\n9 case digital-reset CONFIRM\n");
    check(log.empty() && r.io.input.empty(), "no maintenance or peer grants");
    r.io.chip.freeRun = 123;
    r.send("10 watch 2\n10 watch 2\n");
    check(log.size() == 2 && r.has("10 4294967297 sample 0 value=123 windowBytes=0\n"
                                   "10 4294967297 sample 1 value=124 windowBytes=0\n"
                                   "10 4294967297 end console generation=4 calls=2\n"
                                   "10 4294967297 end stale generation=4 calls=0\n"),
          "ordered samples, no replay");
    log.clear();
    r.send("11 case resources\n");
    check(log.empty() && r.has("end cached generation=4 calls=0") && !r.has("end console"),
          "cached capacity is not a live observation");
    r.io.chip.fault(2).loseAfter = 1;
    r.send("12 watch 2\n13 probe\n");
    check(log.size() == 2 && r.has("end failed generation=4 calls=2") && !r.has("sample ") &&
          r.io.input == "13 probe\n", "lost second reply withholds both samples and stops the bus");

    for (unsigned i = 0; i < 5; ++i) {
        Rig f(p);
        if (i == 0) f.io.boot = 0;
        if (i == 1) f.io.frequencyError = -1;
        if (i == 2) f.io.shortWrite = true;
        if (i == 3) f.io.releaseError = -71;
        if (i == 4) f.io.chip.fault(1).lateAfter = 1;
        f.app.begin(&d);
        f.app.begin(&d);
        f.send("1 probe\n2 probe\n");
        check(f.io.chip.log.size() == (i < 2 ? 0u : i == 2 ? 3u : 1u) &&
              !f.io.input.empty() && !f.has("end console") && !f.has("sample "), "stop on failure");
        if (i == 3) check(f.has("cleanup=-71") && f.has("open=01"), "CS failure retained");
        if (i == 4) check(f.has("late=1") && f.has("end failed"), "late return retained");
    }
}
} // namespace

int main() {
    silent();
    for (auto part : parts) for (bool fast : {false,true}) run(part,fast);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto part : fixture::directParts<Part>) run(part,false);
#endif
    return failures ? 1 : 0;
}
