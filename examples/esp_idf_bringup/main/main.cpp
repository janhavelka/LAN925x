#include <cstdio>

#ifdef LAN925X_BOARD_DECLARED
#include "Port.h"
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
#include <LAN925x/Controller.h>
#endif
#ifdef LAN925X_EXERCISER
#include "Exerciser.h"
#if LAN925X_CAMPAIGN
#if LAN925X_OPTION_CAMPAIGN
#include "OptionCampaign.h"
#else
#include "Campaign.h"
#endif
#endif
#include "esp_random.h"
#include "esp_rom_serial_output.h"
#endif
#if LAN925X_ENABLE_PARALLEL_BUS && (!defined(LAN925X_EXERCISER) || LAN925X_OPTION_CAMPAIGN)
#include "S3ParallelGpio.h"
#endif
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <cstdlib>

namespace {

// Exclusive SPI2 owner. No other devices, background traffic or DMA.
struct S3 {
    gpio_num_t cs{};
    bool selectHigh{};
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    gpio_num_t waitAck{};
    bool waitLevel() const { return gpio_get_level(waitAck) != 0; }
#endif
    spi_device_handle_t device{};
    spi_transaction_t transaction{};
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    spi_transaction_ext_t extended{};

    int begin(const bringup::LaneBoard& pins) {
        return begin(pins.spi,pins.sio2,pins.sio3);
    }
#endif
    std::size_t slots{};
    std::uint32_t generation{}; // Changed by the serialized owner only.

    lan925x::SpiObservation observe() const { return {esp_timer_get_time(), generation}; }
    void delayUs(unsigned us) const { esp_rom_delay_us(us); }
    int select(bool active) const { return gpio_set_level(cs, active == selectHigh); }

    int begin(const bringup::Board& pins, int sio2 = -1, int sio3 = -1) {
        cs = static_cast<gpio_num_t>(pins.cs);
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
        selectHigh = pins.beckhoff && pins.beckhoff->selectHigh;
#endif
        if (const int error = select(false)) return error; // Preload the output latch.
        gpio_config_t config{};
        config.pin_bit_mask = std::uint64_t{1} << pins.cs;
        config.mode = GPIO_MODE_OUTPUT;
        if (const int error = gpio_config(&config)) return error;
        delayUs(1);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        if (pins.waitAck >= 0) {
            waitAck = static_cast<gpio_num_t>(pins.waitAck);
            gpio_config_t input{};
            input.pin_bit_mask = std::uint64_t{1} << pins.waitAck;
            input.mode = GPIO_MODE_INPUT; // Board owns the strap and open-drain pull-up.
            if (const int error = gpio_config(&input)) return error;
        }
#endif

        spi_bus_config_t bus{};
        bus.sclk_io_num = pins.sck;
        bus.mosi_io_num = pins.mosi;
        bus.miso_io_num = pins.miso;
        bus.quadwp_io_num = sio2;
        bus.quadhd_io_num = sio3;
        // Let v6.1.1 detect the validated pins. Requesting QUAD overlaps
        // the OCTAL mask and would route native S3 pins a second time.
        bus.data4_io_num = bus.data5_io_num = bus.data6_io_num = bus.data7_io_num = -1;
        bus.max_transfer_sz = bringup::capacity;
        if (const int error = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_DISABLED)) return error;

        spi_device_interface_config_t settings{};
        settings.mode = pins.profile.mode;
        if (sio2 >= 0) settings.flags = SPI_DEVICE_HALFDUPLEX | SPI_DEVICE_NO_DUMMY;
        settings.clock_speed_hz = static_cast<int>(pins.profile.clockHz);
        settings.spics_io_num = -1;
        settings.queue_size = 1; // Required by add_device even for polling only.
        return spi_bus_add_device(SPI2_HOST, &settings, &device);
    }

    int frequencyKHz(int& actual) const { return spi_device_get_actual_freq(device, &actual); }
    int acquire() const { return spi_device_acquire_bus(device, portMAX_DELAY); }

    int start(const std::uint8_t* tx, std::uint8_t* rx, std::size_t n) {
        slots = n;
        transaction.length = transaction.rxlength = n * 8;
        transaction.tx_buffer = tx;
        transaction.rx_buffer = rx;
        const int error = spi_device_polling_start(device, &transaction, portMAX_DELAY);
        if (error) transaction = {};
        return error;
    }

#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    int startLane(const bringup::LaneStep& step, const std::uint8_t* tx, std::uint8_t* rx) {
        slots = step.slots();
        extended = {};
        extended.command_bits = 8;
        extended.address_bits = static_cast<std::uint8_t>(8 * step.addressBytes);
        auto& t = extended.base;
        t.flags = SPI_TRANS_VARIABLE_CMD | SPI_TRANS_VARIABLE_ADDR;
        if (step.width == 2) t.flags |= SPI_TRANS_MODE_DIO;
        if (step.width == 4) t.flags |= SPI_TRANS_MODE_QIO;
        if (step.wideCommand) t.flags |= SPI_TRANS_MULTILINE_CMD;
        if (step.wideAddress) t.flags |= SPI_TRANS_MULTILINE_ADDR;
        t.cmd = step.command;
        t.addr = step.address;
        t.tx_buffer = tx;
        t.rx_buffer = rx;
        if (rx) t.rxlength = step.dataBytes * 8;
        if (tx) t.length = step.dataBytes * 8;
        const int error = spi_device_polling_start(device,&t,portMAX_DELAY);
        if (error) extended = {};
        return error;
    }
#endif

    lan925x::SpiTransfer finish() {
        // A finite timeout would leave the descriptor live. With this SDK
        // and DMA off, only ESP_OK certifies completion after a start.
        if (spi_device_polling_end(device, portMAX_DELAY) != ESP_OK) std::abort();
        transaction = {};
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
        extended = {};
#endif
        return {slots, slots};
    }

    int release() const {
        spi_device_release_bus(device); // void in v6.1.1
        return ESP_OK;
    }
};

using S3Port = bringup::Port<S3>;
} // namespace

// Use the header selected by CMake even if main/ contains a private copy.
#include <BoardConfig.h>

namespace {

#ifdef LAN925X_EXERCISER
static_assert(CONFIG_ESP_MAIN_TASK_STACK_SIZE >= 24576, "Use the exerciser stack defaults");
#ifdef CONFIG_LIBC_NEWLIB_NANO_FORMAT
#error The fixture wire format requires 64-bit decimal conversion
#endif

using namespace bringup;
using namespace lan925x::examples;
using bringup::report;

std::uint8_t inputByte() {
    // The minimal SDK stdin converts CR into LF. Preserve raw bytes for
    // the shared parser so a bare CR can never dispatch a command.
    std::uint8_t c{};
    while (esp_rom_output_rx_one_char(&c)) vTaskDelay(1);
    return c;
}

Mode request() {
    char text[16];
    std::size_t n{};
    for (;;) {
        const auto c = inputByte();
        if (c == '\n') {
            if (n && text[n-1] == '\r') --n;
#if LAN925X_CAMPAIGN
            return std::string_view{text,n} == "campaign" ? Mode::Campaign : Mode::Offline;
#else
            return selectMode(&fixtureConfig, {text,n});
#endif
        }
        if (n == sizeof text) return Mode::Offline;
        text[n++] = static_cast<char>(c);
    }
}

#if !LAN925X_OPTION_CAMPAIGN
[[maybe_unused]] void console(S3& sdk, Port<S3>& owner) {
    std::uint64_t boot{};
    esp_fill_random(&boot, sizeof boot);
    if (!boot) return;
    CaseBus bus;
    FixtureCases cases(bus, Source::Fixture, owner.port(), fixtureConfig.setup());
    Lan925xCli cli(cases, sdk.generation, boot, fixtureConfig.firmware,
        [](void* context, std::string_view line) {
            if (std::fwrite(line.data(), 1, line.size(), stdout) != line.size() || std::fflush(stdout))
                static_cast<CaseBus*>(context)->stopped = true;
        }, &bus);
    while (!bus.stopped) {
        const auto c = inputByte();
        const auto prior = sdk.generation;
        Range scratch{};
#if LAN925X_CLI_MAINTENANCE
        if (!prior && c == '\n') scratch = reservedScratch();
#endif
        cli.feed(static_cast<char>(c), scratch);
        if (c == '\n') vTaskDelay(1);
        if (!bus.stopped && sdk.generation != prior && !owner.afterReset(sdk.generation)) return;
    }
}

struct Signals {
    portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
    TaskHandle_t task{};
    Edges pending{};
};

Signals signals;

void edge(void* sync) {
    BaseType_t higher = pdFALSE;
    portENTER_CRITICAL_ISR(&signals.lock);
    signals.pending.signal(sync != nullptr, esp_timer_get_time());
    portEXIT_CRITICAL_ISR(&signals.lock);
    vTaskNotifyGiveFromISR(signals.task, &higher);
    if (higher) portYIELD_FROM_ISR();
}

int listen(Input input, bool sync) {
    gpio_config_t config{};
    config.pin_bit_mask = std::uint64_t{1} << input.pin;
    config.mode = GPIO_MODE_INPUT;
    config.intr_type = input.activeHigh ? GPIO_INTR_POSEDGE : GPIO_INTR_NEGEDGE;
    if (const int error = gpio_config(&config)) return error;
    return gpio_isr_handler_add(static_cast<gpio_num_t>(input.pin), edge, sync ? &signals : nullptr);
}

bool asserted(Input input) {
    return bool(gpio_get_level(static_cast<gpio_num_t>(input.pin))) == input.activeHigh;
}

[[maybe_unused]] void report(const Observation& sample) {
    std::printf("generationChanged=%u invalidTime=%u deadlineReached=%u\n",
                unsigned(sample.generationChanged), unsigned(sample.invalidTime),
                unsigned(sample.deadlineReached));
}

[[maybe_unused]] void watch(Monitor<S3>& monitor, bool arm) {
    signals.task = xTaskGetCurrentTaskHandle();
    int error = gpio_install_isr_service(0);
    if (!error) error = listen(fixtureConfig.irq, false);
    if (!error) error = listen(fixtureConfig.sync, true);
    if (error) {
        std::printf("input init=%d\n", error);
        return;
    }
    if (arm) {
        const auto armed = monitor.arm();
        report(armed.sources);
        if (armed.sources.code != lan925x::OperationCode::Success) return;
        report(armed.gate);
        if (armed.gate.code != lan925x::OperationCode::Success) return;
    }
    WakeBurst burst;
    for (;;) {
        // Immediate first poll for levels asserted before registration.
        portENTER_CRITICAL(&signals.lock);
        const auto now = esp_timer_get_time();
        const auto batch = signals.pending.take();
        portEXIT_CRITICAL(&signals.lock);
        const auto d = monitor.service(batch, now, [](bool& irq, bool& sync) {
            irq = asserted(fixtureConfig.irq);
            sync = asserted(fixtureConfig.sync);
        });
        std::printf("irqISR=%lld syncISR=%lld edges=%lu owner=%lld firstCS=%lld passes=%u calls=%u "
                    "cleared=%u complete=%u\n",
                    static_cast<long long>(batch.irqUs), static_cast<long long>(batch.syncUs),
                    static_cast<unsigned long>(batch.count), static_cast<long long>(d.ownerUs),
                    static_cast<long long>(d.firstCsUs), d.passes, d.calls,
                    unsigned(d.timerCleared), unsigned(d.complete()));
        if (!d.complete()) {
            if (!d.inputs.valid()) report(d.inputs);
            else report(d.last);
            return;
        }
        std::printf("irq=%lx/%lx al=%lx/%lx levels=%u%u exhausted=%u\n",
                    static_cast<unsigned long>(d.initialIrq), static_cast<unsigned long>(d.residualIrq),
                    static_cast<unsigned long>(d.initialAl), static_cast<unsigned long>(d.residualAl),
                    unsigned(d.irqLevel), unsigned(d.syncLevel), unsigned(d.exhausted));
        if (std::fflush(stdout) || std::ferror(stdout)) return;
        // Pending edges bypass the wait. Otherwise also revisit residual
        // work at the next finite timeout, even with no change of level.
        constexpr auto ticks = pdMS_TO_TICKS(50);
        if (burst.pause(ulTaskNotifyTake(pdTRUE, ticks ? ticks : 1) != 0)) vTaskDelay(1);
    }
}

#endif

#if LAN925X_CAMPAIGN
#if !LAN925X_OPTION_CAMPAIGN
// One bounded notification experiment. Keep the task alive after registration
// even on failure. The supervisor owns isolation and the next boot.
void irqTrial(Port<S3>& owner, Trial t) {
    using namespace lan925x;
    Monitor<S3> monitor(owner,fixtureConfig);
    auto result = monitor.startup();
    if (result.code != OperationCode::Success) return report(result);
    if (t.a & irq::etherCat) {
        result = monitor.armControl(t.c == 3 ? +[] { esp_rom_delay_us(100); } : nullptr);
        if (result.code != OperationCode::Success) return report(result);
    }
    const auto armed = monitor.arm(t.a);
    if (armed.sources.code != OperationCode::Success) return report(armed.sources);
    if (armed.gate.code != OperationCode::Success) return report(armed.gate);
    signals.task = xTaskGetCurrentTaskHandle();
    if (gpio_install_isr_service(0)) return;
    if (t.c != 1 && listen(fixtureConfig.irq,false)) return;
    if (t.c == 2 && gpio_intr_disable(static_cast<gpio_num_t>(fixtureConfig.irq.pin))) return;
    if (t.b) {
        result = monitor.stimulus(true);
        if (result.code != OperationCode::Success) return report(result);
    }
    if (t.c == 1 || t.c == 2) {
        esp_rom_delay_us(1100);
        if (t.c == 1 && listen(fixtureConfig.irq,false)) return;
    }
    if (!t.c || t.c == 3) ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50) + 1);
    portENTER_CRITICAL(&signals.lock);
    const auto now = esp_timer_get_time();
    const auto batch = signals.pending.take();
    portEXIT_CRITICAL(&signals.lock);
    const auto d = monitor.service(batch,now,[](bool& irq, bool&) { irq = asserted(fixtureConfig.irq); });
    const auto rechecked = esp_timer_get_time();
    portENTER_CRITICAL(&signals.lock);
    const auto later = signals.pending.take();
    portEXIT_CRITICAL(&signals.lock);
    std::printf("irq %lld %lld %lld %lld %lu %u %u\n",
                static_cast<long long>(batch.irqUs), static_cast<long long>(now),
                static_cast<long long>(d.firstCsUs), static_cast<long long>(later.irqUs),
                static_cast<unsigned long>(batch.count + later.count), unsigned(d.complete()), d.passes);
    std::printf("sources %lu %lu %lu %lu %u %u %lld\n",
                static_cast<unsigned long>(d.initialIrq), static_cast<unsigned long>(d.initialAl),
                static_cast<unsigned long>(d.residualIrq), static_cast<unsigned long>(d.residualAl),
                unsigned(d.timerCleared), unsigned(d.exhausted), static_cast<long long>(rechecked));
    if (d.control) std::printf("control %u\n", unsigned(*d.control));
    if (!d.complete()) return report(d.last);
    report(t.b ? monitor.stimulus(false) : d.last);
}

#endif

unsigned campaignRequest(std::uint32_t firmware, std::uint64_t boot) {
    std::printf("campaign %s %lu %llu 0\n", campaignSeal,
                static_cast<unsigned long>(firmware), static_cast<unsigned long long>(boot));
    if (std::fflush(stdout) || std::ferror(stdout)) return 0;
    char text[64];
    std::size_t n{};
    const auto until = deadline(esp_timer_get_time(), 10000000);
    while (n < sizeof text && esp_timer_get_time() < until) {
        std::uint8_t c{};
        if (esp_rom_output_rx_one_char(&c)) {
            vTaskDelay(1);
        } else if (c == '\n') {
            return selectTrial({text,n}, firmware, boot, campaignTrials);
        } else {
            text[n++] = static_cast<char>(c);
        }
    }
    return 0;
}

#if !LAN925X_OPTION_CAMPAIGN
void campaignTrial(S3& sdk, Port<S3>& owner, unsigned number) {
    const auto trial = campaignTrials[number-1];
    std::printf("request %u\n", number);
    if (std::fflush(stdout) || std::ferror(stdout)) return;
    if (trial.action == Action::Monitor) return irqTrial(owner,trial);
#if LAN925X_BENCH_FRAME
    if (trial.action == Action::Launch || trial.action == Action::Extension) {
        Monitor<S3> monitor(owner, fixtureConfig);
        const auto m = monitor.benchLaunch(trial.action == Action::Launch);
        std::printf("bench %u %d %d\n", unsigned(m.complete), int(m.wire.nativeError), int(m.wire.cleanupError));
        report(m.validation);
        return;
    }
#endif
    const bool loaded = trial.action == Action::Probe && trial.a;
    if (loaded) {
        signals.task = xTaskGetCurrentTaskHandle();
        if (gpio_install_isr_service(0) || listen(fixtureConfig.sync,true)) return;
        // A finite CPU worker on the other core. Only the owner uses SPI2.
        if (xTaskCreatePinnedToCore([](void*) {
                esp_rom_delay_us(5000);
                vTaskDelete(nullptr);
            }, "capture", 2048, nullptr, 2, nullptr, 1) != pdPASS) return;
    }
    const auto outcome = campaign::execute(owner.port(),fixtureConfig,campaignSettings,trial,
        [](unsigned us) {
            if (us >= 100000) vTaskDelay(pdMS_TO_TICKS(us / 1000) + 1);
            else esp_rom_delay_us(us);
        }, [&](unsigned busUs, unsigned cpuUs) {
            // Reserve a competing slot without selecting any peripheral.
            if (cpuUs < busUs || sdk.acquire()) return false;
            esp_rom_delay_us(busUs);
            if (sdk.release()) return false;
            esp_rom_delay_us(cpuUs - busUs);
            return true;
        });
    if (loaded) {
        const auto pin = static_cast<gpio_num_t>(fixtureConfig.sync.pin);
        if (gpio_intr_disable(pin) || gpio_isr_handler_remove(pin)) return;
        portENTER_CRITICAL(&signals.lock);
        const auto batch = signals.pending.take();
        portEXIT_CRITICAL(&signals.lock);
        std::printf("load-edges %lu\n",static_cast<unsigned long>(batch.count));
    }
    report(outcome);
    if (trial.action == Action::Reset && (outcome.code == lan925x::OperationCode::Success ||
                                        outcome.deviceEffectPossible)) {
        ++sdk.generation;
        if (outcome.code != lan925x::OperationCode::Success || !owner.afterReset(sdk.generation)) return;
        std::printf("generation %lu\n", static_cast<unsigned long>(sdk.generation));
        Monitor<S3> monitor(owner,fixtureConfig);
        report(monitor.startup());
    }
}
#else
void optionalTrial(unsigned number) {
    using namespace lan925x;
    const auto t = campaignTrials[number-1];
    if (t.a == 18 || (t.a == 19 && (t.b == 8 || t.b == 9))) {
        std::printf("request %u\n",number);
#if LAN925X_ENABLE_BECKHOFF_SPI && !LAN925X_OPTION_HBI && !LAN925X_OPTION_LANES
        if (t.a == 18) return report(options::SilentPort{}.wrongInterface(optionBoard));
#endif
#if LAN925X_OPTION_EMULATION
        if (t.a == 19 && t.b == 8) {
            options::SilentPort control;
#if LAN925X_OPTION_HBI
            ParallelBinding binding(control.parallel(),optionBoard.profile);
            const EmulationPorts endpoints = EmulationParallelPorts{&binding,&binding,optionBoard.designRevision,
                                                                    control.change()};
#else
            const auto port = control.spi(optionBoard);
            const EmulationPorts endpoints = EmulationSpiPorts{port,port,optionBoard.profile,optionBoard.profile,
                                                               control.change(),2};
#endif
            return report(options::externalStraps(endpoints,optionStartup));
        }
#endif
        return report(OperationResult{}); // Stopped host.
    }
    const auto run = [&](Controller& chip, auto advanceGeneration) {
        std::printf("request %u\n",number);
        if (std::fflush(stdout) || std::ferror(stdout)) return;
        auto result = options::execute(chip,optionSettings,t,[] { return esp_timer_get_time(); },
                                       [](unsigned us) { esp_rom_delay_us(us); });
        if (t.a == 4 && result.code == OperationCode::Success) {
            // A completed reload revokes the old generation. Only a
            // confirmed release may advance the owner and start again.
            if (!advanceGeneration()) return;
            std::puts("generation 1");
            result = options::startup(chip,optionSettings,deadline(esp_timer_get_time(),60000),true);
        }
#if LAN925X_OPTION_HBI
        std::printf("parallel reset %u\n",unsigned(result.open.parallelResetRequired));
#endif
        report(result);
    };
#if LAN925X_OPTION_HBI
    static const std::uint32_t generation{};
    static S3ParallelGpio sdk(generation);
    static ParallelGpioPort<S3ParallelGpio> owner(sdk);
    const int error = owner.open(optionBoard);
    std::printf("HBI GPIO init=%d\n",error);
    if (error) return;
    ParallelBinding binding(owner.port(),optionBoard.profile);
#if LAN925X_OPTION_EMULATION
    const EmulationPorts endpoints = EmulationParallelPorts{&binding,&binding,optionBoard.designRevision,
        {nullptr,[](void*, bool, std::int64_t) { return OperationResult{OperationCode::Success}; }}};
    Controller chip(endpoints,optionStartup);
#else
    Controller chip(binding,optionBoard.designRevision,optionBoard.startup);
#endif
    run(chip,[] { return false; });
#else
    static S3 sdk;
    static S3Port owner(sdk);
    const int error = owner.open(optionBoard);
    std::printf("SPI2 init=%d actual=%d kHz\n",error,owner.actualKHz());
    if (error) return;
#if LAN925X_OPTION_LANES
    Controller chip(owner.lanePort(),optionBoard.format,optionBoard.spi.profile,optionBoard.startup);
#else
#if LAN925X_OPTION_EMULATION
    auto framing = optionBoard.profile;
    framing.externalEepromDefaults = false;
    const EmulationPorts endpoints = EmulationSpiPorts{owner.port(),owner.port(),framing,framing,
        {nullptr,[](void*, bool, std::int64_t) { return OperationResult{OperationCode::Success}; }},2};
    Controller chip(endpoints,optionStartup);
#else
    auto profile = optionBoard.profile;
#if LAN925X_ENABLE_DIRECT_RATES
    // Verify the reset defaults without reprogramming the dummy counts.
    if (t.a == 1 && t.c == 1) profile.setConfig = false;
#endif
    Controller chip(owner.port(),profile,optionStartup);
#endif
#if LAN925X_ENABLE_BECKHOFF_SPI && LAN925X_BENCH_FRAME
    if (t.a == 17) {
        const auto until = deadline(esp_timer_get_time(),60000);
        const auto initial = options::startup(chip,optionSettings,until,true);
        std::printf("request %u\n",number);
        if (initial.code != OperationCode::Success) return report(initial);
        const auto before = chip.readField(EscRegister::PdiErrorCount,until,4);
        if (before.detail.code != OperationCode::Success || !before.value) return report(before.detail);
        if (*before.value != 0) return report(OperationResult{OperationCode::ConfigurationMismatch});
        if (!chip.invalidate() || std::fflush(stdout) || std::ferror(stdout)) return;
        const std::uint8_t tx[] = {0x83,0x26,0x2C,0xFF,0,0,0};
        std::uint8_t rx[sizeof tx]{};
        const auto port = owner.port();
        const auto outcome = port.exchange(port.context,tx,rx,sizeof tx,until);
        if (outcome.nativeError || outcome.cleanupError || outcome.sent != sizeof tx ||
            outcome.received != sizeof tx || esp_timer_get_time() >= until) return;
        const auto validated = options::startup(chip,optionSettings,until,true);
        if (validated.code != OperationCode::Success) return report(validated);
        const auto count = chip.readField(EscRegister::PdiErrorCount,until,4);
        if (count.detail.code != OperationCode::Success || !count.value) return report(count.detail);
        const auto code = chip.readField(EscRegister::PdiErrorCode,until,4);
        if (code.detail.code != OperationCode::Success || !code.value) return report(code.detail);
        std::printf("termination %lu %lu %lu\n",static_cast<unsigned long>(*before.value),
                    static_cast<unsigned long>(*count.value),
                    static_cast<unsigned long>(*code.value));
        return report(code.detail);
    }
#endif
#endif
    run(chip,[&] { return owner.afterReset(++sdk.generation); });
#endif
}
#endif
#endif

void exercise() {
#if LAN925X_OPTION_CAMPAIGN
    if (!valid(optionBoard) || request() != Mode::Campaign) return;
    std::uint64_t boot{};
    esp_fill_random(&boot,sizeof boot);
    if (const auto number = campaignRequest(optionSettings.firmware,boot)) {
        optionalTrial(number);
    }
#else
    if (!admitted(&fixtureConfig)) return;
    const auto mode = request();
    if (mode == Mode::Offline) return;
#if LAN925X_CAMPAIGN
    std::uint64_t boot{};
    esp_fill_random(&boot, sizeof boot);
    if (!boot) return;
    if (mode != Mode::Campaign) return;
    const auto number = campaignRequest(fixtureConfig.firmware,boot);
    if (!number) return;
#endif
    static S3 sdk;
    static Port<S3> owner(sdk);
    const int error = owner.open(fixtureConfig.board);
    std::printf("SPI2 init=%d actual=%d kHz\n", error, owner.actualKHz());
    if (error) return;
#if LAN925X_CAMPAIGN
    campaignTrial(sdk,owner,number);
#else
    if (mode == Mode::Console) return console(sdk, owner);

    Monitor<S3> monitor(owner, fixtureConfig);
#if LAN925X_BENCH_FRAME
    if (mode == Mode::Bench) {
        const auto m = monitor.benchFrame(measurementFrame);
        std::printf("bench attempted=%u complete=%u clocks=%u tx=%u rx=%u native=%ld cleanup=%ld\n",
                    unsigned(m.attempted), unsigned(m.complete), unsigned(m.wire.clocks),
                    unsigned(m.wire.sent), unsigned(m.wire.received),
                    static_cast<long>(m.wire.nativeError), static_cast<long>(m.wire.cleanupError));
        report(m.timing);
        if (m.complete) {
            for (std::size_t i = 0; i < m.wire.received; ++i) std::printf("%02x", unsigned(m.rx[i]));
            std::puts("");
            report(m.validation);
        }
        return;
    }
#endif
    const auto startup = monitor.startup();
    report(startup);
    if (startup.code != lan925x::OperationCode::Success) return;
    watch(monitor, mode == Mode::Arm);
    // A handler may still refer to the owner, including after partial
    // registration. Park this task until independent recovery.
    for (;;) vTaskDelay(portMAX_DELAY);
#endif
#endif
}
#else
[[maybe_unused]] lan925x::ProbeResult probe(S3Port& owner, const bringup::Board& pins) {
    return lan925x::probeHost(pins.profile,owner.port(),esp_timer_get_time() + 2000,3);
}

#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
[[maybe_unused]] lan925x::ProbeResult probe(S3Port& owner, const bringup::LaneBoard& pins) {
    lan925x::Controller controller(owner.lanePort(),pins.format,pins.spi.profile,pins.startup);
    return controller.probeHost(esp_timer_get_time() + 2000,3);
}
#endif

void printProbe(const lan925x::ProbeResult& result) {
    std::printf("Host %s status=%u attempts=%u native=%d cleanup=%d\n",
                result.matched() ? "matched" : "unconfirmed",
                static_cast<unsigned>(result.status), static_cast<unsigned>(result.attempts),
                static_cast<int>(result.detail.nativeError),
                static_cast<int>(result.detail.cleanupError));
}

template<class BoardType>
void runProbe(const BoardType& pins) {
    static S3 sdk;
    static S3Port owner(sdk);
    const int error = owner.open(pins);
    std::printf("SPI2 init=%d actual=%d kHz\n", error, owner.actualKHz());
    if (!error) printProbe(probe(owner,pins));
}

#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
[[maybe_unused]] void runProbe(const bringup::ParallelBoard& pins) {
    static const std::uint32_t generation{}; // This one-shot app never resets the ESC.
    static bringup::S3ParallelGpio sdk(generation);
    static bringup::ParallelGpioPort<bringup::S3ParallelGpio> owner(sdk);
    const int error = owner.open(pins);
    std::printf("HBI GPIO init=%d\n", error);
    if (error) return;
    lan925x::ParallelBinding binding(owner.port(), pins.profile);
    lan925x::Controller controller(binding, pins.designRevision, pins.startup);
    // At most seven mapped DWORDs, four native cycles each at 200 us.
    printProbe(controller.probeHost(esp_timer_get_time() + 6000, 3));
}
#endif

bool requested() {
    std::puts("Enter probe for one read-only host identification.");
    constexpr char command[] = "probe";
    std::size_t pos = 0;
    for (;;) {
        const int c = std::getchar();
        if (c == EOF) {
            std::clearerr(stdin);
            vTaskDelay(1);
        } else if (c == '\r' || c == '\n') {
            return pos == sizeof(command) - 1;
        } else if (pos == sizeof(command) - 1 || c != command[pos]) {
            return false;
        } else {
            ++pos;
        }
    }
}

#endif
} // namespace
#endif

extern "C" void app_main() {
#ifdef LAN925X_EXERCISER
    exercise();
#if LAN925X_CAMPAIGN
    // ESP-IDF logs a return from app_main on the same one-shot console.
    std::fflush(stdout);
    for (;;) vTaskDelay(portMAX_DELAY);
#else
    return;
#endif
#elif defined(LAN925X_BOARD_DECLARED)
    if (bringup::valid(board) && requested()) {
        runProbe(board);
        return;
    }
#endif
    std::puts("Offline. No host probe.");
}
