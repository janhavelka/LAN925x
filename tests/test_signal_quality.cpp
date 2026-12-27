#include "support/MiiRig.h"

namespace {
using namespace mii_test;
template<class T, class = void> constexpr bool hasPreparation = false;
template<class T> constexpr bool hasPreparation<T,
    std::void_t<decltype(&T::startSignalQualityPreparation)>> = true;
template<class T, class = void> constexpr bool hasCapture = false;
template<class T> constexpr bool hasCapture<T,
    std::void_t<decltype(&T::startSignalQualityCapture)>> = true;
template<class T, class = void> constexpr bool hasRead = false;
template<class T> constexpr bool hasRead<T,
    std::void_t<decltype(&T::startSignalQualityRead)>> = true;

void rawAccess(Part part) {
    Rig rig(part,3);
    rig.m.testWriteRegister = 21; // Synthetic address on this fixture only.
    for (auto phy : {P::A,P::B}) {
        for (auto reg : {13u,14u,20u,21u}) {
            const auto value = reg == 21 ? 0x7200u : 0x400u;
            check(rig.work.startRead(phy,reg,deadline,2,1).detail.code == C::InvalidRequest &&
                  rig.work.startConsume(phy,reg,deadline,2,1).detail.code == C::InvalidRequest,
                  "generic reads cannot use test registers or MMD selection");
            check(rig.work.startWrite(phy,reg,0xFFFF,value,deadline,2,1).detail.code == C::InvalidRequest,
                  "generic writes cannot select MMD or enter test mode");
        }
#if defined(LAN925X_ENABLE_PHY_MMD) && LAN925X_ENABLE_PHY_MMD
        for (unsigned index = 16; index <= 29; ++index)
            check(rig.work.startMmdRead(phy,{MmdDevice::Vendor1,index},deadline,2,1).detail.code ==
                  C::InvalidRequest,"no generic MMD access to signal quality");
#endif
    }
    check(rig.m.log.empty() && !rig.m.bus.sessions && !rig.m.miWrites &&
          !rig.m.extended[2].dcq.step && !rig.m.extended[1].dcq.step,
          "startup and refused access leave both PHYs untouched");
}

#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
static_assert(hasPreparation<Work> && hasCapture<Work> && hasRead<Work>);

// Independent SPI traces. One claim spans both PHYs.
struct QualityTrace {
    bool direct;
    std::vector<Bytes> frames;
    std::vector<std::size_t> launches;
    std::vector<std::size_t> selections;
    void csr(Byte field, std::optional<Word> value = {}) {
        const Bytes poll{11,3,4,4,0,0,0,0,0};
        const Byte width = field == 16 || field == 20 ? 2 : 1;
        if (direct) {
            frames.push_back(directWord(0x500u+field,width,value));
            return;
        }
        frames.push_back(poll);
        if (value) frames.push_back({2,3,0,Byte(*value),Byte(*value >> 8),0,0});
        frames.push_back({2,3,4,field,5,width,Byte(value ? 128 : 192)});
        frames.push_back(poll);
        if (!value) frames.push_back({11,3,0,4,0,0,0,0,0});
    }
    void guard() { csr(22); csr(23); csr(16); }
    void target(Byte phy) {
        guard();
        selections.push_back(frames.size()+(direct ? 1 : 3));
        csr(18,phy);
    }
    void mi(Byte reg, std::optional<Word> value = {}) {
        guard(); csr(19,reg);
        if (value) { csr(20,value); csr(20); }
        csr(18); csr(19); guard();
        launches.push_back(frames.size()+(direct ? 1 : 3));
        csr(16,value ? 512 : 256); csr(16); csr(16);
        if (!value) { guard(); csr(20); }
    }
    void dcq(unsigned index, std::optional<Word> value = {}) {
        mi(13,30); mi(13); mi(14,index); mi(14); mi(13,0x401E); mi(13); mi(14,value);
    }
    void claim() {
        csr(16); csr(22); csr(23); csr(23,1);
        guard(); csr(18); csr(19); csr(20);
    }
    void release() {
        guard(); csr(18,17); csr(19,31); csr(20,0x1234);
        csr(18); csr(19); csr(20);
        guard(); csr(23,0); csr(23);
    }
    QualityTrace(bool isDirect, Byte phy, Operation op) : direct(isDirect) {
        claim();
        target(phy);
        if (op == Operation::SignalQualityCapture) dcq(21,0x8000);
        else for (unsigned index = 16; index <= 20; ++index) dcq(index);
        release();
    }
    QualityTrace(bool isDirect, Byte a, Byte testWrite) : direct(isDirect) {
        claim();
        for (auto value : {0x400u,0u,0x400u,0x7200u,0x4401u}) {
            const Byte reg = value == 0x7200 ? testWrite : 20;
            target(a); mi(reg,value);
            target(1); mi(reg,value);
        }
        for (unsigned pass = 0; pass < 2; ++pass) {
            if (pass) target(a);
            dcq(22,0);
            for (unsigned n = 0; n < 7; ++n) dcq(23+n,300-40*n);
            dcq(22,0xAB65);
        }
        release();
    }
};

constexpr SignalQualitySettings config{5,3,10,2,{300,260,220,180,140,100,60}};

void prepare(Part p, Byte mode, Byte testWrite) {
    Rig rig(p,mode);
    auto& m = rig.m;
    m.testWriteRegister = testWrite;
    auto& work = rig.work;
    const auto unavailable = p.first() ? C::InvalidRequest : C::NotReady;
    check(work.startSignalQualityCapture(P::A,deadline,2,1).detail.code == unavailable &&
          work.startSignalQualityRead(P::B,deadline,2,1).detail.code == unavailable &&
          m.log.empty(),"no capture or read before preparation");
    for (auto reg : {0u,8u,13u,14u,16u,18u,20u,24u,31u,32u,0x10015u})
        check(work.startSignalQualityPreparation(reg,config,deadline,2,1).detail.code == C::InvalidRequest,
              "no alias of known registers or narrowing");
    auto invalid = config;
    invalid.thresholds[6] = 512;
    check(work.startSignalQualityPreparation({},config,deadline,2,1).detail.code == C::InvalidRequest &&
          work.startSignalQualityPreparation(testWrite,invalid,deadline,2,1).detail.code == C::InvalidRequest &&
          work.startSignalQualityPreparation(testWrite,config,deadline,65535,65535).detail.code ==
              C::InvalidRequest && m.log.empty(),"invalid preparation silent");
    auto settingsCopy = config;
    const auto start = work.startSignalQualityPreparation(testWrite,settingsCopy,deadline,2,1);
    if (p.first()) {
        check(start.detail.code == C::InvalidRequest && m.log.empty(),"52 silent refusal");
        return;
    }
    settingsCopy = {};
    check(start.detail.code == C::Pending && start.detail.attempts <= 2 &&
          work.startSignalQualityPreparation(19,{},deadline,2,1).detail.code == C::Busy,
          "bounded start and no replacement of active preparation");
    const Byte a = mode == 3 ? 2 : 0;
    const QualityTrace trace(p.direct(),a,testWrite);
    const auto r = rig.finish(start,6000);
    check(r.detail.code == C::Success && r.detail.operation == Operation::SignalQualityPrepare &&
          r.restored && r.release == Effect::Completed && flags(r.detail.open) && r.signal &&
          r.signal->completed == 136 && r.signal->state.prepared && r.signal->state.testMode == 3 &&
          r.signal->state.touched == 3 && rig.owner.signalQualityState().prepared,
          "publish after both PHYs, restoration and release");
    for (auto phy : {a,Byte{1}}) {
        const auto& state = m.extended[phy].dcq;
        check(state.prepared() && state.activeConfig == 0xAB65 && !state.captures &&
              state.activeThresholds == std::array<std::uint16_t,7>{300,260,220,180,140,100,60},
              "both PHYs latch caller settings");
    }
    check(m.log.size() == (p.direct() ? 2080u : 8320u) && m.log.size() == trace.frames.size() && m.bus.sessions == m.log.size() &&
          r.detail.attempts == m.log.size() && m.miWrites == 82 && m.miReads == 54,"exact commands");
    for (std::size_t n = 0; n < m.log.size() && n < trace.frames.size(); ++n) {
        const auto& f = m.log[n];
        check(f.requested == trace.frames[n] && f.clocked == trace.frames[n].size() && f.released &&
              f.reported.received == f.clocked && f.miso.size() == f.clocked && f.deadline == deadline,
              "preparation MOSI and RX");
    }
    Work next(rig.owner);
    check(next.startSignalQualityPreparation(testWrite,config,deadline,2,1).detail.code == C::NotReady &&
          m.log.size() == trace.frames.size(),"new workspace cannot repeat entry");
    check(rig.finish(work.startSignalQualityCapture(P::B,deadline,2,1)).detail.code == C::Success &&
          rig.owner.signalQualityState().captured == 2,"B has a capture before resetting A");
    for (auto scope : {ResetScope::PhyA,ResetScope::PhyB}) {
        Controller::Reset reset(rig.owner);
        auto result = reset.start(scope,deadline,2);
        for (unsigned i = 0; i < 10 && result.detail.code == C::Pending; ++i) {
            m.bus.advance(102);
            result = reset.check();
        }
        const auto state = rig.owner.signalQualityState();
        const auto calls = m.log.size();
        check(next.startSignalQualityCapture(P::B,deadline,2,1).detail.code == C::NotReady &&
              next.startSignalQualityRead(P::B,deadline,2,1).detail.code == C::NotReady &&
              !state.captured && m.log.size() == calls,"either PHY reset invalidates both channels");
        check(result.detail.code == C::Success && !state.prepared &&
              state.testMode == (scope == ResetScope::PhyA ? 2 : 0) && state.touched == state.testMode,
              "selected reset clears only its own assumed test mode");
    }
}

void lostReply(Part p) {
    Rig rig(p), other(p);
    const QualityTrace trace(p.direct(),0,21);
    auto& m = rig.m;
    m.testWriteRegister = 21;
    const auto call = trace.launches[6]+1; // First poll after issuing A's PHY_TSTWRITE.
    m.fault(call).loseAfter = 0;
    const auto r = rig.finish(rig.work.startSignalQualityPreparation(21,config,deadline,2,1),6000);
    m.finishMi();
    check(r.detail.code == C::LengthMismatch && flags(r.detail.open,true,true,!p.direct(),true) &&
          r.signal && r.signal->completed == 6 &&
          r.signal->state.testMode == 3 && !r.signal->state.prepared && r.write == Effect::Possible &&
          m.log.size() == call && m.miWrites == 7 && m.extended[0].dcq.step == 4 &&
          m.extended[1].dcq.step == 3 && !other.owner.signalQualityState().touched,
          "independent controller and lost test-write reply");
    check(rig.work.startSignalQualityPreparation(21,config,deadline,2,1).detail.code == C::NotReady &&
          m.log.size() == call && rig.owner.notify(OwnerEvent::BusLoss) &&
          rig.owner.signalQualityState().testMode == 3,"bus loss cannot clear recovery");
    m.reset();
    check(rig.owner.notify(OwnerEvent::ExternalReset) && !rig.owner.signalQualityState().touched &&
          rig.owner.startup(deadline,{2,1,1}).detail.code == C::Success &&
          rig.finish(rig.work.startSignalQualityPreparation(21,config,deadline,2,1),6000).detail.code ==
              C::Success,"explicit external reset permits fresh preparation");
}

void switchFaults(Part p) {
    const QualityTrace trace(p.direct(),2,21);
    // Interrupt every PHY change, including the return to remapped A
    // after B has latched its configuration. No MI command on the new
    // target has started at the PHY address CSR launch.
    for (unsigned i = 1; i <= 10; ++i) {
        Rig rig(p,3);
        auto& m = rig.m;
        m.testWriteRegister = 21;
        const auto call = trace.selections.at(i);
        m.fault(call).loseAfter = 0;
        const auto r = rig.finish(rig.work.startSignalQualityPreparation(21,config,deadline,2,1),6000);
        const bool indirect = i == 10;
        const auto completed = indirect ? 73u : i;
        const auto reg = indirect ? 13 : i == 6 || i == 7 ? 21 : 20;
        check(r.detail.code == C::LengthMismatch && flags(r.detail.open,true,false,!p.direct(),true) &&
              r.address == 0x512 && r.phyAddress == (i % 2 ? 1 : 2) && r.registerNumber == reg &&
              r.read == Effect::None && r.write == Effect::None &&
              !r.readStatus && !r.writeStatus && !r.readPolls && !r.writePolls &&
              (indirect ? r.mmd && r.mmd->selector.index == 22 &&
                          r.mmd->commands == std::array<Effect,8>{} : !r.mmd),
              "PHY switch never attributes the previous transfer to its next target");
        check(r.signal && !r.signal->state.prepared && r.signal->completed == completed &&
              r.signal->state.touched == (i == 1 ? 1 : 3) &&
              r.signal->state.testMode == (i < 5 ? 0 : i == 5 ? 1 : 3) &&
              m.extended[2].dcq.activeConfig == 0x146E &&
              m.extended[1].dcq.activeConfig == (indirect ? 0xAB65 : 0x146E) &&
              m.miWrites + m.miReads == completed && m.log.size() == call,
              "PHY switch retains cumulative effects and stops on reply loss");
    }
}

void interruptions(Part p) {
    const QualityTrace trace(p.direct(),0,21);
    constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                        C::Invalidated,C::CleanupError};
    // Interrupt the second rising edge and the last configuration write.
    for (unsigned command : {4u,135u}) for (unsigned k = 0; k < std::size(codes); ++k) {
        Rig rig(p);
        auto& m = rig.m;
        m.testWriteRegister = 21;
        const auto call = trace.launches[command];
        auto& f = m.fault(call);
        if (!k) f.refuse = true;
        if (k == 1) f.stopAfter = trace.frames[call-1].size()-1;
        if (k == 2) f.loseAfter = 0;
        if (k == 3) f.lateAfter = 1;
        if (k == 4) f.resetAfter = trace.frames[call-1].size();
        if (k == 5) f.releaseAfter = 1;
        const auto r = rig.finish(rig.work.startSignalQualityPreparation(21,config,deadline,2,1),6000);
        const auto& d = r.detail;
        const auto mode = command == 4 ? (k ? 1 : 0) : 3;
        check(d.code == codes[k] && d.attempts == call && m.log.size() == call &&
              m.bus.sessions == call - (k ? 0u : 1u) && !r.data && !r.restored &&
              flags(d.open,true,k != 0,k && !p.direct(),k != 0,k == 5) && d.attempt.lateReturn() == (k == 3) &&
              d.nativeError == (k ? 0 : -9) && d.cleanupError == (k == 5 ? -6 : 0) &&
              r.write == (k ? Effect::Possible : Effect::None) && r.signal &&
              r.signal->completed == command && !r.signal->state.prepared &&
              r.signal->state.touched == 3 && r.signal->state.testMode == mode &&
              rig.work.check().detail.code == C::InvalidRequest,"launch faults preserve possible effects");
        check(rig.work.startSignalQualityPreparation(21,config,deadline,2,1).detail.code ==
              C::NotReady && m.log.size() == call,"no repeated preparation after failure");
    }
}

constexpr auto captureOp = Operation::SignalQualityCapture;
constexpr auto readOp = Operation::SignalQualityRead;

void prepareRig(Rig& rig) {
    rig.m.testWriteRegister = 21;
    const auto r = rig.finish(rig.work.startSignalQualityPreparation(21,config,deadline,2,1),6000);
    check(r.detail.code == C::Success && rig.owner.signalQualityState().captured == 0,
          "preparation alone does not capture");
    rig.m.log.clear();
    rig.m.bus.sessions = 0;
}

MiiResult measure(Work& work, P phy, Operation op) {
    auto r = op == captureOp ? work.startSignalQualityCapture(phy,deadline,2,1) :
                               work.startSignalQualityRead(phy,deadline,2,1);
    check(r.detail.attempts <= 2,"bounded capture or read start");
    for (unsigned n = 0; n < 1500 && r.detail.code == C::Pending; ++n) {
        const auto attempts = r.detail.attempts;
        check(r.signal && !r.signal->sample && !r.data &&
              work.startSignalQualityCapture(phy,deadline,2,1).detail.code == C::Busy,
              "private words while pending");
        r = work.check();
        check(r.detail.attempts-attempts <= 3,"bounded capture or read check");
    }
    check(r.detail.code != C::Pending && r.detail.operation == op &&
          work.check().detail.code == C::InvalidRequest,"terminal measurement");
    return r;
}

MiiResult exact(Rig& rig, Work& work, P phy, Byte address, Operation op) {
    auto& m = rig.m;
    const bool direct = m.map.pdi == 0x82;
    const QualityTrace trace(direct,address,op);
    const auto reads = m.miReads, writes = m.miWrites;
    const auto count = m.extended[address].dcq.captures;
    const bool trigger = op == captureOp;
    const auto r = measure(work,phy,op);
    check(r.detail.code == C::Success && flags(r.detail.open) && r.signal &&
          r.signal->completed == (trigger ? 7u : 35u) && r.signal->sample.has_value() != trigger &&
          r.phyAddress == address && r.mmd && r.mmd->selector.index == (trigger ? 21u : 20u) &&
          r.restored && r.release == Effect::Completed && !m.core[0x517] &&
          (trigger ? r.write == Effect::Completed && r.data == 0x8000 :
                     r.read == Effect::Completed && !r.data),"verified capture or full read");
    check(m.miReads-reads == (trigger ? 3u : 20u) && m.miWrites-writes == (trigger ? 4u : 15u) &&
          m.extended[address].dcq.captures == count + unsigned(trigger) &&
          m.log.size() == (trigger ? 132u : 558u)*(direct ? 1u : 4u) && m.log.size() == trace.frames.size() &&
          r.detail.attempts == m.log.size() && m.bus.sessions == m.log.size(),"measurement effects and bounds");
    std::size_t bytes{};
    for (std::size_t n = 0; n < trace.frames.size() && n < m.log.size(); ++n) {
        const auto& f = m.log[n];
        bytes += trace.frames[n].size();
        check(f.requested == trace.frames[n] && f.clocked == trace.frames[n].size() && f.released &&
              f.reported.received == f.clocked && f.miso.size() == f.clocked && f.deadline == deadline,
              "measurement MOSI, CS and RX");
    }
    check(r.detail.sent == bytes && r.detail.received == bytes,"measurement wire totals");
    m.log.clear();
    m.bus.sessions = 0;
    return r;
}

void measurements(Part p, Byte mode) {
    Rig rig(p,mode), other(p,mode);
    prepareRig(rig);
    auto& m = rig.m;
    const Byte a = mode == 3 ? 2 : 0;
    Work work(rig.owner); // Preparation belongs to the controller.
    for (auto phy : {P::External,static_cast<P>(255)})
        check(work.startSignalQualityCapture(phy,deadline,2,1).detail.code == C::InvalidRequest &&
              work.startSignalQualityRead(phy,deadline,2,1).detail.code == C::InvalidRequest,
              "integrated PHY only");
    check(work.startSignalQualityCapture(P::A,deadline,1,1).detail.code == C::InvalidRequest &&
          work.startSignalQualityRead(P::A,deadline,2,0).detail.code == C::InvalidRequest &&
          work.startSignalQualityRead(P::A,deadline,2,1).detail.code == C::NotReady && m.log.empty(),
          "invalid limits and uncaptured read silent");
    m.signalSample(a,0,511,63);
    m.signalSample(a,0x7654,100,2);
    exact(rig,work,P::A,a,captureOp);
    check(rig.owner.signalQualityState().captured == 1 && !m.extended[1].dcq.captures &&
          work.startSignalQualityRead(P::B,deadline,2,1).detail.code == C::NotReady && m.log.empty() &&
          other.work.startSignalQualityCapture(P::A,deadline,2,1).detail.code == C::NotReady &&
          other.m.log.empty(),"channel and controller isolation");
    m.signalSample(a,0xABCD,60,1);
    m.signalSample(1,0xFFFF,0x201,64);
    exact(rig,work,P::B,1,captureOp);
    check(rig.owner.signalQualityState().captured == 3,"both captures retained");
    auto r = exact(rig,work,P::A,a,readOp);
    if (!r.signal || !r.signal->sample) return;
    const auto sample = *r.signal->sample;
    check(sample.meanError == 0x7654 && sample.mseWord == 100 && sample.worstMseWord == 511 &&
          sample.indexWord == 12 && sample.peakWord == 0x3F02 && sample.worst().mseValid &&
          sample.current().index == 6,"A captured independently of live values");
    r = exact(rig,work,P::B,1,readOp);
    check(r.signal && r.signal->sample && r.signal->sample->meanError == 0xFFFF &&
          !r.signal->sample->current().mseValid && r.signal->sample->current().mse == 1 &&
          r.signal->sample->worst().peakStatus == PeakStatus::Invalid,
          "B invalid MSE and peak preserve raw data");
    exact(rig,work,P::A,a,captureOp);
    r = exact(rig,work,P::A,a,readOp);
    check(r.signal && r.signal->sample && r.signal->sample->worstMseWord == 60 &&
          r.signal->sample->indexWord == 0xEE && r.signal->sample->peakWord == 0x101,
          "capture restarts the worst interval");
    m.signalSample(1,0,0,255);
    exact(rig,work,P::B,1,captureOp);
    r = exact(rig,work,P::B,1,readOp);
    check(r.signal && r.signal->sample && r.signal->sample->peakWord == 0xFFFF &&
          r.signal->sample->current().peakStatus == PeakStatus::NotReady,"both peak bytes not ready");
    check(rig.owner.startup(deadline,{2,1,1}).detail.code == C::Success,"repeat startup");
    const auto calls = m.log.size();
    const auto state = rig.owner.signalQualityState();
    check(!state.prepared && !state.captured && state.testMode == 3 &&
          work.startSignalQualityRead(P::B,deadline,2,1).detail.code == C::NotReady &&
          work.startSignalQualityCapture(P::A,deadline,2,1).detail.code == C::NotReady &&
          m.log.size() == calls,"new startup invalidates samples but cannot exit test mode");
}

#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
void phyPower(Part p) {
    Rig rig(p,3);
    prepareRig(rig);
    auto& work = rig.work;
    exact(rig,work,P::A,2,captureOp);
    exact(rig,work,P::B,1,captureOp);
    const auto unchanged = rig.finish(work.startPhyPowerDown(P::A,false,deadline,2,1));
    check(unchanged.detail.code == C::Success && unchanged.write == Effect::None &&
          rig.owner.signalQualityState().captured == 3,"no change preserves captures");
    for (bool down : {true,false}) {
        const auto r = rig.finish(work.startPhyPowerDown(P::A,down,deadline,2,1));
        const auto state = rig.owner.signalQualityState();
        const auto calls = rig.m.log.size();
        check(r.detail.code == C::Success && r.write == Effect::Completed &&
              rig.m.powerDownResets[2] == unsigned(!down) && !state.prepared && !state.captured &&
              state.testMode == 3 && state.touched == 3 &&
              work.startSignalQualityRead(P::B,deadline,2,1).detail.code == C::NotReady &&
              work.startSignalQualityCapture(P::A,deadline,2,1).detail.code == C::NotReady &&
              work.startSignalQualityPreparation(21,config,deadline,2,1).detail.code == C::NotReady &&
              rig.m.log.size() == calls,"power change invalidates both captures and retains test masks");
    }
}
#endif

#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
void energyDetection(Part p) {
    Rig rig(p,3);
    Controller::Wake saved(rig.owner);
    auto observation = saved.startObserve(P::B,deadline,2,1);
    while (observation.detail.code == C::Pending) observation = saved.check();
    check(observation.detail.code == C::Success,"save B before preparing both PHYs");
    prepareRig(rig);
    check(saved.startAcknowledge(deadline,2,1).detail.code == C::Invalidated && rig.m.log.empty(),
          "preparation also invalidates B without an acknowledgement exchange");
    exact(rig,rig.work,P::A,2,captureOp);
    exact(rig,rig.work,P::B,1,captureOp);
    Controller::Wake w(rig.owner);
    WakeRequest q{P::A,wake::energy,
                  {WakePin::Irq,p.device == Device::Lan9254 ? PinPackage::Tqfp80 : PinPackage::Qfn64}};
    auto r = w.startArm(q,deadline,2,1);
    while (r.detail.code == C::Pending) r = w.check();
    const auto state = rig.owner.signalQualityState();
    check(r.detail.code == C::Success && state.testMode == 3 && state.touched == 3 &&
          !state.prepared && !state.captured,"energy mode invalidates captures and retains test state");
}
#endif

void measurementFaults(Part p, Operation op) {
    const QualityTrace trace(p.direct(),1,op);
    constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                        C::Invalidated,C::CleanupError,C::LengthMismatch,C::LengthMismatch};
    for (unsigned k = 0; k < std::size(codes); ++k) {
        Rig rig(p);
        prepareRig(rig);
        auto& m = rig.m;
        auto& work = rig.work;
        m.signalSample(1,77,80,21);
        exact(rig,work,P::B,1,captureOp);
        // A successful prior read must never leak through a failed one.
        exact(rig,work,P::B,1,readOp);
        m.signalSample(1,88,10,12);
        const bool released = k == 7;
        // Lose the reply to the first poll after acceptance, or the final
        // release readback. The other faults target the last MI launch.
        const auto call = released ? trace.frames.size() : trace.launches.back() + unsigned(k == 6);
        auto& f = m.fault(call);
        if (!k) f.refuse = true;
        if (k == 1) f.stopAfter = trace.frames[call-1].size()-1;
        if (k == 2 || k >= 6) f.loseAfter = 0;
        if (k == 3) f.lateAfter = 1;
        if (k == 4) f.resetAfter = trace.frames[call-1].size();
        if (k == 5) f.releaseAfter = 1;
        const auto r = measure(work,P::B,op);
        m.finishMi();
        const auto& d = r.detail;
        const bool pending = k && !released;
        const bool uncertainWrite = pending && (!p.direct() || k != 6 || op == captureOp);
        const auto progress = released ? Effect::Completed : k ? Effect::Possible : Effect::None;
        check(d.code == codes[k] && d.attempts == call && m.log.size() == call &&
              m.bus.sessions == call - unsigned(!k) && !r.data && r.signal && !r.signal->sample &&
              !r.signal->state.captured && !r.signal->state.prepared && r.signal->state.testMode == 3 &&
              r.signal->completed == trace.launches.size()-unsigned(!released) &&
              (op == captureOp ? r.write : r.read) == progress && r.restored == released &&
              flags(d.open,true,pending,pending && !p.direct(),uncertainWrite,k == 5) && d.attempt.lateReturn() == (k == 3) &&
              d.nativeError == (k ? 0 : -9) && d.cleanupError == (k == 5 ? -6 : 0),
              "failed measurement withholds data and retains recovery obligations");
        const unsigned captures = k == 4 ? 0u : 1u + unsigned((k >= 6 || (p.direct() && (k == 2 || k == 3))) && op == captureOp);
        check(m.extended[1].dcq.captures == captures && !m.extended[0].dcq.captures &&
              work.startSignalQualityCapture(P::B,deadline,2,1).detail.code == C::NotReady &&
              work.startSignalQualityRead(P::B,deadline,2,1).detail.code == C::NotReady &&
              m.log.size() == call,"no replay of possible trigger or reuse of stale sample");
    }
}

void staleGeneration(Part p) {
    Rig rig(p);
    prepareRig(rig);
    auto& m = rig.m;
    exact(rig,rig.work,P::A,0,captureOp);
    m.reset();
    const auto r = rig.work.startSignalQualityRead(P::A,deadline,2,1);
    check(r.detail.code == C::Invalidated && m.log.empty() && r.signal && !r.signal->sample &&
          !r.signal->state.prepared && !r.signal->state.captured && r.signal->state.testMode == 3,
          "generation change before CS cannot authorize old capture or prove test exit");
}

void delayed(Part p) {
    Rig rig(p);
    auto& m = rig.m;
    auto& work = rig.work;
    m.testWriteRegister = 21;
    m.miReadDelay = m.miWriteDelay = 2;
    m.busyReads = 1;
    check(work.startSignalQualityPreparation(21,config,m.bus.nowUs+500,3,2).detail.code == C::Deadline &&
          m.log.empty(),"reserve all preparation writes and cleanup before CS");
    auto r = rig.finish(work.startSignalQualityPreparation(21,config,deadline,3,2),7000);
    check(r.detail.code == C::Success && r.detail.attempts == (1808+136*3)*5 &&
          r.readPolls == 3 && r.writePolls == 3,"preparation at both poll limits");
    m.log.clear();
    m.bus.sessions = 0;
    check(work.startSignalQualityCapture(P::A,m.bus.nowUs+100,2,1).detail.code == C::Deadline &&
          m.log.empty(),"reserve the whole capture before CS");
    m.signalSample(0,456,110,3);
    r = rig.finish(work.startSignalQualityCapture(P::A,deadline,3,2),500);
    check(r.detail.code == C::Success && r.detail.attempts == (118+7*3)*5 &&
          r.readPolls == 3 && r.writePolls == 3,"capture at both poll limits");
    const auto calls = m.log.size();
    check(work.startSignalQualityRead(P::A,m.bus.nowUs+500,2,1).detail.code == C::Deadline &&
          m.log.size() == calls,"reserve five reads before CS");
    r = rig.finish(work.startSignalQualityRead(P::A,deadline,3,2),2000);
    check(r.detail.code == C::Success && r.detail.attempts == (488+35*3)*5 &&
          r.readPolls == 3 && r.writePolls == 3 && r.signal && r.signal->sample &&
          r.signal->sample->meanError == 456,"read at both poll limits");
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    r = rig.finish(work.startMaintenance({P::A,Medium::Copper,PhyLink::Down,PhyAction::SoftReset},
                                         deadline,2,3,2),1000);
    const auto state = rig.owner.signalQualityState();
    check(r.detail.code == C::Success && !state.prepared && !state.captured && state.testMode == 2 &&
          state.touched == 2,"soft reset discards capture and clears A only");
#endif
}

void settings() {
    SignalQualitySettings s{};
    check(s.enabledWord() == 0x146E &&
          s.thresholds == std::array<Word,7>{0xA3,0x82,0x67,0x52,0x41,0x34,0x29},"reset settings");
    for (unsigned fields = 0; fields < 8192; ++fields) {
        s.mseFilter = fields % 32;
        s.mseScale = fields / 32 % 4;
        s.peakFilter = fields / 128 % 16;
        s.peakScale = fields / 2048;
        check(s.enabledWord() == 256 * (fields / 32) + 96 + fields % 32,
              "square and enable set, reset clear, independent scales and filters");
    }
    s.thresholds.fill(511);
    check(s.enabledWord() == 0xFF7F,"largest settings");
    auto overflow = [&](Word& field) {
        const auto saved = field;
        for (auto value : {saved+1,0x10000u,0xFFFFFFFFu}) {
            field = value;
            check(!s.enabledWord(),"invalid field refused before narrowing");
        }
        field = saved;
    };
    overflow(s.mseFilter);
    overflow(s.mseScale);
    overflow(s.peakFilter);
    overflow(s.peakScale);
    for (auto& threshold : s.thresholds) overflow(threshold);
}

void reading(SignalQualityReading r, unsigned mse, unsigned index, unsigned peak) {
    const auto status = peak < 64 ? PeakStatus::Valid :
                        peak < 255 ? PeakStatus::Invalid : PeakStatus::NotReady;
    check(r.mse == mse % 512 && r.mseValid == (mse % 1024 < 512) &&
          r.index == index && r.peak == peak && r.peakStatus == status,
          "independent validity, raw data and SQI");
}

void captures() {
    // Each column visits all 16-bit words in a different order.
    for (unsigned raw = 0; raw < 65536; ++raw) {
        const auto mse = static_cast<std::uint16_t>(raw);
        const auto worst = static_cast<std::uint16_t>(65535 - raw);
        const auto indices = static_cast<std::uint16_t>(raw * 17 + 3);
        const auto peaks = static_cast<std::uint16_t>(raw * 257 + 19);
        const SignalQuality sample{0xBCDE,mse,worst,indices,peaks};
        reading(sample.current(),mse,indices / 2u % 8,peaks % 256u);
        reading(sample.worst(),worst,indices / 32u % 8,peaks / 256u);
        check(sample.meanError == 0xBCDE && sample.mseWord == mse && sample.worstMseWord == worst &&
              sample.indexWord == indices && sample.peakWord == peaks,"preserve the complete capture");
    }
    const SignalQuality limits{0,511,0x200,0xF1,0xFF40};
    reading(limits.current(),511,0,64);
    reading(limits.worst(),512,7,255);
}
#else
static_assert(!hasPreparation<Work> && !hasCapture<Work> && !hasRead<Work>);
#endif
} // namespace

int main() {
    for (auto part : mii_test::parts) rawAccess(part);
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    settings();
    captures();
    const auto exercise = [](Part p) {
        prepare(p,0,21);
        if (!p.first()) {
            prepare(p,3,19);
            lostReply(p);
            switchFaults(p);
            interruptions(p);
            measurements(p,0);
            measurements(p,3);
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
            phyPower(p);
#endif
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
            energyDetection(p);
#endif
            measurementFaults(p,captureOp);
            measurementFaults(p,readOp);
            staleGeneration(p);
            if (!p.direct()) delayed(p);
        }
    };
    for (auto p : mii_test::parts) exercise(p);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,[](Part q) {
            prepare(q,0,21);
            measurements(q,3);
        });
        exercise(p);
    }
#endif
#endif
    return mii_test::failures ? 1 : 0;
}
