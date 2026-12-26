#include "Client.h"
#include "support/IrqModel.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <string_view>
#include <type_traits>

namespace {
using namespace portable;
using fixture::Byte;
using fixture::Bytes;
using fixture::ChipModel;
using Code = OperationCode;
using Op = Operation;

unsigned failures{};
void check(bool valid, const char* message) {
    if (!valid && ++failures <= 15) std::fprintf(stderr, "FAIL: %s\n", message);
}

struct Part {
    Device device;
    fixture::Map map;
};
constexpr Part parts[]{{Device::Lan9252, fixture::compat52}, {Device::Lan9253, fixture::compat53},
                       {Device::Lan9254, fixture::compat54}};

// One poll per command or grant and two per discovery phase. The FIFO
// bound assumes only one word per grant. Actual bursts are checked below.
struct Limits { unsigned start, next, total; };
Limits limits(Op op, bool first) {
    switch (op) {
    case Op::CompatibilityStartup: return {1, 2, first ? 53u : 57u};
    case Op::FieldRead: return {2, 2, 4};
    case Op::AlEventMaskWrite: return {3, 2, 8};
    case Op::AlEventRead: return {2, 2, 8};
    case Op::ManagerRead: return {2, 2, 16};
    case Op::PramRead:
    case Op::PramWrite: return {3, 2, 60};
    case Op::DcRead: return {2, 2, 8};
    case Op::DiagnosticRead: return {1, 2, first ? 114u : 118u};
    default: check(false, "unbudgeted operation"); return {};
    }
}

struct Meter {
    ChipModel& chip;
    std::int64_t deadline{};
    unsigned previous{};
    std::size_t peak{};
    std::int64_t longest{};

    std::int64_t until() {
        check(!previous, "finish before starting a new deadline");
        return deadline = chip.bus.nowUs + 2'000;
    }

    template<class Call>
    auto operator()(Call call) {
        const auto start = chip.bus.nowUs;
        const auto first = chip.log.size();
        const auto sessions = chip.bus.sessions;
        if constexpr (std::is_void_v<decltype(call())>) {
            call();
            silent(first, start);
        } else {
            auto result = call();
            using R = decltype(result);
            if constexpr (std::is_same_v<R, bool> || std::is_same_v<R, std::optional<MappingToken>>) {
                silent(first, start);
            } else {
                if constexpr (std::is_same_v<R, OperationResult>) verify(result, first, start, sessions);
                else verify(result.detail, first, start, sessions);
            }
            return result;
        }
    }

    void silent(std::size_t first, std::int64_t start) const {
        check(chip.log.size() == first && chip.bus.nowUs == start, "local operation, zero CS and time");
    }

    void verify(const OperationResult& d, std::size_t first, std::int64_t start, std::size_t sessions) {
        const auto calls = chip.log.size() - first;
        const auto elapsed = chip.bus.nowUs - start;
        const auto cap = limits(d.operation, chip.map.part == 0x9252);
        peak = (std::max)(peak, calls);
        longest = (std::max)(longest, elapsed);
        check(calls <= (previous ? cap.next : cap.start) && d.attempts == previous + calls &&
              d.attempts <= cap.total, "per-call and cumulative exchange bounds");
        previous = d.code == Code::Pending ? d.attempts : 0;
        check(elapsed >= 0 && elapsed <= 2'000 && elapsed < 32'000 &&
              chip.bus.nowUs <= deadline && (d.code != Code::Success || chip.bus.nowUs < deadline),
              "dispatch and operation deadlines");
        for (auto i = first; i < chip.log.size(); ++i) {
            const auto& frame = chip.log[i];
            const auto n = frame.requested.size();
            check(n && n <= 64 && frame.deadline == deadline, "whole frame cap and absolute deadline");
            if (frame.error != fixture::Error::Refused) ++sessions;
            if (d.code == Code::Success || d.code == Code::Pending)
                check(frame.clocked == n && frame.miso.size() == n && frame.reported.received == n &&
                      frame.reported.sent == n && frame.released && frame.error == fixture::Error::None,
                      "full duplex and CS released");
        }
        check(sessions == chip.bus.sessions, "one CS per accepted exchange");
    }
};

using Board = Client<std::reference_wrapper<Meter>>;

bool start(Board& board, Meter& meter) {
    auto& m = meter.chip;
    const auto first = m.log.size();
    const auto r = board.startup(meter.until());
    const auto count = m.map.part == 0x9252 ? 52u : 56u;
    const bool ready = r.detail.code == Code::Success && r.detail.attempts == count;
    // Reset needs a CS rise. The first BYTE_TEST returns zeros, the next is usable.
    const Bytes test = m.map.part == 0x9252 ? Bytes{11,0,100,0,0,0,0,0} : Bytes{11,0,100,4,0,0,0,0,0};
    check(ready && m.log.size() == first + count && m.log[first].requested == test &&
          m.log[first].miso == Bytes(test.size(), 0) && m.log[first+1].requested == test,
          "cold startup with first CS rise");
    if (!ready) return false;
    const auto f = board.readPdi(meter.until());
    check(f.detail.code == Code::Success && f.value == 0x80 && f.detail.attempts == 4 &&
          m.log[m.log.size()-3].requested == Bytes{2,3,4,0x40,1,1,192}, "checked PDI byte");
    return true;
}

void verifyResetMask(Board& board, Meter& meter) {
    // The failed writer must verify routing, including causes the reset mask hides.
    auto& m = meter.chip;
    check(m.activateManager(0, 1), "masked activation");
    const auto r = board.readEvents(meter.until());
    check(r.al && r.al->mask == 0x00FFFF0F && r.al->request == 16 &&
          r.al->causes == 16 && !r.al->pending() && m.changedManagers == 1 &&
          r.detail.attempts == 8, "read the entire reset mask and leave the cause pending");
}

void bursts(const ChipModel& m, std::size_t first, bool write, const Image& data) {
    const bool count = m.map.part != 0x9252;
    const Byte cmd = write ? 20 : 12;
    const Bytes status = count ? Bytes{11,3,cmd,4,0,0,0,0,0} : Bytes{11,3,cmd,0,0,0,0,0};
    const Bytes stage = write ? Bytes{2,3,16,80,18,112,0} : Bytes{2,3,8,0,17,112,0};
    if (m.log.size() < first + 8) return check(false, "short FIFO trace");
    check(m.log[first].requested == status && m.log[first+1].requested == stage &&
          m.log[first+2].requested == Bytes{2,3,cmd,0,0,0,128} &&
          m.log[first+7].requested == status, "one launch and final idle");
    std::size_t pos{};
    for (auto i : {first+3, first+5}) {
        const auto n = (std::min<std::size_t>)(data.size()-pos, !write && count ? 56u : 60u);
        Bytes frame = write ? Bytes{2,0,32} : count ? Bytes{11,0,0,Byte(n),0} : Bytes{11,0,0,0};
        for (std::size_t j = 0; j < n; ++j) frame.push_back(write ? data[pos+j] : Byte{0});
        check(m.log[i].requested == status && m.log[i+1].requested == frame, "credit and exact MOSI");
        pos += n;
    }
}

void handoff(Board& client, Meter& meter) {
    auto& m = meter.chip;
    check(m.configureBuffer(2, 0x1100, 112, false, true) &&
          m.configureBuffer(3, 0x1250, 112, false, false), "two distinct reservations");
    const auto mask = client.routeEvents(meter.until());
    check(mask.detail.code == Code::Success && mask.readback == 0x410 &&
          mask.maskWrite == CoreEffect::Completed && mask.detail.attempts == 8, "verified mask");
    Image data{}, reply{};
    for (unsigned i = 0; i < data.size(); ++i) {
        data[i] = Byte(i + 11);
        reply[i] = Byte(255 - i);
    }
    Bytes peer(data.begin(), data.end());
    check(m.networkAccess(2, true, 0, peer) && m.alInterrupt(), "mock wakeup");
    const auto rx = client.inspect(incoming, meter.until());
    const auto tx = client.inspect(outgoing, meter.until());
    if (!rx.token || !tx.token) return check(false, "bind live mappings");
    check(rx.status.manager->interruptWrite && !tx.status.manager->writeOpen, "manager status");
    const auto denied = client.onWake(*rx.token, false, meter.until());
    check(!denied.received && denied.residual && denied.residual->pending() == 0x400 &&
          !m.buffers[2].reads, "unapproved notification preserved");
    const auto first = m.log.size();
    const auto pass = client.onWake(*rx.token, true, meter.until());
    check(pass.initial && pass.initial->pending() == 0x400 && pass.residual && !pass.residual->pending() &&
          pass.transfer.imageValid() && pass.received == data && m.buffers[2].reads == 1 &&
          !m.alInterrupt() && m.log.size() == first+24, "poll, complete image and recheck");
    bursts(m, first+8, false, data);
    const auto send = m.log.size();
    const auto sent = client.send(*tx.token, reply, true, meter.until());
    check(sent.detail.code == Code::Success && sent.detail.attempts == 8 &&
          m.networkAccess(3, false, 0, peer) && std::equal(peer.begin(), peer.end(), reply.begin()),
          "peer sees complete immutable source");
    bursts(m, send, true, reply);

    const auto before = m.log.size();
    client.revoke();
    const auto stale = client.send(*tx.token, reply, true, meter.until());
    check(stale.detail.code == Code::InvalidRequest && !stale.detail.attempts && !stale.next &&
          m.log.size() == before && m.buffers[3].writes == 1, "revoked window silent between transactions");

    m.systemNs = 0x1234567887654321ULL;
    const auto clock = client.timestamp(meter.until());
    check(clock.sample && clock.sample->generation == m.generation && m.systemLatches == 1 &&
          std::get<SystemTime<std::uint64_t>>(clock.sample->value).ns == m.systemNs,
          "one coherent timestamp");
    check(m.requestAl(8), "pending control");
    const auto diag = client.snapshot(meter.until());
    check(diag.detail.code == Code::Success && diag.snapshot.generation == m.generation &&
          diag.snapshot.samples[20].raw == 0x801 && m.core[0x220] == 1 && m.core[0x221] == 8 &&
          diag.detail.attempts == (m.map.part == 0x9252 ? 114u : 118u),
          "diagnostics leave control and manager event pending");
    // A remap can arrive after a complete transfer, just as the recheck begins.
    check(m.networkAccess(2, true, 0, peer), "another image");
    const auto nextRx = client.inspect(incoming, meter.until());
    const auto nextTx = client.inspect(outgoing, meter.until());
    if (!nextRx.token || !nextTx.token) return check(false, "fresh mappings");
    const auto recheck = m.log.size() + 17;
    m.hooks.selected = [&] {
        if (m.log.size() == recheck) check(m.activateManager(2, 0), "disable SM2");
    };
    const auto changed = client.onWake(*nextRx.token, true, meter.until());
    m.hooks.selected = {};
    const auto end = m.log.size();
    check(changed.transfer.imageValid() && changed.residual && (changed.residual->causes & 16) &&
          !changed.received && client.send(*nextTx.token, reply, true, meter.until()).detail.code ==
              Code::InvalidRequest && m.log.size() == end, "withhold image and revoke both mappings");
    check(meter.peak == 3 && meter.longest == 48, "observed peak dispatch");
}

void mappingChanges(Part part) {
    ChipModel m(part.map);
    m.elapsed = 16;
    m.reset();
    Meter meter{m};
    Bus bus;
    Board client(bus, std::ref(meter), m.port(), part.device);
    if (!start(client, meter)) return;
    check(m.configureBuffer(2, 0x1100, 112, false, true) &&
          m.configureBuffer(3, 0x1250, 112, false, false), "configure mapping changes");

    // Owner withdrawal need not change an AL bit or the reset generation.
    const auto last = m.log.size() + 16;
    m.hooks.selected = [&] { if (m.log.size() == last) client.revoke(); };
    const auto withdrawn = client.inspect(outgoing, meter.until());
    m.hooks.selected = {};
    check(withdrawn.status.manager && !withdrawn.token, "revocation during manager snapshot");

    for (bool refuse : {false, true}) {
        Bytes peer(112, 0x5A);
        check(m.networkAccess(2, true, 0, peer), "seed recheck");
        const auto rx = client.inspect(incoming, meter.until());
        const auto tx = client.inspect(outgoing, meter.until());
        if (!rx.token || !tx.token) return check(false, "bind before recheck");
        const auto recheck = m.log.size() + 17;
        if (refuse) m.fault(recheck).refuse = true;
        m.hooks.selected = [&] {
            if (refuse && m.log.size() == recheck-1) check(m.activateManager(3, 0), "disable SM3");
            if (!refuse && m.log.size() == recheck) client.revoke();
        };
        const auto pass = client.onWake(*rx.token, true, meter.until());
        m.hooks.selected = {};
        check(pass.transfer.imageValid() && !pass.received, "revoked image stays private");
        if (refuse)
            check(pass.detail.code == Code::TransferError && pass.detail.nativeError == -9 &&
                  !pass.residual && m.log.size() == recheck && m.changedManagers == 8,
                  "keep first recheck failure and activation cause");
        else
            check(pass.residual && !pass.residual->causes, "owner withdrawal without activation");
        const auto end = m.log.size();
        check(client.send(*tx.token, {}, true, meter.until()).detail.code == Code::InvalidRequest &&
              m.log.size() == end, "no saved send after withdrawal or unknown recheck");
    }
}

void tightPort(Part part) {
    ChipModel m(part.map);
    m.elapsed = 16;
    m.reset();
    m.readyLowReads = 1;
    Meter meter{m};
    Bus bus;
    Board client(bus, std::ref(meter), m.port(9), part.device);
    const auto startup = client.startup(meter.until());
    check(startup.detail.code == Code::Success &&
          startup.detail.attempts == (m.map.part == 0x9252 ? 53u : 57u), "both host poll limits");
    Bytes peer(112, 0xA5);
    check(m.configureBuffer(2, 0x1100, 112, false, true) &&
          m.configureBuffer(3, 0x1250, 112, false, false) &&
          m.networkAccess(2, true, 0, peer), "seed one-word bursts");
    const auto rx = client.inspect(incoming, meter.until());
    const auto tx = client.inspect(outgoing, meter.until());
    if (!rx.token || !tx.token) return check(false, "bind on nine-byte port");
    const auto first = m.log.size();
    const auto pass = client.onWake(*rx.token, true, meter.until());
    check(pass.received && std::equal(peer.begin(), peer.end(), pass.received->begin()) &&
          pass.transfer.detail.attempts == 60 && m.log.size() == first+76, "maximum event pass");
    Image reply{};
    const auto sent = client.send(*tx.token, reply, true, meter.until());
    check(sent.detail.code == Code::Success && sent.detail.attempts == 60 &&
          m.networkAccess(3, false, 0, peer) && std::equal(peer.begin(), peer.end(), reply.begin()),
          "maximum image write");
    for (const auto& frame : m.log) check(frame.requested.size() <= 9, "retain smaller port cap");

    // The disabled manager now reports a different start address.
    check(m.activateManager(3, 0), "disable before remap");
    m.core[0x818] = 0x60;
    const auto moved = client.inspect(outgoing, meter.until());
    const auto end = m.log.size();
    check(moved.status.manager && moved.status.manager->span.start == 0x1260 && !moved.token &&
          client.send(*tx.token, reply, true, meter.until()).detail.code == Code::InvalidRequest &&
          m.log.size() == end, "mismatched span revokes saved mappings");
}

void interruptions(Part part) {
    for (auto code : {Code::LengthMismatch, Code::Deadline, Code::Invalidated}) {
        ChipModel m(part.map);
        m.elapsed = 16;
        m.reset();
        Meter meter{m};
        Bus bus;
        Board client(bus, std::ref(meter), m.port(), part.device);
        if (!start(client, meter)) return;
        const auto launch = m.log.size() + 3;
        auto& fault = m.fault(launch);
        if (code == Code::LengthMismatch) fault.stopAfter = 3;
        if (code == Code::Deadline) fault.lateAfter = 7;
        if (code == Code::Invalidated) fault.resetAfter = 7;
        const auto r = client.routeEvents(meter.until());
        check(r.detail.code == code && r.detail.open.csrCommandOutstanding &&
              r.detail.open.writePossiblyCommitted && r.maskWrite == CoreEffect::Possible &&
              r.detail.attempt.lateReturn() == (code == Code::Deadline) &&
              r.detail.attempt.generationChanged == (code == Code::Invalidated) &&
              !r.readback && client.readPdi(meter.until()).detail.code == Code::NotReady &&
              m.log.size() == launch, "short, late or reset at launch closes without replay");
    }

    // Lose the second FIFO payload after the first burst reached scratch storage.
    ChipModel m(part.map);
    m.elapsed = 16;
    m.reset();
    Meter meter{m};
    Bus bus;
    Board client(bus, std::ref(meter), m.port(), part.device);
    if (!start(client, meter)) return;
    Bytes peer(112, 0xAA);
    check(m.configureBuffer(2, 0x1100, 112, false, true) && m.networkAccess(2, true, 0, peer),
          "seed interrupted image");
    const auto rx = client.inspect(incoming, meter.until());
    if (!rx.token) return check(false, "bind interrupted image");
    const auto lost = m.log.size() + 8 + 7;
    m.fault(lost).loseAfter = 0;
    const auto r = client.onWake(*rx.token, true, meter.until());
    const auto& o = r.detail.open;
    check(r.detail.code == Code::LengthMismatch && o.fifoEngineActive && o.bufferPossiblyOpened &&
          !o.busNotReleased && !o.transferNotRetired && !o.writePossiblyCommitted &&
          !o.csrCommandOutstanding && !o.eepromClaimUnresolved && !o.eepromCommandOutstanding &&
          !o.miiClaimUnresolved && !o.miiCommandOutstanding &&
          r.transfer.handshakePossiblyConsumed && r.transfer.hostBytes == (m.map.part == 0x9252 ? 60u : 56u) &&
          !r.received && !r.residual && m.log.size() == lost, "discard partial bytes and stop the pass");
    check(m.buffers[2].reads == 1 && client.startup(meter.until()).detail.code == Code::Invalidated &&
          m.log.size() == lost, "lost handoff cannot be resolved by startup alone");
    m.reset();
    check(client.notify(OwnerEvent::ExternalReset) && start(client, meter),
          "resolve interrupted FIFO externally without replay");
}

void scenario(Part part, Part peer, std::string_view name) {
    const bool independent = name == "independent";
    const bool refusal = name == "refusal";
    fixture::Bus separate;
    fixture::IrqModel second(peer.map);
    ChipModel first(part.map, independent ? separate : second.bus);
    first.elapsed = second.elapsed = 16;
    first.reset();
    second.reset();
    Meter one{first}, two{second};
    Bus left, right;
    Board a(left, std::ref(one), first.port(128), part.device);
    Board b(independent ? right : left, std::ref(two), second.port(128), peer.device);
    check(first.log.empty() && second.log.empty(), "silent construction");
    if (!start(a, one) || !start(b, two)) return;

    const auto at = first.log.size();
    if (refusal) first.fault(at+1).refuse = true;
    else if (independent) first.fault(at+3).loseAfter = 0;
    else first.fault(at+3).releaseAfter = 7;
    const auto failure = a.routeEvents(one.until());
    const auto& d = failure.detail;
    const auto& o = d.open;
    check(!o.transferNotRetired && !o.fifoEngineActive && !o.bufferPossiblyOpened &&
          !o.eepromCommandOutstanding && !o.eepromClaimUnresolved &&
          !o.miiClaimUnresolved && !o.miiCommandOutstanding &&
          o.busNotReleased == (name == "release") && o.csrCommandOutstanding == !refusal &&
          o.writePossiblyCommitted == !refusal && !failure.readback, "independent open conditions");
    if (refusal) {
        check(d.code == Code::TransferError && d.nativeError == -9 && d.attempts == 1 &&
              !d.deviceEffectPossible && d.attempt.clocks == ClockActivity::NotStarted &&
              failure.maskWrite == CoreEffect::None && !left.stopped && !first.bus.selected,
              "local pre-CS refusal");
        check(a.readPdi(one.until()).value == 0x80 && first.core[0x204] == 15,
              "refusal preserves readiness and mask");
    } else {
        check(d.attempts == 3 && first.log.size() == at+3 && first.log.back().launched &&
              first.log[at+1].requested == Bytes{2,3,0,16,4,0,0} &&
              first.log.back().requested == Bytes{2,3,4,4,2,4,128} &&
              failure.maskWrite == CoreEffect::Possible, "one possible mask launch");
        if (independent) {
            check(d.code == Code::LengthMismatch && d.received > 0 && !d.attempt.received &&
                  !first.bus.selected && !left.stopped, "lost reply on independent bus");
        } else {
            check(d.code == Code::CleanupError && d.cleanupError == -6 &&
                  left.stopped && first.bus.selected == &first, "CS still asserted");
            const auto other = second.log.size();
            const auto sessions = first.bus.sessions;
            second.hooks.observing = [] { check(false, "stopped bus consulted the port"); };
            check(!a.startup(one.until()).detail.attempts && !b.readPdi(two.until()).value &&
                  !b.inspect(incoming, two.until()).token &&
                  !b.startup(two.until()).detail.attempts && second.log.size() == other &&
                  first.log.size() == at+3 && first.bus.sessions == sessions, "both clients stopped");
            second.hooks.observing = {};
            ++first.generation;
            ++second.generation;
            check(a.notify(OwnerEvent::BusLoss) && b.notify(OwnerEvent::BusLoss), "invalidate both");
            first.release();
            check(!first.bus.selected && !b.startup(two.until()).detail.attempts &&
                  second.log.size() == other, "release alone cannot resume");
            // Owner has restored exclusive control. Resolve both chips by external reset.
            first.reset();
            second.reset();
            check(a.notify(OwnerEvent::ExternalReset) && b.notify(OwnerEvent::ExternalReset), "reset both");
            left.stopped = false;
            check(a.readPdi(one.until()).detail.code == Code::NotReady &&
                  b.readPdi(two.until()).detail.code == Code::NotReady, "no data before validation");
            if (!start(a, one) || !start(b, two)) return;
            verifyResetMask(a, one);
        }
    }

    handoff(b, two);
    if (independent) {
        check(first.log.size() == at+3 && first.bus.selected == nullptr && first.busy(),
              "no replay or polling of failed device");
        first.advanceCsr(first.log.back());
        check(first.core[0x204] == 16 && first.core[0x205] == 4, "write survived reply loss");
        first.reset();
        check(a.notify(OwnerEvent::ExternalReset) && start(a, one),
              "separate reset and revalidation without replay");
        verifyResetMask(a, one);
    }
    std::printf("%s LAN%X / LAN%X, peak %zu exchanges, %lld us\n", name.data(),
                unsigned(part.map.part), unsigned(peer.map.part), two.peak,
                static_cast<long long>(two.longest));
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string_view name(argv[1]);
    if (name != "independent" && name != "refusal" && name != "release") return 2;
    for (unsigned i = 0; i < 3; ++i) {
        scenario(parts[i], parts[(i+1)%3], name);
        if (name == "independent") {
            interruptions(parts[i]);
            mappingChanges(parts[i]);
            tightPort(parts[i]);
        }
    }
    return failures ? 1 : 0;
}
