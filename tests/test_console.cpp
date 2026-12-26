#include "Lan925xCli.h"
#include "IrqModel.h"

#include <string>

namespace {
using namespace lan925x;
using namespace lan925x::examples;
using Model = fixture::IrqModel;

unsigned failures{};
void check(bool ok, const char* what) {
    if (!ok && ++failures <= 15) std::fprintf(stderr, "FAIL %s\n", what);
}

struct Part {
    Device device;
    fixture::Map map;
    Setup setup(unsigned hz) const {
        return {{device,SpiPdi::Compatibility,0x1234,3,hz,40'000'000,true},
                device == Device::Lan9252 ? StartupBoard{0x5678,0,1} : StartupBoard{0x5678,0,1,0},
                true,false,true,true,true,true,64};
    }
};
constexpr Part parts[]{{Device::Lan9252,fixture::compat52},{Device::Lan9253,fixture::compat53},
                       {Device::Lan9254,fixture::compat54}};

struct Rig {
    Model model;
    CaseBus bus;
    FixtureCases owner;
    std::string reply;
    Lan925xCli cli;
    unsigned observations{};
    Rig(Part p, Setup s) : model(p.map), owner(bus,Source::Model,model.port(),s),
        cli(owner,model.generation,17,42,[](void* context, std::string_view line) {
            static_cast<Rig*>(context)->reply.append(line);
        },this) {
        model.hooks.observing = [this] { ++observations; };
    }
    void send(std::string_view input, Range scratch = {}) {
        reply.clear();
        for (char c : input) cli.feed(c, scratch);
    }
    bool has(std::string_view text) const { return reply.find(text) != std::string::npos; }
};

template<class Work, class Result>
void finish(Work& work, Result r) {
    for (unsigned i = 0; i < 250 && r.detail.code == OperationCode::Pending; ++i) r = work.check();
    check(r.detail.code == OperationCode::Success, "direct operation");
}

void compare(Part p, unsigned hz) {
    const auto setup = p.setup(hz);
    Rig rig(p,setup);
    Model direct(p.map);
    Controller chip(direct.port(),setup.profile,setup.board);
    for (auto* m : {&direct,&rig.model}) {
        m->reset();
        m->systemNs = 0x100000002ULL;
        m->core[0x500] = 1;
        m->eeprom.resize(128);
        m->eeprom[120] = 9;
        m->eeprom[127] = 1;
        m->phys[1][2] = 0xBEEF;
        check(m->requestAl(0x13), "pending AL");
    }
    rig.send("1 help\r\n2 version\n3 selftest\n4 case resources\n5 field 8\n6 phy 2\n"
             "7 eeprom 63\n8 case consume-al\n9 case digital-reset\n10 stress 9\n11 watch 0\n");
    check(!rig.observations && !rig.bus.active && rig.model.log.empty(), "silent locals and refusals");
    rig.send("12 pro");
    check(rig.reply.empty() && rig.model.log.empty(), "no partial dispatch");
    const auto replay = [&](const char* command, unsigned calls) {
        rig.send(command);
        check(rig.has("end simulated") && rig.has("calls=" + std::to_string(calls) + "\n") &&
              rig.model.log.size() == calls && direct.log.size() == calls, command);
        for (std::size_t i = 0; i < direct.log.size() && i < rig.model.log.size(); ++i) {
            const auto& a = rig.model.log[i];
            const auto& b = direct.log[i];
            check(a.requested == b.requested && a.clocked == b.clocked && a.miso == b.miso &&
                  a.reported.received == b.clocked && a.released && a.error == fixture::Error::None &&
                  a.deadline == rig.model.log.front().deadline, "MOSI RX CS and common deadline");
        }
        check(direct.bus.sessions == rig.model.bus.sessions && direct.core == rig.model.core &&
              direct.phys == rig.model.phys && direct.eeprom == rig.model.eeprom, "same effects");
        direct.log.clear();
        rig.model.log.clear();
    };
    constexpr auto until = 100000;
    const bool first = p.device == Device::Lan9252;
    check(chip.probeHost(until,2).matched(), "direct probe");
    replay("be\r\n",4);
    check(chip.startup(until,{2,1,1}).detail.code == OperationCode::Success, "direct startup");
    replay("13 validate\n",first ? 51 : 55);
    check(chip.readField(EscRegister::SmStatus,until,1,3).value.has_value(), "direct field");
    replay("14 field 3\n",4);
    Controller::Diagnostics diagnostics(chip);
    finish(diagnostics,diagnostics.startSnapshot(until,1));
    replay("15 diagnostics\n",first ? 114 : 118);
    Controller::Mii mii(chip);
    finish(mii,mii.startRead(MiiPhy::B,2,until,2,1));
    replay("16 phy 1\n",164);
    check(rig.has("value=48879 ") && rig.has("selectorsRestored=1"), "PHY B selection");
    Controller::EventRegisters events(chip);
    finish(events,events.startPoll(until,1));
    replay("17 events\n",8);
    check(rig.has("value=1 ") && rig.model.core[0x220] == 1, "pending preserved");
    Controller::DcRead dc(chip);
    finish(dc,dc.start(DcSource::System,until,1));
    replay("18 clock\n",8);
    check(rig.has("value=4294967298 ") && rig.model.systemLatches == 1, "full clock");
    Controller::EepromRead eeprom(chip);
    finish(eeprom,eeprom.start(60,64,until,2,1));
    replay("19 eeprom 60\n",first ? 92 : 96);
    check(rig.has(first ? "value=9 windowBytes=4" : "value=72057594037927945 windowBytes=8"),
          "all window bytes");
    check(chip.consumeAlControl(until,1).control == 0x13, "direct consumption");
    replay("20 consume-al\n",4);
    rig.send("20 consume-al\n19 validate\n");
    check(rig.has("end stale") && rig.model.log.empty() && !rig.model.core[0x220], "no repeat");
    for (unsigned i = 0; i < 8; ++i) check(chip.readFreeRun(until).sample.has_value(), "watch");
    replay("21 watch 8\n",8);
    for (unsigned i = 0; i < 8; ++i)
        check(chip.readField(EscRegister::SmStatus,until,1,0).value.has_value(), "stress");
    replay("22 stress 8\n",32);
    check(chip.readTimer(until).snapshot.has_value(), "direct timer");
    replay("23 case timer\n",3);
    const auto before = rig.observations;
    rig.send("24 case scratch CONFIRM\n"); // No reservation, even when enabled.
    check(rig.model.log.empty() && rig.observations == before, "no implicit scratch");
    if (Lan925xCli::maintenance) {
        Controller::Reset reset(chip);
        finish(reset,reset.start(ResetScope::Digital,until,2));
        replay("25 case digital-reset CONFIRM\n",6);
        check(rig.has("generation=6") && rig.model.generation == 6, "advance after reset");
    } else {
        rig.send("25 case digital-reset CONFIRM\n26 case scratch CONFIRM\n",{0xFFC,4});
        check(rig.model.log.empty() && rig.observations == before && rig.model.generation == 5,
              "maintenance disabled");
    }
}

void managedReads(Part p, bool phy) {
    const bool first = p.device == Device::Lan9252;
    const unsigned polls = phy ? 32u : 256u;
    const unsigned launch = phy ? 83u : 55u;
    const unsigned normal = phy ? 164u : first ? 92u : 96u;
    const auto request = phy ? "2 phy 1\n" : "2 eeprom 60\n";
    for (unsigned scenario = 0; scenario < 4; ++scenario) {
        Rig rig(p,p.setup(40'000'000));
        auto& m = rig.model;
        rig.send("1 validate\n");
        m.log.clear();
        m.core[0x500] = 1;
        m.eeprom.resize(128);
        auto& delay = phy ? m.miReadDelay : m.readDelay;
        const auto limit = phy ? 284u : 1112u;
        unsigned calls{};
        switch (scenario) {
        case 0: // Idle only on the final allowed poll.
            delay = polls - 1;
            calls = normal + 4*(polls - 2);
            break;
        case 1: // Still busy at the limit. No data or cleanup.
            delay = polls;
            calls = launch + 1 + 4*polls;
            break;
        default: // Lost CSR launch reply for READ or release.
            calls = scenario == 2 ? launch : normal - 5;
            m.fault(calls).loseAfter = 0;
        }
        rig.send(request);
        check(m.log.size() == calls && rig.has("calls=" + std::to_string(calls) + "\n") &&
              rig.has("maxCalls=" + std::to_string(limit) + "\n"), "managed read bound");
        for (const auto& frame : m.log)
            check(frame.deadline == m.log.front().deadline, "unchanged management deadline");
        if (scenario == 0) {
            check(rig.has("end simulated") && rig.has("command=2 release=2") &&
                  rig.has("open=0000000000") && !rig.bus.stopped, "last poll success");
        } else {
            check(rig.has("end failed") && !rig.has("sample ") && rig.bus.stopped &&
                  rig.has("claim=2 "), "failed management retains claim evidence");
            if (scenario == 1) {
                check(rig.has(phy ? "open=0000000011" : "open=0000001100") &&
                      rig.has(phy ? "command=1 release=0" : "command=2 release=0"), "busy exhaustion");
            } else {
                if (scenario == 2)
                    check(rig.has(phy ? "open=0010010011" : "open=0010011100") &&
                          rig.has("command=1 release=0"), "lost managed READ");
                else
                    check(rig.has(phy ? "open=0010010010" : "open=0010011000") &&
                          rig.has("command=2 release=1"), "lost release");
                check(m.busy(), "accepted CSR");
                fixture::Session completion{};
                m.advanceCsr(completion);
                check(completion.coreWrite, "delayed CSR write");
            }
            rig.send(request);
            check(rig.has("end stale"), "no duplicate after uncertainty");
            rig.send("3 validate\n");
            check(rig.has("reason stopped") && m.log.size() == calls, "no automatic cleanup or replay");
        }
        check((phy ? m.miReads : m.eepromReads) == 1 &&
              m.core[phy ? 0x517 : 0x501] == unsigned(scenario == 1 || scenario == 2),
              "one read and actual claim state");
    }
}

void batchAndReset(Part p) {
    Rig rig(p,p.setup(40'000'000));
    auto& m = rig.model;
    rig.send("1 validate\n");
    m.log.clear();
    Samples samples{};
    samples.fill(42);
    const auto original = samples;
    m.hooks.selected = [&] { if (m.log.size() == 5) rig.owner.cancel(); };
    const auto r = rig.owner.run("field",Effect::Passive,{},0,8,&samples);
    check(r.outcome == Outcome::Cancelled && !r.value && r.calls == 8 && r.maxCalls == 32 &&
          samples == original && !rig.bus.stopped, "no partial cancelled batch");
    m.hooks.selected = {};
    m.log.clear();
    m.reset();
    rig.send("2 events\n");
    check(rig.has("reason not-ready") && m.log.empty(), "reset closed controller");
    rig.send("3 validate\n");
    check(rig.has("end simulated"), "startup in new generation");
    const auto before = rig.observations;
    rig.send("4 eeprom 0\n5 case phy\n");
    check(rig.has("4 17 reason equipment") && rig.has("5 17 reason equipment") &&
          rig.observations == before && !rig.bus.stopped, "no stale peer assignments");
}

void faults(Part p) {
    auto s = p.setup(40'000'000);
    s.eepromWords = 2048;
    Rig inconsistent(p,s);
    inconsistent.send("1 eeprom 0\n");
    check(!inconsistent.observations && !inconsistent.bus.stopped &&
          inconsistent.has("reason declaration"), "capacity inconsistent with one address byte");
    inconsistent.send("2 validate\n");
    check(inconsistent.has("end simulated"), "usable after silent rejection");
    s.eepromWords = 64;
    s.miiAssigned = s.eepromAssigned = false;
    Rig missing(p,s);
    missing.send("1 phy 0\n2 eeprom 0\n3 case phy\n4 case eeprom\n");
    check(!missing.observations && missing.model.log.empty(), "no assignment");
    for (unsigned fault = 0; fault < 6; ++fault) {
        Rig rig(p,p.setup(40'000'000));
        rig.send("1 validate\n");
        check(rig.has("end simulated"), "fault setup");
        auto& m = rig.model;
        m.log.clear();
        m.core[0x500] = 1;
        m.eeprom.resize(128);
        check(m.requestAl(0x13), "fault peer");
        switch (fault) {
        case 0:
            m.fault(4).loseAfter = 0;
            rig.send("2 consume-al\n");
            check(rig.has("al=2 ") && !m.core[0x220] && m.log.size() == 4, "lost AL DATA");
            break;
        case 1:
            m.fault(19).lateAfter = 7; // Claim CMD, after four indirect reads.
            rig.send("2 eeprom 0\n");
            check(rig.has("late=1") && rig.has("open=0010011000") && m.log.size() == 19, "late claim");
            break;
        case 2:
            m.fault(6).releaseAfter = 1;
            rig.send("2 stress 8\n");
            check(rig.has("cleanup=-6") && rig.has("open=011") && m.log.size() == 6, "stuck CS");
            break;
        case 3:
            m.fault(2).resetAfter = 1;
            rig.send("2 watch 8\n");
            check(rig.has("generation=5") && rig.has("reason generation") && m.log.size() == 2, "reset");
            break;
        case 4:
            m.fault(2).stopAfter = 2;
            rig.send("2 phy 1\n");
            check(m.log.size() == 2, "short MI launch");
            break;
        default:
            if (!Lan925xCli::maintenance) continue;
            m.fault(3).loseAfter = 0;
            rig.send("2 case digital-reset CONFIRM\n");
            check(m.log.size() == 3 && m.log.back().reset && rig.has("advance=1") &&
                  rig.has("generation=5"), "lost reset");
        }
        check(rig.has("end failed") && !rig.has("sample ") && rig.bus.stopped, "no uncertain publication");
        const auto size = m.log.size();
        rig.send("2 consume-al\n3 validate\n");
        check(rig.has("end stale") && rig.has("reason stopped") && m.log.size() == size, "stopped");
    }
}
} // namespace

int main() {
    for (auto p : parts) {
        compare(p,20'000'000);
        compare(p,40'000'000);
        managedReads(p,false);
        managedReads(p,true);
        batchAndReset(p);
        faults(p);
    }
    return failures ? 1 : 0;
}
