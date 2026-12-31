#include <LAN925x/Controller.h>

#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
#include "OptionCampaign.h"
#include "support/ChipModel.h"
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
#include "support/ParallelModel.h"
#endif
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
#include "support/BeckhoffModel.h"
#endif

#include <cstdio>

namespace {
using namespace fixture;
using namespace lan925x;
using Code = OperationCode;
using ErrorBit = EepromEmulatedError;
using Work = Controller::EepromEmulation;
constexpr std::int64_t deadline = 100'000;
unsigned failures{};
void check(bool pass, const char* message) {
    if (!pass && ++failures < 30) std::fprintf(stderr, "%s\n", message);
}

SpiProfile profile(Device device) {
    return {device,SpiPdi::Compatibility,0x1234,0,20'000'000,20'000'000,false};
}

struct Model {
    ChipModel local;
    ChipModel& chip;
    Bytes captured;
    unsigned answers{};
    bool loading{true};
    Word ack{};
    std::optional<std::int64_t> tail;
    bool trackTail{};
    explicit Model(Map map, ChipModel* external = nullptr) : local(map), chip(external ? *external : local) {
        chip.core[0x502] = 0x60; // Eight-byte interface, EEPROM emulated.
        chip.core[0x503] = 0x10;
        chip.core[0xE04] = 4;    // EE_EMUL 000, EEPROM emulation indication.
        chip.core[0x141] = 1;    // Independent Device Emulation flag.
        chip.hooks.core = [&](std::uint16_t address, std::size_t size, bool write, Word& value) {
            if (!(chip.core[0x503] & 0x80)) return false;
            if (!write) {
                if ((address == 0x504 || address == 0x506) && size == 2) {
                    value = chip.core[address] | (Word{chip.core[address+1]} << 8);
                    return true;
                }
                if (address != 0x508 || size != 2 || (chip.core[0x503] & 7) != 2) return false;
                value = chip.core[0x508] | (Word{chip.core[0x509]} << 8);
                return true;
            }
            if (address >= 0x508 && address + size <= 0x510) {
                for (unsigned i = 0; i < size; ++i) chip.core[address + i] = static_cast<Byte>(value >> (8 * i));
                if (trackTail && chip.core[0x504] == 4 && address + size == 0x510)
                    tail = chip.bus.nowUs;
                return true;
            }
            if (address != 0x502 || size != 2 || (value & 0xD0FF) ||
                (value >> 8 & 7) != (chip.core[0x503] & 7)) return false;
            ack = value;
            ++answers;
            captured.assign(chip.core.begin() + 0x508, chip.core.begin() + 0x510);
            chip.core[0x220] &= 0xDF;
            chip.core[0x503] = static_cast<Byte>((value >> 8 & 0x28) | (loading ? 0x10 : 0));
            return true;
        };
    }
    SpiPort port() {
        return {this, 64, [](void* context) {
                    auto& chip = static_cast<Model*>(context)->chip;
                    const auto port = chip.port();
                    return port.observe(port.context);
                }, [](void* context, const Byte* tx, Byte* rx, std::size_t count, std::int64_t end) {
                    auto& model = *static_cast<Model*>(context);
                    const auto port = model.chip.port();
                    auto transfer = port.exchange(port.context,tx,rx,count,end);
                    if (model.trackTail && !model.tail && model.chip.core[0x504] == 4 &&
                        count == 7 && std::equal(tx,tx+7,Bytes{2,3,4,12,5,4,0x80}.begin())) {
                        Session completed;
                        model.chip.advanceCsr(completed);
                    }
                    if (model.loading && count == 7 && tx[0] == 3 && tx[1] == 0 && tx[2] == 0x74) {
                        check(false,"READY read before modeled configuration load finished");
                        std::fill_n(rx + 3, 4, Byte{0});
                    }
                    return transfer;
                }};
    }
    void request(Byte cmd, Word word, Word data = 0) {
        chip.core[0x220] |= 0x20;
        chip.core[0x503] = static_cast<Byte>(0x80 | (loading ? 0x10 : 0) | cmd);
        for (unsigned i = 0; i < 4; ++i) chip.core[0x504 + i] = static_cast<Byte>(word >> (8 * i));
        chip.core[0x508] = static_cast<Byte>(data);
        chip.core[0x509] = static_cast<Byte>(data >> 8);
    }
    void loaded() {
        loading = false;
        chip.core[0x503] &= 0xEF;
    }
};

constexpr StartupBoard board{0x5678,0,std::nullopt,0,0};

// Script a peer independently of the dispatcher. Advance only after an
// actual acknowledgement. Read back the entire DATA register each time.
void campaignEmulation(Device device, Map map) {
    ConfigImage config{};
    ConfigArea fields{};
    fields.pdiConfig = MicrochipSpiConfig{};
    check(encodeConfigArea(device,0x80,fields,config).ok(), "campaign configuration");
    Bytes image(128);
    std::copy(config.begin(),config.end(),image.begin());
    for (unsigned i = 32; i < 40; ++i) image[i] = Byte(i);
    const bringup::options::Settings settings{1,4,64,0,0,0,PinPackage::Qfn64,0,0,image.data()};
    for (unsigned stage = 0; stage <= 8; ++stage) {
        Model m(map);
        m.chip.core[0x141] = 0;
        Controller owner(m.port(),profile(device),board);
        unsigned seen{};
        bool peer{};
        m.request(4,0);
        m.chip.hooks.observing = [&] {
            if (seen == m.answers) return;
            ++seen;
            if (!peer || stage == 3) {
                const auto at = image.begin() + (seen % 2 ? 0 : 8);
                check(m.ack == 0x400 && m.captured == Bytes(at,at+8), "complete bootstrap or reload fragment");
                if (seen % 2) m.request(4,4);
                else m.loaded();
            } else if (stage == 1) {
                check(m.ack == 0x100 && m.captured == Bytes(image.begin()+32,image.begin()+40),
                      "all eight peer read bytes");
            } else check(m.ack == (stage == 2 ? 0x200u : 0x900u), "peer write or checksum answer");
        };
        auto wait = [&](unsigned us) {
            m.chip.bus.advance(us);
            if (us == 100 && seen == 2 && !peer && stage >= 1 && stage <= 5) {
                peer = true;
                m.loading = stage == 3;
                m.request(stage == 3 ? 4 : stage == 2 ? 2 : 1,stage == 3 ? 0 : 16,0x5aa5);
            }
            if (stage == 6 && us == 1000) ++m.chip.generation;
        };
        const auto result = bringup::options::execute(owner,settings,{bringup::Action::Option,19,stage,0},
            [&] { return m.chip.bus.nowUs; },wait);
        m.chip.hooks.observing();
        const unsigned expected[]{2,3,3,4,2,3,1,2,0};
        const auto code = stage == 4 ? Code::Deadline : stage == 6 ? Code::Invalidated :
                          stage == 8 ? Code::InvalidRequest : Code::Success;
        check(result.code == code && seen == expected[stage] && m.answers == seen &&
              (stage != 8 || m.chip.log.empty()), "campaign service stops at the expected peer answer");
    }
}

EepromEmulationResult run(Model& m, Work& op, EepromEmulationResult r) {
    for (unsigned i = 0; i < 64 && r.detail.code == Code::Pending; ++i) {
        const auto count = m.chip.log.size();
        if (r.checkAfterUs) {
            r = op.check();
            check(r.detail.code == Code::Pending && m.chip.log.size() == count,
                  "an early check emits no CSR poll during the data-write gap");
            if (r.checkAfterUs) m.chip.bus.nowUs = *r.checkAfterUs;
        }
        r = op.check();
        check(m.chip.log.size() - count <= 3, "at most three CS sessions per step");
    }
    check(r.detail.code != Code::Pending,"bounded service");
    return r;
}

void bootAndRuntime(Device device, Map map) {
    Model m(map);
    Controller owner(m.port(),profile(device),board);
    Work service(owner);
    check(!probeHost(profile(device),m.chip.port(),deadline,2).matched() &&
          !owner.probeHost(deadline,2).matched() && owner.startup(deadline,{2,2,2}).detail.code == Code::NotReady &&
          m.chip.log.empty(),"external probe and premature startup stay silent");
    ConfigImage image{};
    ConfigArea fields{};
    fields.deviceEmulation = true;
    fields.pdiConfig = MicrochipSpiConfig{};
    fields.stationAlias = 0xABCD;
    check(encodeConfigArea(device,0x80,fields,image).ok(), "valid synthetic configuration");
    const Bytes initial(image.begin(),image.begin()+8), second(image.begin()+8,image.end());
    for (const auto* data : {&initial,&second}) {
        const Word address = data == &initial ? 0u : 4u;
        m.request(4,address);
        const auto poll = run(m, service, service.poll(deadline,4));
        check(poll.detail.code == Code::Success && poll.request && poll.request->wordAddress == address &&
              poll.request->command == EepromEmulatedCommand::Reload && !poll.request->writeWord,
              "initial load exposes one four-word request at a time");
        const auto supply = run(m, service, service.supplyConfiguration(image));
        check(supply.detail.code == Code::Success && supply.suppliedBytes == 8 && !m.chip.core[0x500],
              "supply all eight bytes without claiming the external EEPROM controller");
        check(run(m, service, service.finish()).detail.code == Code::Success && m.ack == 0x400 &&
              m.captured == *data && !m.chip.core[0x220],"one acknowledgement transfers this half");
    }
    check(!m.chip.log.empty() && m.chip.log[0].requested == Bytes{3,0,0x64,0,0,0,255},
          "BYTE_TEST is the first frame and uses reset compatibility framing");
    m.loaded();
    const auto idle = run(m, service, service.poll(deadline,4));
    check(idle.detail.code == Code::Success && !idle.request,"check emulation loaded with no pending request");
    const auto startup = owner.startup(deadline,{2,2,2});
    check(startup.detail.code == Code::Success && startup.validation.deviceEmulation == true &&
          startup.validation.eepromStatus == 0x60 && owner.state() == AccessState::Ready,
          "normal startup observes READY and independently reports 0141 device emulation");
    Controller::EepromRead external(owner);
    const auto before = m.chip.log.size();
    check(external.start(0,64,deadline,2,2).detail.code == Code::InvalidRequest && m.chip.log.size() == before,
          "external EEPROM operations remain unavailable on the emulated binding");

    m.request(1,0x12345678);
    const auto read = run(m, service, service.poll(deadline,4));
    check(read.request && read.request->wordAddress == 0x12345678 && !read.request->writeWord,
          "runtime read exposes the full word address");
    check(run(m, service, service.supply(initial.data(),3)).suppliedBytes == 3 &&
          run(m, service, service.supply(initial.data()+3,5)).suppliedBytes == 8 &&
          run(m, service, service.finish()).detail.code == Code::Success && m.captured == initial && m.ack == 0x100,
          "unaligned portions preserve the exact eight bytes and read command");
    m.request(2,0x2F,0xBEEF);
    const auto writeStart = m.chip.log.size();
    const auto write = run(m, service, service.poll(deadline,4));
    check(write.request && write.request->writeWord == 0xBEEF &&
          run(m, service, service.finish(ErrorBit::Both)).detail.code == Code::Success && m.ack == 0x2A00,
          "runtime write exposes the little-endian word and allows only the two error bits");
    const std::vector<Bytes> expected{
        {2,3,4,0x20,2,4,0xC0}, {2,3,4,2,5,2,0xC0}, {2,3,4,4,5,4,0xC0},
        {2,3,4,8,5,2,0xC0}, {2,3,4,2,5,2,0xC0}, {2,3,4,2,5,2,0x80}
    };
    std::vector<Bytes> commands;
    for (auto i = writeStart; i < m.chip.log.size(); ++i) {
        const auto& frame = m.chip.log[i];
        if (frame.requested[0] == 2 && frame.requested[2] == 4) commands.push_back(frame.requested);
        check(frame.released && frame.reported.received == 7, "each write-service frame receives seven bytes");
    }
    check(commands == expected && m.chip.log.size() - writeStart == 24,
          "write service polls event, status, address, word and fresh status before the exact acknowledgement");

    m.loading = true;
    for (const auto* data : {&initial,&second}) {
        m.request(4,data == &initial ? 0u : 4u);
        check(run(m,service,service.poll(deadline,4)).request.has_value() &&
              run(m,service,service.supplyConfiguration(image)).suppliedBytes == 8 &&
              run(m,service,service.finish()).detail.code == Code::Success && m.captured == *data,
              "runtime reload uses the same service for both halves");
    }
    check(owner.state() == AccessState::Closed && m.answers == 6,"reload closes the old startup epoch");
    m.loaded();
    m.chip.core[0x141] = 0;
    check(run(m,service,service.poll(deadline,4)).detail.code == Code::Success,"reload returns to idle");
    const auto reloaded = owner.startup(deadline,{2,2,2});
    check(reloaded.detail.code == Code::Success && reloaded.validation.deviceEmulation == false &&
          reloaded.validation.eepromStatus == 0x60,"fresh startup distinguishes the two emulation bits");

    unsigned dataLaunches{}, ackLaunches{};
    for (const auto& frame : m.chip.log) {
        const auto& tx = frame.requested;
        if (tx == Bytes{2,3,4,8,5,4,0x80} || tx == Bytes{2,3,4,12,5,4,0x80}) ++dataLaunches;
        if (tx == Bytes{2,3,4,2,5,2,0x80}) ++ackLaunches;
    }
    check(dataLaunches >= 8 && ackLaunches == m.answers && m.chip.bus.sessions == m.chip.log.size(),
          "literal CSR DATA and completion launch bytes, with one CS each");
}

void refusals(Device device, Map map) {
    Model m(map);
    unsigned samples{};
    m.chip.hooks.observing = [&] { ++samples; };
    for (unsigned scenario = 0; scenario < 9; ++scenario) {
        auto p = profile(scenario == 0 ? Device::Lan9252 : device);
        auto b = board;
        if (scenario >= 1 && scenario <= 7) b.emulationSelector = static_cast<Byte>(scenario);
        if (scenario == 8) { p.externalEepromDefaults = true; b.addressBytes = 1; }
        Controller bad(m.port(),p,b);
        Work service(bad);
        check(service.poll(deadline,4).detail.code == Code::InvalidRequest &&
              bad.startup(deadline,{2,2,2}).detail.code == Code::InvalidRequest && samples == 0 && m.chip.log.empty(),
              "unsupported part, selector or mixed external declaration takes no samples or CS");
    }
    Controller owner(m.port(),profile(device),board);
    Work service(owner);
    m.request(3,0);
    const auto bad = run(m,service,service.poll(deadline,4));
    check(bad.detail.code == Code::InvalidRequest && !bad.request && !m.answers,"unknown command receives no response");
    m.request(2,0,4);
    check(run(m,service,service.poll(deadline,4)).request.has_value(),"obtain busy write request");
    m.chip.core[0x503] = 0x10;
    const auto tooLate = run(m,service,service.finish(ErrorBit::Checksum));
    check(tooLate.detail.code == Code::Invalidated && !m.answers,"error acknowledgement is refused when busy clears");
    m.loaded();
    m.request(1,9);
    check(run(m,service,service.poll(deadline,4)).request.has_value(),"obtain request before generation changes");
    const Bytes data{1,2,3,4,5,6,7,8};
    auto stage = service.supply(data.data(),8);
    while (stage.detail.code == Code::Pending && !stage.checkAfterUs) stage = service.check();
    ++m.chip.generation;
    const auto reset = service.check();
    check(reset.detail.code == Code::Invalidated && reset.detail.attempt.generationChanged &&
          reset.detail.open.writePossiblyCommitted && reset.detail.open.csrCommandOutstanding && !m.answers,
          "generation change after launch preserves the possible write and suppresses acknowledgement");
}

void missingAnswer(Device device, Map map) {
    Model m(map), peer(map);
    Controller owner(m.port(),profile(device),board), other(peer.port(),profile(device),board);
    m.request(4,0);
    {
        Work service(owner), independent(other);
        const auto pending = run(m,service,service.poll(deadline,4));
        check(pending.request && (m.chip.core[0x503] & 0x80) &&
              service.finish().detail.code == Code::InvalidRequest &&
              other.state() == AccessState::Closed, "missing data cannot finish the command");
        peer.request(2,3,0x1111);
        check(run(peer,independent,independent.poll(deadline,4)).request.has_value() &&
              run(peer,independent,independent.finish()).detail.code == Code::Success,
              "second controller can answer independently");
        const auto before = m.chip.log.size();
        check(service.check().detail.code == Code::Pending && m.chip.log.size() == before,
              "waiting for the caller does not clock the bus");
        m.chip.bus.nowUs = deadline;
        const auto expired = service.check();
        check(expired.detail.code == Code::Deadline && expired.detail.attempt.deadlineReached &&
              expired.detail.attempt.deadlineAfterReturn && !expired.detail.attempt.lateReturn() &&
              expired.detail.open.eepromCommandOutstanding && !expired.detail.open.csrCommandOutstanding &&
              !expired.request && m.chip.log.size() == before && owner.state() != AccessState::Validating,
              "missing answer expires and releases the session with the chip request outstanding");
    }
    check(!m.answers && m.chip.core[0x220] == 0x20 && owner.state() != AccessState::Ready,
          "abandoning a missing answer leaves the AL request pending");
}

void serviceGuards(Device device, Map map) {
    Model m(map);
    Controller owner(m.port(),profile(device),board);
    Work service(owner);
    m.loaded();
    check(run(m,service,service.poll(deadline,4)).detail.code == Code::Success,
          "record an idle load sample");
    const auto idle = m.chip.log.size();
    check(owner.invalidate() && owner.startup(deadline,{2,2,2}).detail.code == Code::NotReady &&
          m.chip.log.size() == idle, "invalidation discards the startup admission sample");
    check(run(m,service,service.poll(deadline,4)).detail.code == Code::Success,
          "record another idle load sample");
    // Busy can precede AL event publication. The new status supersedes idle.
    m.chip.core[0x503] = 0x94;
    const auto busy = run(m,service,service.poll(deadline,4));
    const auto stopped = m.chip.log.size();
    check(busy.detail.code == Code::NotReady && busy.detail.open.eepromCommandOutstanding &&
          owner.startup(deadline,{2,2,2}).detail.code == Code::NotReady && m.chip.log.size() == stopped,
          "fresh busy state withholds startup before CS");

    m.request(1,9);
    check(run(m,service,service.poll(deadline,4)).request.has_value(),"prepare a two-unit answer");
    const Bytes data{1,2,3,4,5,6,7,8};
    auto answer = service.supply(data.data(),8);
    for (unsigned i = 0; i < 32 && answer.detail.code == Code::Pending && answer.suppliedBytes != 4; ++i) {
        if (answer.checkAfterUs) m.chip.bus.nowUs = *answer.checkAfterUs;
        answer = service.check();
    }
    check(answer.suppliedBytes == 4 && answer.checkAfterUs.has_value(), "first unit confirmed");
    m.chip.core[0x503] = 0;
    const auto before = m.chip.log.size();
    answer = run(m,service,answer);
    bool upperWrite = false;
    for (auto i = before; i < m.chip.log.size(); ++i)
        upperWrite |= m.chip.log[i].requested == Bytes{2,3,4,12,5,4,0x80};
    check(answer.detail.code == Code::Invalidated && answer.suppliedBytes == 4 && !upperWrite &&
          answer.detail.open.writePossiblyCommitted && !answer.detail.open.eepromCommandOutstanding && !m.answers,
          "busy clearing between data units suppresses the upper write and acknowledgement");
}

void resetDiscardsFifoRecovery(Device device, Map map) {
    Model m(map);
    Controller owner(m.port(),profile(device),board);
    Work service(owner);
    m.loaded();
    check(run(m,service,service.poll(deadline,4)).detail.code == Code::Success &&
          owner.startup(deadline,{2,2,2}).detail.code == Code::Success,"prepare emulated owner with active PDI");
    Bytes data(8);
    {
        Controller::FifoRead read(owner);
        const auto started = read.startScratch({0x1100,8,SmDirection::PdiRead},
                                                {0x1100,8,{data.data(),nullptr,8}},deadline,4);
        check(started.detail.code == Code::Pending && started.detail.open.fifoEngineActive,
              "old generation grants recovery for an abandoned FIFO");
    }
    m.chip.reset();
    m.chip.waitingForRise = false;
    m.chip.core[0x502] = 0x60;
    m.chip.core[0xE04] = 4;
    check(run(m,service,service.poll(deadline,4)).detail.code == Code::Success,
          "service starts in a fresh generation before normal startup");
    const auto before = m.chip.log.size();
    Controller::FifoAbort abort(owner);
    check(abort.start(deadline,4).detail.code == Code::InvalidRequest && m.chip.log.size() == before,
          "old FIFO abort cannot reach the reset generation");
}

void interruptedAnswer(Device device, Map map) {
    for (unsigned scenario = 0; scenario < 5; ++scenario) {
        Model m(map);
        Controller owner(m.port(),profile(device),board);
        Work service(owner);
        m.request(2,7,0xF00D);
        check(run(m,service,service.poll(deadline,4)).request.has_value(),"obtain write before injecting transport fault");
        auto stage = service.finish();
        check(stage.detail.code == Code::Pending && service.check().detail.code == Code::Pending,
              "write acknowledgement checks current busy before staging");
        auto& fault = m.chip.fault(m.chip.log.size() + (scenario == 0 ? 1u : scenario == 2 ? 4u : 3u));
        if (scenario == 0) fault.refuse = true;
        if (scenario == 1) fault.stopAfter = 4;
        if (scenario == 2) fault.loseAfter = 0;
        if (scenario == 3) fault.lateAfter = 7;
        if (scenario == 4) fault.releaseAfter = 7;
        const auto failed = run(m,service,service.check());
        const auto stopped = m.chip.log.size();
        check(failed.detail.code != Code::Success && !failed.request &&
              failed.detail.open.writePossiblyCommitted == (scenario != 0) &&
              failed.detail.open.busNotReleased == (scenario == 4) &&
              failed.detail.attempt.deadlineReached == (scenario == 3) && m.answers == unsigned(scenario == 2),
              "preserve short, lost, late and failed CS outcomes without asserting delivery");
        check(service.check().detail.code == Code::InvalidRequest && m.chip.log.size() == stopped,
              "terminal effect cannot repeat");
        if (scenario != 0)
            check(service.poll(deadline,4).detail.code == Code::Invalidated && m.chip.log.size() == stopped,
                  "uncertain acknowledgement inhibits same-generation reuse");
    }
}

struct LoadRig {
    Model& device;
    Map bootMap, loadedMap;
    Byte bootPdi, loadedPdi, config, extended;
    unsigned switched{};
    bool selected{}, resetAtTail{}, failSwitch{}, shortBudget{}, backwardsSwitch{};
    unsigned finalBudgetUs{};
    unsigned csrTailUs{};
    // What follows a completed runtime reload before the next reset.
    enum class After { Restart, Unserved, Reported, SameGeneration, Unreported };
    After after{};
    bool foreignFrame{};
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    ParallelModel* hbi{};
    Byte bootConfig{};
    bool recoverHbi{};
#endif

    EmulationPortSwitch adapter() {
        return {this, [](void* context, bool loaded, std::int64_t end) {
            auto& r = *static_cast<LoadRig*>(context);
            auto& m = r.device;
            OperationResult result{};
            check(!m.chip.bus.selected && m.chip.bus.nowUs < end, "port switch with CS inactive and time left");
            if (loaded) {
                check(m.tail && m.chip.bus.nowUs - *m.tail >= r.csrTailUs + 2 && m.answers == 1,
                      "loaded port selected only after the final data byte, before acknowledgement");
            }
            if (r.failSwitch) {
                result.code = Code::TransferError;
                result.nativeError = -92;
                return result;
            }
            r.selected = loaded;
            ++r.switched;
            m.chip.map = loaded ? r.loadedMap : r.bootMap;
            m.chip.core[0x140] = loaded ? r.loadedPdi : r.bootPdi;
            m.chip.core[0x150] = loaded ? r.config : 0;
            m.chip.core[0x152] = loaded ? r.extended : 0;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
            if (r.hbi) {
                r.hbi->mode = m.chip.core[0x140];
                r.hbi->electrical = loaded ? r.config : r.bootConfig;
                r.hbi->loadedMode = r.hbi->mode;
                r.hbi->loadedConfig = r.hbi->electrical;
                r.hbi->extended = loaded ? r.extended : 0;
                r.hbi->pendingWrite = false; // The measured quiet gap retires the posted tail.
                r.hbi->load();
            }
#endif
            m.trackTail = false;
            result.code = Code::Success;
            return result;
        }};
    }

    ConfigImage image(Device part) {
        ConfigArea fields{};
        if (loadedPdi == 5) fields.pdiConfig = BeckhoffSpiConfig{bool(config & 32),bool(config & 16),Byte(config & 3)};
        else if (loadedPdi == 0x80 || loadedPdi == 0x82)
            fields.pdiConfig = MicrochipSpiConfig{bool(config & 4),bool(config & 2),bool(config & 1)};
        else {
            HbiConfig p{};
            p.writeEnableActiveHigh = bool(config & 8);
            p.nonPostedWrite = bool(extended & 2);
            p.delayReadAck = bool(extended & 1);
            fields.pdiConfig = p;
        }
        ConfigImage bytes{};
        check(encodeConfigArea(part, loadedPdi, fields, bytes).ok(), "encode complete image for loaded endpoint");
        return bytes;
    }

    EepromEmulationResult step(Work& service, EepromEmulationResult r) {
        auto& m = device;
        for (unsigned i = 0; i < 80 && r.detail.code == Code::Pending; ++i) {
            if (r.checkAfterUs) {
                const auto before = m.chip.bus.sessions;
                if (resetAtTail && m.tail) {
                    ++m.chip.generation;
                    return service.check();
                }
                const auto until = *r.checkAfterUs;
                r = service.check();
                check(r.detail.code == Code::Pending && m.chip.bus.sessions == before &&
                      r.checkAfterUs == until, "early check leaves all chip selects inactive");
                m.chip.bus.nowUs = until;
                if (backwardsSwitch && m.tail) {
                    auto observe = std::move(m.chip.hooks.observing);
                    unsigned samples{};
                    m.chip.hooks.observing = [&] { if (++samples == 2) m.chip.bus.nowUs = until - 1; };
                    const auto stopped = service.check();
                    m.chip.hooks.observing = std::move(observe);
                    return stopped;
                }
            }
            r = service.check();
        }
        check(r.detail.code != Code::Pending,"bounded multi-interface service");
        return r;
    }

    void exercise(Controller& owner, Device part) {
        auto& m = device;
        Work service(owner);
        const auto bytes = image(part);
        for (const Word address : {0u,4u}) {
            m.request(4,address);
            const auto end = address && finalBudgetUs ? m.chip.bus.nowUs + finalBudgetUs : deadline;
            const auto request = step(service,service.poll(end,4));
            check(request.request && request.request->wordAddress == address,"get correct initial fragment address");
            if (!request.request) {
                std::fprintf(stderr,"PDI %02X fragment %lu code %u phase %u offset %lX attempts %lu\n",
                             unsigned(bootPdi), static_cast<unsigned long>(address), unsigned(request.detail.code),
                             unsigned(request.detail.phase), static_cast<unsigned long>(request.detail.offset),
                             static_cast<unsigned long>(request.detail.attempts));
                return;
            }
            if (!address) {
                const auto count = m.chip.bus.sessions;
                auto wrong = bytes;
                wrong[0] = loadedPdi == 5 ? 0x80 : 5;
                wrong[14] = configCrc(wrong);
                check(service.supplyConfiguration(wrong).detail.code == Code::ConfigurationMismatch,
                      "valid CRC does not authorize another interface");
                wrong = bytes;
                wrong[2] ^= loadedPdi == 5 ? 0x10 : 0x20;
                wrong[14] = configCrc(wrong);
                check(service.supplyConfiguration(wrong).detail.code == Code::ConfigurationMismatch,
                      "changed select level or configuration is rejected");
                wrong = bytes;
                wrong[14] ^= 1;
                check(service.supplyConfiguration(wrong).detail.code == Code::ConfigurationMismatch &&
                      service.supply(bytes.data(),8).detail.code == Code::InvalidRequest &&
                      m.chip.bus.sessions == count,"bad CRC and raw fragment both refuse before CS");
            }
            const auto count = m.chip.bus.sessions;
            const auto supplied = step(service,service.supplyConfiguration(bytes));
            if (address && shortBudget) {
                check(supplied.detail.code == Code::Deadline && !supplied.detail.open.writePossiblyCommitted &&
                      m.chip.bus.sessions == count && m.answers == 1,
                      "reserve the CSR tail bound before starting the final fragment");
                return;
            }
            if (address && (resetAtTail || failSwitch || backwardsSwitch)) {
                const auto expected = resetAtTail ? Code::Invalidated : failSwitch ? Code::TransferError : Code::ClockError;
                check(supplied.detail.code == expected &&
                      supplied.detail.open.writePossiblyCommitted && !switched && m.answers == 1,
                      "reset or failed switch suppresses the new-map acknowledgement");
                if (failSwitch) {
                    const auto before = m.chip.bus.sessions;
                    check(service.poll(deadline,4).detail.code == Code::Invalidated &&
                          m.chip.bus.sessions == before,"failed handoff cannot probe either framing in the same generation");
                }
                return;
            }
            check(supplied.detail.code == Code::Success && supplied.suppliedBytes == 8 &&
                  selected == bool(address), "only the second fragment activates the loaded endpoint");
            if (supplied.detail.code != Code::Success) {
                std::fprintf(stderr,"PDI %02X supply %lu code %u phase %u offset %lX bytes %u\n",
                             unsigned(bootPdi), static_cast<unsigned long>(address), unsigned(supplied.detail.code),
                             unsigned(supplied.detail.phase), static_cast<unsigned long>(supplied.detail.offset),
                             unsigned(supplied.suppliedBytes));
                return;
            }
            check(step(service,service.finish()).detail.code == Code::Success &&
                  m.captured == Bytes(bytes.begin()+2*address,bytes.begin()+2*address+8),
                  "acknowledge exact image fragment through the active map");
        }
        m.loaded();
        check(step(service,service.poll(deadline,4)).detail.code == Code::Success &&
              owner.startup(deadline,{3,3,4}).detail.code == Code::Success && switched == 1,
              "READY and loaded configuration verify after the handoff");
        m.request(1,0x1234);
        check(step(service,service.poll(deadline,4)).request.has_value() &&
              step(service,service.supply(bytes.data(),8)).detail.code == Code::Success &&
              step(service,service.finish()).detail.code == Code::Success && m.ack == 0x100,
              "runtime read uses the common service on the loaded endpoint");
        m.request(2,7,0xA155);
        const auto write = step(service,service.poll(deadline,4));
        check(write.request && write.request->writeWord == 0xA155 &&
              step(service,service.finish()).detail.code == Code::Success && m.ack == 0x200,
              "runtime write uses the common service on the loaded endpoint");
        m.loading = true;
        for (const Word address : {0u,4u}) {
            m.request(address ? 4 : 1,address);
            check(step(service,service.poll(deadline,4)).request.has_value() &&
                  step(service,service.supplyConfiguration(bytes)).detail.code == Code::Success &&
                  step(service,service.finish()).detail.code == Code::Success && switched == 1 &&
                  owner.state() == AccessState::Closed,
                  "configuration READ and RELOAD use the loaded endpoint and close normal access");
        }
        if (after == After::Restart) for (unsigned i = 0; i < 2; ++i) {
            // The chip keeps its loaded map. Advance once for this reload.
            if (i) {
                m.loading = true;
                m.request(4,4);
                check(step(service,service.poll(deadline,4)).request.has_value() &&
                      step(service,service.supplyConfiguration(bytes)).detail.code == Code::Success &&
                      step(service,service.finish()).detail.code == Code::Success, "another runtime reload");
                m.loaded();
                check(step(service,service.poll(deadline,4)).detail.code == Code::Success,
                      "idle in the generation of the reload");
            }
            m.loaded();
            ++m.chip.generation;
            check(step(service,service.poll(deadline,4)).detail.code == Code::Success &&
                  owner.startup(deadline,{3,3,4}).detail.code == Code::Success &&
                  owner.state() == AccessState::Ready && selected && switched == 1,
                  "runtime reload restarts on the loaded endpoint");
        }
        if (after == After::Unserved) ++m.chip.generation; // One for the reload, one for the reset below.
        if (after == After::Reported) check(owner.notify(OwnerEvent::ExternalReset), "report the reset");
        if (after == After::SameGeneration) {
            m.loaded();
            check(step(service,service.poll(deadline,4)).detail.code == Code::Success &&
                  owner.startup(deadline,{3,3,4}).detail.code == Code::Success, "startup without an advance");
        }
        if (after == After::Unreported) {
            // A single advance for both. The loaded framing finds no signature
            // on the reset chip and the next poll returns to boot.
            m.chip.map = bootMap;
            m.chip.core[0x140] = bootPdi;
            m.chip.core[0x150] = 0;
            ++m.chip.generation;
            m.loading = true;
            m.request(4,0);
            const auto count = m.chip.log.size();
            foreignFrame = true;
            const auto lost = step(service,service.poll(deadline,4));
            foreignFrame = false;
            check(lost.detail.code == Code::ByteOrder && !lost.request && !lost.detail.open.writePossiblyCommitted &&
                  m.chip.log.size() == count + 1 && selected && switched == 1, "one read on the wrong endpoint");
            const auto boot = service.poll(deadline,4);
            check(boot.detail.code == Code::Pending && !selected && switched == 2 &&
                  m.chip.log.size() == count + 1, "missing signature selects boot");
            const auto first = step(service,boot);
            check(first.request && first.request->wordAddress == 0, "boot serves the reset chip");
            return;
        }
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
        if (recoverHbi) {
            hbi->releaseFault = true;
            const auto failed = step(service,service.poll(deadline,4));
            check(failed.detail.open.parallelResetRequired, "loaded HBI release fault requires an external reset");
            ++m.chip.generation;
            const auto edges = hbi->edges.size();
            const auto blocked = service.poll(deadline,4);
            check(blocked.detail.code == Code::Invalidated && blocked.detail.open.parallelResetRequired &&
                  hbi->edges.size() == edges && selected && switched == 1,
                  "generation alone cannot clear a loaded HBI fault or select boot");
            if (blocked.detail.code != Code::Invalidated) return;
            hbi->isolate();
            check(owner.notify(OwnerEvent::ExternalReset), "record the simulated external reset");
            m.answers = 0;
            m.tail.reset();
        }
#endif
        ++m.chip.generation;
        m.loading = true;
        m.request(4,0);
        const auto count = m.chip.bus.sessions;
        auto restored = service.poll(deadline,4);
        check(restored.detail.code == Code::Pending && !selected && switched == 2 &&
              m.chip.bus.sessions == count,"new reset generation restores boot settings before a bus access");
        restored = step(service,restored);
        check(restored.request && restored.request->wordAddress == 0,"boot port can see the new generation request");
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
        if (recoverHbi && restored.request) {
            m.trackTail = true;
            check(step(service,service.supplyConfiguration(bytes)).detail.code == Code::Success &&
                  step(service,service.finish()).detail.code == Code::Success,
                  "boot endpoint serves the first fragment after the external reset");
            m.request(4,4);
            check(step(service,service.poll(deadline,4)).request.has_value() &&
                  step(service,service.supplyConfiguration(bytes)).detail.code == Code::Success &&
                  step(service,service.finish()).detail.code == Code::Success && selected && switched == 3,
                  "external reset clears the old loaded endpoint fault before handoff");
        }
#endif
    }
};

#if (defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI) || \
    (defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI)
struct SerialEndpoint {
    LoadRig& rig;
    SpiPort port;
    bool loaded{};
    SpiPort binding() {
        auto result = port;
        result.context = this;
        result.observe = [](void* context) {
            const auto& endpoint = *static_cast<SerialEndpoint*>(context);
            return endpoint.port.observe(endpoint.port.context);
        };
        result.exchange = [](void* context, const Byte* tx, Byte* rx, std::size_t n, std::int64_t end) {
            const auto& endpoint = *static_cast<SerialEndpoint*>(context);
            check(endpoint.loaded == endpoint.rig.selected,"SPI callback uses the physically selected endpoint");
            auto reply = endpoint.port.exchange(endpoint.port.context,tx,rx,n,end);
            // A SPI host cannot detect a frame that the chip does not decode.
            if (endpoint.rig.foreignFrame) reply.nativeError = 0;
            return reply;
        };
        return result;
    }
};
#endif

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
// Startup belongs to the generation whose load was served, even if an
// unconfirmed direct write still needs a fresh time sample first.
void servedGeneration(Device part, Map direct) {
    for (bool lost : {false,true}) for (unsigned later : {0u,1u,2u}) {
        Model m(direct);
        m.loaded();
        m.chip.core[0xE04] = 4u << 5 | 4;
        m.chip.core[0x150] = 4;
        m.chip.hooks.observing = [&] { m.chip.bus.advance(1); };
        auto spi = profile(part);
        spi.pdi = SpiPdi::Direct;
        spi.clockHz = 10'000'000;
        Controller owner(m.port(),spi,{0x5678,0,std::nullopt,4,4});
        Work work(owner);
        const auto idle = [&] {
            auto r = work.poll(deadline,4);
            while (r.detail.code == Code::Pending) r = work.check();
            return r.detail.code == Code::Success;
        };
        check(idle() && owner.startup(deadline,{3,3,4}).detail.code == Code::Success, "served static direct endpoint");
        if (lost) {
            m.chip.fault(m.chip.log.size() + 1).loseAfter = 0;
            check(owner.writeUserRam(0,1,42,deadline,3).detail.open.writePossiblyCommitted &&
                  owner.state() == AccessState::Uncertain, "direct write lost its reply");
        } else check(owner.invalidate(), "closed binding");
        ++m.chip.generation;
        check(idle() && owner.state() == AccessState::Closed, "load of the next generation served");
        if (later == 1) ++m.chip.generation;
        if (later == 2) m.chip.bus.advance(-500);
        const auto frames = m.chip.log.size();
        const auto r = owner.startup(deadline,{3,3,4});
        if (!later) {
            check(r.detail.code == Code::Success && owner.state() == AccessState::Ready, "startup in the served generation");
            continue;
        }
        check(later == 1 ? r.detail.code == Code::Invalidated && r.detail.attempt.generationChanged
                         : r.detail.code == Code::ClockError && r.detail.attempt.invalidTime,
              "startup compares with the served generation");
        check(!r.detail.attempts && m.chip.log.size() == frames && owner.state() != AccessState::Ready,
              "no traffic in an unserved generation");
    }
}

void spiModes(Device part, Map compatible, Map direct) {
    using After = LoadRig::After;
    for (unsigned transition = 0; transition < 3; ++transition)
    for (const auto after : {After::Restart,After::Unserved,After::Reported,After::SameGeneration,After::Unreported}) {
        if (after == After::Unreported && transition == 2) continue; // Same framing on both endpoints.
        const auto selector = transition == 1 ? 4u : 0u;
        for (unsigned fault = 0; fault <= (transition == 0 && after == After::Restart ? 5u : 0u); ++fault) {
            const auto start = selector == 0 ? compatible : direct;
            const auto end = transition == 0 ? direct : compatible;
            Model model(start);
            model.trackTail = true;
            model.chip.core[0xE04] = Byte((selector << 5) | 4);
            model.chip.hooks.observing = [&] { model.chip.bus.advance(1); };
            LoadRig r{model,start,end,start.pdi,end.pdi,4,0};
            r.after = after;
            r.resetAtTail = fault == 1;
            r.failSwitch = fault == 2;
            r.shortBudget = fault == 3;
            r.backwardsSwitch = fault == 4;
            r.finalBudgetUs = fault == 3 ? 400 : fault == 5 ? 1650 : 0;
            r.csrTailUs = r.finalBudgetUs ? 1000 : selector == 0 ? 5 : 0;
            auto boot = profile(part);
            boot.pdi = static_cast<SpiPdi>(start.pdi);
            boot.clockHz = 10'000'000;
            auto loaded = boot;
            loaded.pdi = static_cast<SpiPdi>(end.pdi);
            if (transition == 2) loaded.clockHz = loaded.boardLimitHz = 40'000'000;
            SerialEndpoint oldPort{r,model.port()}, newPort{r,model.port(),true};
            const EmulationPorts ports = EmulationSpiPorts{oldPort.binding(),newPort.binding(),boot,loaded,r.adapter(),
                                                          static_cast<std::uint16_t>(r.csrTailUs)};
            Controller owner(ports,{0x5678,0,std::nullopt,4,static_cast<Byte>(selector)});
            r.exercise(owner,part);
        }
    }
}
#endif

#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
void beckhoffMode(Device part, Map map, LoadRig::After after) {
    BeckhoffModel spi(map,0x31);
    Model model(map,&spi.chip);
    model.trackTail = true;
    model.chip.core[0xE04] = 0xAC;
    LoadRig r{model,map,map,5,5,0x12,0};
    r.after = after;
    auto boot = profile(part);
    boot.mode = 1;
    boot.pdi = SpiPdi::Beckhoff;
    auto loaded = boot;
    loaded.mode = 2;
    auto loadedPort = spi.port();
    loadedPort.beckhoff = BeckhoffPortSettings{2,false,true,240};
    SerialEndpoint oldPort{r,spi.port()}, newPort{r,loadedPort,true};
    const EmulationPorts ports = EmulationSpiPorts{oldPort.binding(),newPort.binding(),boot,loaded,r.adapter()};
    Controller owner(ports,{0x5678,2,std::nullopt,0x12,5});
    model.chip.core[0xE04] |= 2;
    r.exercise(owner,part);
    check(!spi.trace.empty() && spi.trace[0].requested == Bytes{0x83,0x26,0x2C,0xFF,0,0,0,0xFF},
          "Beckhoff boot signature uses the extended address and wait byte");
    auto wrong = std::get<EmulationSpiPorts>(ports);
    wrong.loaded.beckhoff->selectHigh = false;
    const EmulationPorts badPorts{wrong};
    Controller bad(badPorts,{0x5678,2,std::nullopt,2,5});
    const auto count = spi.trace.size();
    Work service(bad);
    check(service.poll(deadline,4).detail.code == Code::InvalidRequest && spi.trace.size() == count,
          "Beckhoff declarations cannot switch CS polarity");
}
#endif

#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
void parallelModes(Device part, Map direct, LoadRig::After after) {
    const Byte indexedOrSeparate = part == Device::Lan9253 ? 0x95 : 0x97;
    const Byte modes[]{indexedOrSeparate,0x91,0x93};
    for (unsigned i = 0; i < 3; ++i) {
        const auto pdi = modes[i];
        const auto loadedPdi = static_cast<Byte>(i == 1 ? pdi - 8 : pdi);
        const auto loadedMap = i == 1 ? (part == Device::Lan9253 ? compat53 : compat54) : direct;
        const auto bootConfig = static_cast<Byte>(i == 1 ? 4 : 0);
        ParallelModel hbi(direct,pdi,bootConfig);
        Model model(direct,&hbi.chip);
        model.trackTail = true;
        model.chip.core[0xE04] = Byte(((i+1) << 5) | (((i+1) & 1u) << 3) | 4 | (i == 1 ? 16 : 0));
        LoadRig r{model,direct,loadedMap,pdi,loadedPdi,8,Byte(i == 1 ? 0 : 2)};
        r.after = after;
        r.hbi = &hbi;
        r.bootConfig = bootConfig;
        r.recoverHbi = i == 0;
        ParallelProfile initial{};
        initial.device = part;
        initial.pdi = pdi;
        initial.dataBits = 16;
        initial.addressing = i == 0 ? (part == Device::Lan9253 ? ParallelAddressing::Indexed : ParallelAddressing::Separate) :
                             i == 1 ? ParallelAddressing::SingleLatch : ParallelAddressing::DualLatch;
        initial.aleHigh = i == 1;
        initial.byteEnablesConnected = initial.addressing != ParallelAddressing::Indexed;
        auto final = initial;
        final.pdi = loadedPdi;
        final.aleHigh = false;
        final.writeHigh = true;
        final.nonPostedWrite = i != 1;
        final.byteEnablesConnected = i != 1 && initial.byteEnablesConnected;
        ParallelBinding boot(hbi.port(), initial), loaded(hbi.port(), final);
        const EmulationPorts ports = EmulationParallelPorts{&boot,&loaded,0x1234,r.adapter()};
        const StartupBoard declaration{0x5678,0,std::nullopt,std::nullopt,Byte(i+1),i==1};
        Controller owner(ports,declaration);
        r.exercise(owner,part);
        check(hbi.errors == 0 && !hbi.edges.empty() &&
              std::none_of(hbi.edges.begin(),hbi.edges.end(),[](const auto& edge) { return edge.ack; }),
              "every HBI boot uses fixed timing and the selected pin protocol");
        auto three = declaration;
        three.chipMode = 2;
        Controller invalid(ports,three);
        Work service(invalid);
        const auto count = hbi.edges.size();
        check(service.poll(deadline,4).detail.code == Code::InvalidRequest && hbi.edges.size() == count,
              "parallel selector in three-port mode is silent");
        initial.wait = ParallelWait::OpenDrain;
        ParallelBinding invalidBoot(hbi.port(), initial);
        const EmulationPorts withWait = EmulationParallelPorts{&invalidBoot,&loaded,0x1234,r.adapter()};
        Controller badWait(withWait,declaration);
        Work refuseWait(badWait);
        check(refuseWait.poll(deadline,4).detail.code == Code::InvalidRequest && hbi.edges.size() == count,
              "strap boot rejects a WAIT_ACK declaration before CS");
    }
}
#endif
} // namespace

int main(int argc, char**) {
    for (const auto map : {compat53,compat54}) {
        const auto device = map.part == 0x9253 ? Device::Lan9253 : Device::Lan9254;
        if (argc == 1) {
            campaignEmulation(device,map);
            bootAndRuntime(device,map);
            refusals(device,map);
            missingAnswer(device,map);
            serviceGuards(device,map);
            resetDiscardsFifoRecovery(device,map);
            interruptedAnswer(device,map);
            continue;
        }
        const Byte expected[]{0x80, Byte(device == Device::Lan9253 ? 0x95 : 0x97),
                              0x91, 0x93, 0x82, 5, 0, 0};
        for (Byte selector = 0; selector < sizeof(expected); ++selector)
            check(emulationBootPdi(device,selector) == expected[selector], "literal Table 13-3 bootstrap PDI");
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
        servedGeneration(device,map.part == 0x9253 ? direct53 : direct54);
        spiModes(device,map,map.part == 0x9253 ? direct53 : direct54);
#endif
        using After = LoadRig::After;
        for (const auto after : {After::Restart,After::Unserved,After::Reported,After::SameGeneration}) {
            (void)after;
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
            beckhoffMode(device,map.part == 0x9253 ? direct53 : direct54,after);
#endif
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
            parallelModes(device,map.part == 0x9253 ? direct53 : direct54,after);
#endif
        }
    }
    return failures ? 1 : 0;
}
#else
int main() { return 0; }
#endif
