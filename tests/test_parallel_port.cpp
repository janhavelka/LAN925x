#include "../examples/esp_idf_bringup/main/ParallelPort.h"

#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS

#include <cstdio>
#include <vector>

namespace {
using namespace lan925x;
using namespace bringup;
using Code = OperationCode;

unsigned failures{};
void check(bool value, const char* message) {
    if (!value) {
        ++failures;
        std::fprintf(stderr, "%s\n", message);
    }
}

ParallelBoard board(bool wide, bool direct, bool handshake = false) {
    ParallelBoard b{
        {{1,2,4,5,6,7,8,9}, 10,11,12,13,14},
        {Device::Lan9253, static_cast<std::uint8_t>((direct ? 0x92u : 0x8Au) + unsigned(wide)),
         0, static_cast<std::uint8_t>(wide ? 16 : 8), ParallelAddressing::DualLatch},
        0x1234, {0x5678, 0, 1}};
    // The test explicitly leaves unused pins absent.
    for (unsigned i = 8; i < b.pins.ad.size(); ++i) b.pins.ad[i] = -1;
    if (wide) {
        const int hi[]{15,16,17,18,21,38,39,40};
        for (unsigned i = 0; i < 8; ++i) b.pins.ad[i + 8] = hi[i];
        if (direct) {
            b.pins.be = {41,42};
            b.profile.byteEnablesConnected = true;
        }
    }
    if (handshake) {
        b.pins.wait = 47;
        b.profile.wait = ParallelWait::OpenDrain;
    }
    b.profile.qualifyAle = direct;
    return b;
}

struct Fake {
    struct Edge { int pin; bool high; unsigned ad; unsigned outputs; std::int64_t ns; };
    ParallelBoard b;
    std::array<bool, 49> levels{}, outputs{};
    std::vector<Edge> edges;
    std::int64_t ns{};
    std::int64_t lastReadEnd{-100};
    std::uint32_t generation{};
    unsigned configCalls{}, waitReads{}, dataReads{}, readStrobes{}, writeStrobes{};
    unsigned hi{}, lo{};
    int configError{};
    bool locked{}, stuckWait{}, stuckIdle{}, expireAfterSample{}, resetAfterSample{}, contentions{};
    bool expireAfterHigh{}, resetAfterHigh{}, resetDuringWait{}, slowAck{};
    unsigned customSample{0xA56C};
    bool serveProbe{};

    explicit Fake(ParallelBoard board) : b(board) {}

    bool high(int pin) const { return levels[static_cast<unsigned>(pin)]; }

    bool selected() const { return high(b.pins.cs) == b.profile.selectHigh; }

    bool readActive() const {
        if (b.profile.strobes == ParallelStrobes::DirectionEnable)
            return high(b.pins.wr) == b.profile.writeHigh && high(b.pins.rd) == b.profile.readHigh;
        return high(b.pins.rd) == b.profile.readHigh;
    }

    bool writeActive() const { return high(b.pins.wr) == b.profile.writeHigh && !readActive(); }

    unsigned ad() const {
        unsigned value{};
        for (unsigned i = 0; i < b.profile.dataBits; ++i)
            if (high(b.pins.ad[i])) value |= 1u << i;
        return value;
    }

    unsigned driving() const {
        unsigned mask{};
        for (unsigned i = 0; i < b.profile.dataBits; ++i)
            if (outputs[static_cast<unsigned>(b.pins.ad[i])]) mask |= 1u << i;
        return mask;
    }

    bool park() const {
        return !selected() && !readActive() && !writeActive() && !driving() &&
               high(b.pins.aleLow) != b.profile.aleHigh && high(b.pins.aleHigh) != b.profile.aleHigh;
    }

    int configureInputs(std::uint64_t mask) {
        ++configCalls;
        check(mask == parallelPinMask(b), "exact configured GPIO mask");
        return configError;
    }

    SpiObservation observe() const { return {ns / 1000, generation}; }
    bool maskInterrupts() {
        check(!locked, "no nested interrupt sections");
        locked = true;
        return false;
    }
    void restoreInterrupts(bool restore) { locked = restore; }

    void output(int pin, bool enabled) {
        outputs[static_cast<unsigned>(pin)] = enabled;
        contentions |= driving() && ((selected() && readActive()) || ns < lastReadEnd + 9);
        if (enabled && !locked) {
            check(pin != b.pins.wait && !driving(), "open enables only idle control outputs");
            check(!selected() && !readActive() && !writeActive(), "preset controls before enabling outputs");
        }
    }

    void level(int pin, bool value) {
        const bool wasReading = selected() && readActive();
        const bool wasWriting = selected() && writeActive();
        const bool changed = high(pin) != value;
        levels[static_cast<unsigned>(pin)] = value;
        if (!locked || !changed) return;
        edges.push_back({pin,value,ad(),driving(),ns});
        if (pin == b.pins.aleHigh && value != b.profile.aleHigh) {
            hi = ad() & driving();
            if (expireAfterHigh) ns += 1000;
            if (resetAfterHigh) ++generation;
        }
        if (pin == b.pins.aleLow && value != b.profile.aleHigh) lo = ad() & driving();
        if (selected() && readActive() && !wasReading) {
            ++readStrobes;
            waitReads = 0;
            contentions |= driving() != 0;
        }
        if (selected() && writeActive() && !wasWriting) {
            ++writeStrobes;
            waitReads = 0;
            check(driving() == (1u << b.profile.dataBits) - 1, "write data valid at leading edge");
        }
        if (wasReading && (!selected() || !readActive())) lastReadEnd = ns;
    }

    void waitNs(unsigned interval) { ns += interval; }

    bool sample(int pin) {
        check(locked && selected() && (readActive() || writeActive()), "sample only under active CS and strobe");
        if (pin == b.pins.wait) {
            ++waitReads;
            if (resetDuringWait && waitReads == 1) ++generation;
            const bool waiting = stuckWait || (!stuckIdle && waitReads <= 2);
            if (!waiting && slowAck) ns += 9000;
            return waiting == b.profile.waitHigh;
        }

        check(readActive() && !driving(), "read samples with host data pins released");
        unsigned value = customSample;
        if (serveProbe) {
            const unsigned address = (hi * 256 + lo) << unsigned(b.profile.dataBits == 16);
            const unsigned base = address & ~3u;
            const unsigned map = b.profile.pdi >= 0x90 ? 0x3000u : 0u;
            const unsigned word = base == map + 0x64 ? 0x87654321u :
                base == map + 0x74 ? 0x08000000u : base == map + 0x50 ? 0x92531234u : 0;
            value = word >> (8 * (address & 3u));
        }
        if (!dataReads++ && resetAfterSample) ++generation;
        if (expireAfterSample) ns += 1000;
        for (unsigned i = 0; i < b.profile.dataBits; ++i)
            if (pin == b.pins.ad[i]) return (value & (1u << i)) != 0;
        return false;
    }

    const Edge* edge(int pin, bool value) const {
        const auto it = std::find_if(edges.begin(),edges.end(),[&](const auto& e) {
            return e.pin == pin && e.high == value;
        });
        return it == edges.end() ? nullptr : &*it;
    }
};

ParallelCycle planned(const ParallelBoard& b, ParallelDirection dir) {
    ParallelAccess access{b.profile.pdi >= 0x90 ? ParallelTarget::CoreUnit : ParallelTarget::SystemDword,
                          dir, static_cast<std::uint16_t>(b.profile.pdi >= 0x90 ? 0x1FFF : 0x150), 0x7D};
    if (b.profile.pdi >= 0x90) access.coreBytes = 1;
    else access.unitCount = static_cast<std::uint8_t>(32 / b.profile.dataBits);
    const auto plan = planParallel(b.profile,access,{true});
    check(plan.status == ParallelStatus::Ready, "cycle from the production planner");
    return plan.cycles[0];
}

void exercise(ParallelBoard b) {
    Fake io(b);
    ParallelGpioPort port(io);
    check(io.configCalls == 0 && io.edges.empty(), "constructor is silent");
    check(port.open(b) == 0 && io.park(), "open leaves idle controls and input data");
    const auto cb = port.port();
    auto read = planned(b,ParallelDirection::Read);
    auto write = planned(b,ParallelDirection::Write);
    constexpr std::int64_t end = 100;
    check(cb.latchAddress(cb.context,b.profile,write,end).code == Code::InvalidRequest &&
          io.edges.empty(), "a write as the first cycle is refused before pin edges");
    check(cb.latchAddress(cb.context,b.profile,read,end).code == Code::Success &&
          !io.driving() && !io.readActive() && !io.writeActive(), "latch releases AD before data");
    std::uint16_t sample{};
    const auto got = cb.readUnit(cb.context,b.profile,read,sample,end);
    check(got.code == Code::Success && got.received == read.dataBytes && got.sent == 0 &&
          sample == (read.dataBytes == 1 ? 0x6C : 0xA56C) && io.readStrobes == 1 &&
          io.park() && !io.contentions, "one read and exact physical sample width");
    const auto* high = io.edge(b.pins.aleHigh,!b.profile.aleHigh);
    const auto* low = io.edge(b.pins.aleLow,!b.profile.aleHigh);
    const bool enb = b.profile.strobes == ParallelStrobes::DirectionEnable;
    const auto* strobe = io.edge(enb ? b.pins.wr : b.pins.rd,
                                enb ? b.profile.writeHigh : b.profile.readHigh);
    const auto* off = io.edge(enb ? b.pins.wr : b.pins.rd,
                             enb ? !b.profile.writeHigh : !b.profile.readHigh);
    const auto* cs = io.edge(b.pins.cs,b.profile.selectHigh);
    check(high && low && strobe && off && cs && high < low && low < strobe && cs < strobe &&
          (b.profile.qualifyAle ? cs < high : low < cs) &&
          (high->ad & high->outputs) == read.address[0].value &&
          (low->ad & low->outputs) == read.address[1].value &&
          high->outputs == read.address[0].mask && low->outputs == read.address[1].mask &&
          strobe->ns >= low->ns + read.timing.addressHoldNs + read.timing.aleToStrobeNs &&
          (read.waitForAck || off->ns >= strobe->ns + read.timing.fixedActiveNs) &&
          io.ns >= off->ns + read.timing.recoveryNs, "ALE, CS, RD and turnaround follow the cycle");
    check(cb.releaseBus(cb.context,b.profile,read,end).code == Code::Success, "read retired");

    io.edges.clear();
    check(cb.latchAddress(cb.context,b.profile,write,end).code == Code::Success, "write address");
    const auto sent = cb.writeUnit(cb.context,b.profile,write,end);
    const auto* wr = io.edge(b.pins.wr,b.profile.writeHigh);
    check(sent.code == Code::Success && sent.sent == write.dataBytes && !sent.received &&
          wr && wr->ad == write.output && io.writeStrobes == 1 && io.park() && !io.contentions,
          "one write strobe with planner output and clean turnaround");
    check(cb.releaseBus(cb.context,b.profile,write,end).code == Code::Success &&
          !io.locked, "write retired and interrupt state restored");
}

void refusals() {
    const auto good = board(false,false);
    for (int badPin : {-1, 0, 3, 10, 19, 20, 22, 26, 33, 37, 43, 44, 45, 46, 49}) {
        auto bad = good;
        bad.pins.ad[0] = badPin;
        Fake io(bad);
        ParallelGpioPort port(io);
        check(port.open(bad) != 0 && !io.configCalls, "bad, reserved, duplicate or omitted GPIO is silent");
    }
    for (auto addressing : {ParallelAddressing::SingleLatch, ParallelAddressing::Indexed,
                            ParallelAddressing::Separate}) {
        auto bad = good;
        bad.profile.addressing = addressing;
        Fake io(bad);
        ParallelGpioPort port(io);
        check(port.open(bad) != 0 && !io.configCalls, "unsupported addressing refused before GPIO");
    }
    auto bad = board(true,true,true);
    bad.pins.wait = -1;
    check(!valid(bad), "WAIT assignment required");
    bad = board(true,true,true);
    bad.pins.be[0] = -1;
    check(!valid(bad), "declared BE assignment required");
    Fake io(good);
    ParallelGpioPort port(io);
    io.configError = -91;
    check(port.open(good) == -91 && io.edges.empty(), "GPIO setup failure preserves native error");
}

void interrupted() {
    const auto b = board(false,true,true);
    const auto read = planned(b,ParallelDirection::Read);
    for (auto failure : {0, 1, 2, 3, 4}) {
        Fake io(b);
        ParallelGpioPort port(io);
        check(port.open(b) == 0, "fault setup");
        const auto cb = port.port();
        check(cb.latchAddress(cb.context,b.profile,read,100).code == Code::Success, "fault address");
        io.stuckWait = failure == 0;
        io.stuckIdle = failure == 1;
        io.expireAfterSample = failure == 2;
        io.resetAfterSample = failure == 3;
        const auto end = failure == 4 ? 1 : 8;
        if (failure == 4) io.ns = 1000;
        std::uint16_t sample = 0xFFFF;
        const auto r = cb.readUnit(cb.context,b.profile,read,sample,end);
        const auto release = cb.releaseBus(cb.context,b.profile,read,end);
        check(release.code == Code::Success && io.park() && !io.contentions && sample == 0xFFFF &&
              io.readStrobes == unsigned(failure != 4) &&
              r.code == (failure == 3 ? Code::Invalidated : Code::Deadline),
              "timeout, reset or stop between callbacks retires without publishing a sample");
        if (failure < 2)
            check(r.nativeError != 0 && r.deviceEffectPossible && !r.received &&
                  io.waitReads == 32 && !release.open.busNotReleased, "WAIT faults are bounded and clean up");
        if (failure == 4)
            check(r.attempt.clocks == ClockActivity::NotStarted && release.attempt.deadlineReached,
                  "stop between callbacks never asserts RD");
    }
}

void stoppedPhases() {
    const auto b = board(false,true,true);
    const auto read = planned(b,ParallelDirection::Read);
    for (bool reset : {false,true}) {
        Fake io(b);
        ParallelGpioPort port(io);
        check(port.open(b) == 0, "ALE fault setup");
        const auto cb = port.port();
        io.resetAfterHigh = reset;
        io.expireAfterHigh = !reset;
        const auto r = cb.latchAddress(cb.context,b.profile,read,1);
        check(r.code == (reset ? Code::Invalidated : Code::Deadline) &&
              io.edge(b.pins.aleHigh,!b.profile.aleHigh) &&
              !io.edge(b.pins.aleLow,b.profile.aleHigh) && io.park() && !io.locked,
              "failed ALEHI retires the bus without an ALELO edge");
        check(cb.releaseBus(cb.context,b.profile,read,1).code == Code::Success,
              "release acknowledges completed cleanup after an address fault");
    }

    Fake io(b);
    io.ns = 10000;
    ParallelGpioPort port(io);
    check(port.open(b) == 0, "WAIT and clock fault setup");
    const auto cb = port.port();
    io.ns = 9000;
    check(cb.latchAddress(cb.context,b.profile,read,100).code == Code::ClockError &&
          io.edges.empty(), "clock rollback refuses address before touching GPIO");
    io.ns = 12000;
    check(cb.latchAddress(cb.context,b.profile,read,100).code == Code::Success, "WAIT fault address");
    io.resetDuringWait = true;
    std::uint16_t sample = 0xFFFF;
    const auto r = cb.readUnit(cb.context,b.profile,read,sample,100);
    check(r.code == Code::Invalidated && r.attempt.generationChanged && io.waitReads == 1 &&
          !io.dataReads && !r.received && sample == 0xFFFF && io.park(),
          "generation change during WAIT stops polling before sampling AD");
    check(cb.releaseBus(cb.context,b.profile,read,100).code == Code::Success,
          "WAIT fault leaves no unretired transfer");

    io.resetDuringWait = false;
    io.slowAck = true;
    check(cb.latchAddress(cb.context,b.profile,read,100).code == Code::Success, "late ACK address");
    const auto late = cb.readUnit(cb.context,b.profile,read,sample,100);
    check(late.code == Code::Deadline && late.nativeError == -2 && !late.attempt.deadlineReached &&
          !io.dataReads && sample == 0xFFFF && io.park(), "ACK outside the local WAIT budget is refused");
    check(cb.releaseBus(cb.context,b.profile,read,100).code == Code::Success, "late ACK retires");
}

void probe(bool wide, bool direct) {
    const auto b = board(wide,direct);
    Fake io(b);
    io.serveProbe = true;
    ParallelGpioPort port(io);
    check(port.open(b) == 0, "probe pin setup");
    ParallelBinding binding(port.port(),b.profile);
    Controller controller(binding,b.designRevision,b.startup);
    const auto r = controller.probeHost(6000,3);
    if (!r.matched() || r.detail.attempts != 3u * (wide ? 6u : 12u))
        std::fprintf(stderr, "probe %02X status %u offset %04X value %08X attempts %u strobes %u\n",
                     unsigned(b.profile.pdi), unsigned(r.status), unsigned(r.address),
                     unsigned(r.value.value_or(0)), unsigned(r.detail.attempts), io.readStrobes);
    check(r.matched() && r.detail.attempts == 3u * (wide ? 6u : 12u) &&
          io.readStrobes == (wide ? 6u : 12u) && !io.writeStrobes &&
          io.park() && !io.contentions, "controller probe crosses the GPIO seam with exact native cycles");
}
} // namespace

int main() {
    refusals();
    for (bool wide : {false,true}) {
        for (bool direct : {false,true}) {
            exercise(board(wide,direct));
            probe(wide,direct);
        }
        auto b = board(wide,true,true);
        b.profile.strobes = ParallelStrobes::DirectionEnable;
        b.profile.selectHigh = b.profile.readHigh = b.profile.writeHigh = b.profile.aleHigh = true;
        b.profile.byteEnableHigh = wide;
        b.profile.nonPostedWrite = true;
        b.profile.wait = ParallelWait::PushPull;
        b.profile.waitHigh = true;
        exercise(b);
    }
    interrupted();
    stoppedPhases();
    return failures ? 1 : 0;
}
#else
int main() {}
#endif
