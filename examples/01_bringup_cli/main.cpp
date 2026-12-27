#include "Lan925xCli.h"
#include "IrqModel.h"

#include <chrono>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {
using namespace lan925x;
using namespace lan925x::examples;

void output(void* context, std::string_view line) {
    auto* stream = static_cast<std::FILE*>(context);
    std::fwrite(line.data(), 1, line.size(), stream);
}

int console(std::FILE* input, std::FILE* out, Device part, fixture::Map map,
            std::string_view scenario, std::uint64_t boot) {
    fixture::IrqModel model(map);
    model.reset();
    const auto initial = model.generation;
    model.eeprom.resize(128);
    for (unsigned i = 0; i < 128; ++i) model.eeprom[i] = static_cast<fixture::Byte>(i);
    model.core[0x500] = 1;
    model.core[0xFFC] = 0xA5;
    model.core[0xFFD] = model.core[0xFFE] = model.core[0xFFF] = 0;
    const bool first = part == Device::Lan9252;
    const bool direct = map.pdi == 0x82;
    if (direct) model.hooks.observing = [&] { model.bus.advance(1); };
    Setup setup{{part, SpiPdi(map.pdi), 0x1234, 3, direct ? 10'000'000u : 40'000'000u, 40'000'000, true},
                first ? StartupBoard{0x5678,0,1} : StartupBoard{0x5678,0,1,0},
                true, false, true, true, true, true, 64};
    CaseBus bus;
    if (scenario == "busy") bus.active = true;
    else if (scenario == "release") model.fault(1).releaseAfter = 2;
    else if (scenario == "late") model.fault(direct ? 5 : 6).lateAfter = direct ? 6 : 7; // Cold PDI read or CSR launch.
    else if (scenario == "unwired") setup.pinsVerified = false;
    else if (scenario != "normal") return 2;

    FixtureCases owner(bus, Source::Model, model.port(), setup);
    Lan925xCli cli(owner, model.generation, boot, 1, output, out);
    for (int c = std::fgetc(input); c != EOF; c = std::fgetc(input)) {
        const auto scratch = model.generation == initial ? Range{0xFFC,4} : Range{};
        cli.feed(static_cast<char>(c), scratch);
        if (c == '\n') {
            if (std::fflush(out) || std::ferror(out)) return 1;
            model.log.clear(); // Bound transcript storage to one request.
        }
    }
    return std::ferror(input) ? 1 : 0;
}
} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) == -1 || _setmode(_fileno(stdout), _O_BINARY) == -1) return 1;
#endif
    const auto boot = static_cast<std::uint64_t>(std::chrono::system_clock::now().time_since_epoch().count());
    const std::string_view part = argc > 1 ? argv[1] : "9252";
    const std::string_view scenario = argc > 2 ? argv[2] : "normal";
    if (argc > 3) return 2;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (part == "9253-82") return console(stdin, stdout, Device::Lan9253, fixture::direct53, scenario, boot);
    if (part == "9254-82") return console(stdin, stdout, Device::Lan9254, fixture::direct54, scenario, boot);
#endif
    if (part == "9252") return console(stdin, stdout, Device::Lan9252, fixture::compat52, scenario, boot);
    if (part == "9253") return console(stdin, stdout, Device::Lan9253, fixture::compat53, scenario, boot);
    if (part == "9254") return console(stdin, stdout, Device::Lan9254, fixture::compat54, scenario, boot);
    return 2;
}
