#include <LAN925x/Controller.h>

#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
#include "support/ChipModel.h"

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
    ChipModel chip;
    Bytes captured;
    unsigned answers{};
    bool loading{true};
    Word ack{};
    explicit Model(Map map) : chip(map) {
        chip.core[0x502] = 0x60; // Eight-byte interface, EEPROM emulated.
        chip.core[0x503] = 0x10;
        chip.core[0xE04] = 4;    // EE_EMUL 000, EEPROM emulation indication.
        chip.core[0x141] = 1;    // Independent Device Emulation flag.
        chip.hooks.core = [&](std::uint16_t address, std::size_t size, bool write, Word& value) {
            if (!(chip.core[0x503] & 0x80)) return false;
            if (!write) {
                if (address != 0x508 || size != 2 || (chip.core[0x503] & 7) != 2) return false;
                value = chip.core[0x508] | (Word{chip.core[0x509]} << 8);
                return true;
            }
            if (address >= 0x508 && address + size <= 0x510) {
                for (unsigned i = 0; i < size; ++i) chip.core[address + i] = static_cast<Byte>(value >> (8 * i));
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
    const Bytes initial{0x80,1,0,0,0xCD,0xAB,5,6};
    const Bytes second{7,8,9,10,11,12,13,14};
    for (const auto* data : {&initial,&second}) {
        const Word address = data == &initial ? 0u : 4u;
        m.request(4,address);
        const auto poll = run(m, service, service.poll(deadline,4));
        check(poll.detail.code == Code::Success && poll.request && poll.request->wordAddress == address &&
              poll.request->command == EepromEmulatedCommand::Reload && !poll.request->writeWord,
              "initial load exposes one four-word request at a time");
        const auto supply = run(m, service, service.supply(data->data(),data->size()));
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
              run(m,service,service.supply(data->data(),8)).suppliedBytes == 8 &&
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
} // namespace

int main() {
    for (const auto map : {compat53,compat54}) {
        const auto device = map.part == 0x9253 ? Device::Lan9253 : Device::Lan9254;
        bootAndRuntime(device,map);
        refusals(device,map);
        missingAnswer(device,map);
        serviceGuards(device,map);
        resetDiscardsFifoRecovery(device,map);
        interruptedAnswer(device,map);
    }
    return failures ? 1 : 0;
}
#else
int main() { return 0; }
#endif
