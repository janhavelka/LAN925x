#pragma once

#include "Lan925xCli.h"
#include "Port.h"

namespace arduino_cli {

struct Declaration {
    bringup::Board board;
    lan925x::StartupBoard startup;
    std::uint32_t words, firmware;
    bool wiringVerified;
};

inline bool admitted(const Declaration* config) {
    if (!config || !config->wiringVerified || !config->firmware || !bringup::valid(config->board))
        return false;
    const auto& b = config->board;
    for (int pin : {b.sck, b.mosi, b.miso, b.cs}) {
        // DevKitC-1 N8 headers only. Reserve straps, native USB, UART0
        // and both board revisions' LED connections.
        if ((pin >= 26 && pin <= 34) || pin == 0 || pin == 3 || pin == 45 || pin == 46 ||
            pin == 19 || pin == 20 || pin == 43 || pin == 44 || pin == 38 || pin == 48)
            return false;
    }
    const auto width = config->startup.addressBytes;
    const auto words = config->words;
    return ((width == 1 && words >= 64 && words <= 1024) ||
            (width == 2 && words >= 2048 && words <= 262144)) &&
           lan925x::StartupRecipe(b.profile, config->startup, 1).next().has_value();
}

// One owner per boot. No scratch, peer, reset isolation or management grants.
template<class Backend>
class Console {
public:
    explicit Console(Backend& backend) : io(backend), owner(io) {}

    void begin(const Declaration* config) {
        if (started) return;
        started = true;
        if (!admitted(config)) return;
        const auto boot = io.bootId();
        if (!boot || owner.open(config->board)) return;
        using namespace lan925x::examples;
        Setup setup{config->board.profile, config->startup, true};
        setup.eepromWords = config->words;
        cases.emplace(bus, Source::Console, owner.port(), setup);
        cli.emplace(*cases, io.generation, boot, config->firmware, write, this);
        io.beginSerial();
    }

    void poll() {
        if (!cli || bus.stopped) return;
        // Yield regularly even under sustained input. Preserve CR until LF.
        for (unsigned i = 0; i < 32; ++i) {
            const int c = io.read();
            if (c < 0) return;
            cli->feed(static_cast<char>(c));
            if (c == '\n') return;
        }
    }

private:
    Backend& io;
    bringup::Port<Backend> owner;
    bool started{}, outputFailed{};
    lan925x::examples::CaseBus bus;
    std::optional<lan925x::examples::FixtureCases> cases;
    std::optional<lan925x::examples::Lan925xCli> cli;

    static void write(void* context, std::string_view line) {
        auto& self = *static_cast<Console*>(context);
        if (!self.outputFailed && self.io.write(line) != line.size()) {
            self.outputFailed = true;
            self.bus.stopped = true;
        }
    }
};

} // namespace arduino_cli
