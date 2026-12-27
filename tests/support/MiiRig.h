#pragma once

#include <LAN925x/Controller.h>
#include "SpiVectors.h"

#include <cstdio>
#include <type_traits>

namespace mii_test {
using namespace lan925x;
using namespace fixture;
using C = OperationCode;
using P = MiiPhy;
using Work = Controller::Mii;
using Effect = CoreEffect;
using Medium = ExternalPhy::Medium;
constexpr std::int64_t deadline = 100000;
static_assert(!std::is_copy_constructible_v<Work> && !std::is_move_constructible_v<Work>);
inline unsigned failures{};
inline void check(bool ok, const char* message) {
    if (!ok && ++failures <= 15) std::fprintf(stderr,"FAIL: %s\n",message);
}

struct Part {
    Device device;
    Map map;
    RateCase rate{};
    bool direct() const { return map.pdi == 0x82; }
    bool first() const { return map.part == 0x9252; }
};
constexpr Part parts[]{{Device::Lan9252,compat52},{Device::Lan9253,compat53},{Device::Lan9254,compat54}};

inline bool flags(const OpenConditions& o, bool claim = false, bool command = false,
           bool csr = false, bool write = false, bool cs = false) {
    return !o.transferNotRetired && !o.fifoEngineActive && !o.bufferPossiblyOpened &&
           !o.eepromClaimUnresolved && !o.eepromCommandOutstanding &&
           o.miiClaimUnresolved == claim && o.miiCommandOutstanding == command &&
           o.csrCommandOutstanding == csr && o.writePossiblyCommitted == write && o.busNotReleased == cs;
}

struct Rig {
    ChipModel m;
    ParitySetup setup;
    Controller owner;
    Work work;
    explicit Rig(Part p, Byte mode = 0, std::optional<Word> external = {}, Word hz = 0,
                 Medium medium = Medium::Copper)
        : m(p.map),
        setup(m,p.rate,testSpi(p.device,p.map,hz),
              {0x5678,mode,1,p.first() ? std::nullopt : std::optional<Byte>{0}}),
        owner(setup.port,setup.spi,setup.board),
          work(owner,external ? std::optional<ExternalPhy>{{*external,medium == Medium::Copper,medium}}
                              : std::nullopt) {
        m.elapsed = 0;
        m.setStrapInputs(std::uint16_t((p.first() ? 0 : 0xC0) | mode));
        m.reset();
        Work closed(owner);
        check(closed.startRead(P::A,2,deadline,2,1).detail.code == C::NotReady && m.log.empty(),"closed");
        const auto start = owner.startup(deadline,{2,1,1});
        check(start.detail.code == C::Success && start.validation.straps &&
              (*start.validation.straps & 3) == mode,"startup checked sampled mode");
        m.log.clear();
        m.bus.sessions = 0;
        if (p.direct()) m.hooks.observing = [this] { m.bus.advance(1); };
        m.core[0x512] = 17;
        m.core[0x513] = 31;
        m.core[0x514] = 0x34;
        m.core[0x515] = 0x12;
        for (unsigned i = 0; i < 3; ++i) {
            m.phys[i][2] = std::uint16_t(0xB000+i);
            m.phys[i][4] = 0x101;
            m.phys[i][30] = 0x82;
        }
    }

    MiiResult finish(MiiResult r, unsigned checks = 300) {
        for (unsigned i = 0; i < checks && r.detail.code == C::Pending; ++i) {
            check(!r.data && owner.state() == AccessState::Validating &&
                  owner.readUserRam(0,1,deadline,1).detail.code == C::Busy &&
                  work.startRead(P::B,2,deadline,2,1).detail.code == C::Busy,"exclusive pending");
            const auto prior = r.detail.attempts;
            r = work.check();
            check(r.detail.attempts-prior <= 3,"bounded check");
        }
        check(r.detail.code != C::Pending,"bounded operation");
        return r;
    }
    MiiResult run(bool write = false, std::uint16_t limit = 2, std::uint16_t csr = 1) {
        auto r = write ? work.startWrite(P::B,30,0x280,0x200,deadline,limit,csr) :
                         work.startRead(P::A,2,deadline,limit,csr);
        check(r.detail.attempts <= 2,"bounded start");
        return finish(r);
    }
};

// One independent trace for each path. Verify each direct field or 0300/0304 transaction.
inline std::vector<Bytes> wire(Part p, Word hz, Byte phy, Byte reg, std::optional<Word> merged, unsigned polls,
                               bool recheck = false, bool writeOnly = false) {
    std::vector<Bytes> frames;
    auto read = [&](Byte lo) {
        if (hz <= 30000000) return Bytes{3,3,lo,0,0,0,Byte(p.first() ? 0 : 255)};
        return p.first() ? Bytes{11,3,lo,0,0,0,0,0} : Bytes{11,3,lo,4,0,0,0,0,0};
    };
    auto csr = [&](Byte offset, std::optional<Word> data = {}) {
        const Byte width = offset == 0x10 || offset == 0x14 ? 2 : 1;
        if (p.direct()) {
            frames.push_back(directWord(0x500u+offset,width,data));
            return;
        }
        frames.push_back(read(4));
        if (data) frames.push_back({2,3,0,Byte(*data),Byte(*data>>8),0,0});
        frames.push_back({2,3,4,offset,5,width,Byte(data ? 128 : 192)});
        for (unsigned i = 0; i < polls; ++i) frames.push_back(read(4));
        if (!data) frames.push_back(read(0));
    };
    auto guard = [&] { csr(0x16); csr(0x17); csr(0x10); };
    auto selectors = [&] { csr(0x12); csr(0x13); };
    auto command = [&](Word value) { guard(); csr(0x10,value); csr(0x10); csr(0x10); };
    csr(0x10); csr(0x16); csr(0x17); csr(0x17,1);
    guard(); selectors(); csr(0x14);
    guard(); csr(0x12,phy); csr(0x13,reg); selectors();
    if (!writeOnly) {
        command(0x100);
        guard(); csr(0x14);
    }
    if (merged) {
        guard();
        if (recheck) csr(0x13,29);
        csr(0x14,merged); csr(0x14); selectors();
        command(0x200);
    }
    guard(); csr(0x12,17); csr(0x13,31); csr(0x14,0x1234);
    selectors(); csr(0x14);
    guard(); csr(0x17,0); csr(0x17);
    return frames;
}

struct MmdTrace {
    std::vector<Bytes> frames;
    std::vector<std::size_t> commands; // CSR field offsets, starting at zero
    MmdTrace(Part p, Word hz, Byte phy, MmdSelector s, std::optional<Word> payload = {}) {
        auto read = [&](Byte lo) {
            if (hz <= 30000000) return Bytes{3,3,lo,0,0,0,Byte(p.first() ? 0 : 255)};
            return p.first() ? Bytes{11,3,lo,0,0,0,0,0} : Bytes{11,3,lo,4,0,0,0,0,0};
        };
        auto csr = [&](Byte offset, std::optional<Word> data = {}) {
            const Byte width = offset == 16 || offset == 20 ? 2 : 1;
            if (p.direct()) {
                frames.push_back(directWord(0x500u+offset,width,data));
                return;
            }
            frames.push_back(read(4));
            if (data) frames.push_back({2,3,0,Byte(*data),Byte(*data>>8),0,0});
            frames.push_back({2,3,4,offset,5,width,Byte(data ? 128 : 192)});
            frames.push_back(read(4));
            if (!data) frames.push_back(read(0));
        };
        auto guard = [&] { csr(22); csr(23); csr(16); };
        auto mi = [&](Byte reg, std::optional<Word> data = {}) {
            guard(); csr(19,reg);
            if (data) { csr(20,data); csr(20); }
            csr(18); csr(19); guard();
            commands.push_back(frames.size()/(p.direct() ? 1u : 4u));
            csr(16,data ? 512 : 256); csr(16); csr(16);
            if (!data) { guard(); csr(20); }
        };
        csr(16); csr(22); csr(23); csr(23,1);
        guard(); csr(18); csr(19); csr(20);
        guard(); csr(18,phy);
        if (payload && s.device == MmdDevice::AutoNegotiation) mi(16);
        const auto device = static_cast<Word>(s.device);
        mi(13,device); mi(13);
        mi(14,s.index); mi(14);
        mi(13,16384+device); mi(13);
        mi(14,payload);
        guard(); csr(18,17); csr(19,31); csr(20,0x1234);
        csr(18); csr(19); csr(20);
        guard(); csr(23,0); csr(23);
    }
};

} // namespace mii_test
