#pragma once

#include <LAN925x/Controller.h>

#include <array>
#include <cstdint>
#include <optional>

namespace portable {
using namespace lan925x;

// Synthetic two-port boards with a one-address-byte external EEPROM.
// Both managers are buffered. Reserve three copies of each image.
using Image = std::array<std::uint8_t, 112>;
inline constexpr ManagerSpan incoming{2, SmDirection::PdiRead, SmMode::Buffered, 0x1100, 112};
inline constexpr ManagerSpan outgoing{3, SmDirection::PdiWrite, SmMode::Buffered, 0x1250, 112};
inline constexpr std::uint32_t imageEvent = 1u << 10;
inline constexpr std::uint32_t activationEvent = 1u << 4;
inline constexpr std::int64_t budgetUs = 2'000;

struct Bus {
    bool stopped{}; // Shared by every chip on this physical bus.
};

struct Window {
    MappingResult status{};
    std::optional<MappingToken> token;
};

struct WakeResult {
    OperationResult detail{};
    std::optional<AlEvents> initial, residual;
    FifoResult transfer{};
    std::optional<Image> received;
};

// One serialized owner invokes each dispatch synchronously and exactly once.
// Keep ownership across Pending, including the gaps between dispatches.
template<class Dispatch>
class Client {
public:
    Client(Bus& bus, Dispatch dispatch, SpiPort port, Device part)
        : bus_(bus), dispatch_(dispatch),
          chip_(bounded(port), {part, SpiPdi::Compatibility, 0x1234, 3, 40'000'000, 40'000'000, true},
                part == Device::Lan9252 ? StartupBoard{0x5678, 0, 1} : StartupBoard{0x5678, 0, 1, 0}) {}

    CompatibilityResult startup(std::int64_t until) {
        Controller::Startup work(chip_);
        return run(work, [&] { return work.start(until, {2, 1, 1}); });
    }

    FieldResult readPdi(std::int64_t until) {
        Controller::FieldRead work(chip_);
        return run(work, [&] { return work.start(EscRegister::PdiControl, until, 1); });
    }

    EventRegisterResult routeEvents(std::int64_t until) {
        Controller::EventRegisters work(chip_);
        return run(work, [&] { return work.startMask(imageEvent | activationEvent, until, 1); });
    }

    EventRegisterResult readEvents(std::int64_t until) {
        Controller::EventRegisters work(chip_);
        auto result = run(work, [&] { return work.startPoll(until, 1); });
        if (result.al && (result.al->causes & activationEvent)) revoke();
        return result;
    }

    // The caller has separately checked enable, ownership and placement.
    // Keep the candidate private until the snapshot and mapping epoch agree.
    Window inspect(ManagerSpan expected, std::int64_t until) {
        if (bus_.stopped) return {};
        const auto candidate = dispatch_([&] { return chip_.bindMapping(expected); });
        Controller::Mappings work(chip_);
        Window w{};
        w.status = run(work, [&] { return work.startManager(expected.manager, until, 1); });
        if (w.status.manager) {
            const auto& span = w.status.manager->span;
            if (candidate && dispatch_([&] { return chip_.mappingValid(*candidate, span); }))
                w.token = candidate;
            else
                revoke();
        }
        return w;
    }

    // A mock interrupt only wakes the bus owner. A timer can request the same pass.
    WakeResult onWake(const MappingToken& token, bool permitted, std::int64_t until) {
        if (bus_.stopped) return {};
        Controller::EventPass pass(chip_);
        WakeResult r{};
        r.detail = run(pass, [&] { return pass.poll(until, 1); });
        r.initial = pass.initial();
        if (!r.initial) {
            revoke();
            return r;
        }
        Image scratch{};
        if (r.initial->causes & activationEvent) {
            revoke();
        } else if (permitted && (r.initial->causes & imageEvent)) {
            r.detail = run(pass, [&] {
                return pass.readImage(token, incoming, {scratch.data(), nullptr, scratch.size()}, permitted);
            });
            r.transfer = pass.image();
            if (!r.transfer.imageValid()) {
                revoke();
                return r;
            }
        }
        r.detail = run(pass, [&] { return pass.recheck(); });
        r.residual = pass.residual();
        // A refused recheck can leave the chip ready with an unseen remap.
        // The owner can also withdraw the image without setting an AL bit.
        if (!r.residual || (r.residual->causes & activationEvent)) revoke();
        else if (r.transfer.imageValid() && dispatch_([&] { return chip_.mappingValid(token, incoming); }))
            r.received = scratch;
        return r;
    }

    FifoResult send(const MappingToken& token, const Image& bytes, bool permitted, std::int64_t until) {
        Controller::BufferTransfer work(chip_, token, outgoing);
        return run(work, [&] {
            return work.startProcessImage({nullptr, bytes.data(), bytes.size()}, permitted, until, 1);
        });
    }

    DcResult timestamp(std::int64_t until) {
        Controller::DcRead work(chip_);
        return run(work, [&] { return work.start(DcSource::System, until, 1); });
    }

    DiagnosticResult snapshot(std::int64_t until) {
        Controller::Diagnostics work(chip_);
        return run(work, [&] { return work.startSnapshot(until, 1); });
    }

    void revoke() { dispatch_([&] { chip_.revokeMappings(); }); }
    bool notify(OwnerEvent event) { return dispatch_([&] { return chip_.notify(event); }); }

private:
    Bus& bus_;
    Dispatch dispatch_;
    Controller chip_;

    static SpiPort bounded(SpiPort port) {
        if (port.maxBytes > 64) port.maxBytes = 64;
        return port;
    }

    static const OperationResult& detail(const OperationResult& r) { return r; }

    template<class Result>
    static const OperationResult& detail(const Result& r) { return r.detail; }

    // The absolute deadline and poll counts belong to the original start.
    // A stopped bus declines even discovery without calling the port.
    template<class Work, class Start>
    auto run(Work& work, Start start) -> decltype(start()) {
        if (bus_.stopped) return {};
        auto result = dispatch_(start);
        while (detail(result).code == OperationCode::Pending)
            result = dispatch_([&] { return work.check(); });
        if (detail(result).open.busNotReleased) bus_.stopped = true;
        return result;
    }
};
} // namespace portable
