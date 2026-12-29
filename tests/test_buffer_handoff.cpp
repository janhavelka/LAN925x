#include "support/SpiVectors.h"
#include "support/FifoRig.h"

namespace {
using namespace fifo_test;
using Transfer = Controller::BufferTransfer;
constexpr auto read = SmDirection::PdiRead;
constexpr auto write = SmDirection::PdiWrite;
constexpr ManagerSpan incoming{0,read,SmMode::Mailbox,0x1000,128};
constexpr ManagerSpan outgoing{1,write,SmMode::Mailbox,0x1080,128};
constexpr ManagerSpan outputs{2,read,SmMode::Buffered,0x1100,16};
constexpr ManagerSpan inputs{3,write,SmMode::Buffered,0x1130,112};
constexpr Byte mailboxStatusMask = 0xCB; // Open, full and interrupt bits only.

Bytes pattern(unsigned size, unsigned tag) {
    Bytes bytes;
    for (unsigned i = 0; i < size; ++i) bytes.push_back(Byte(7*i + 31*(i/256) + tag));
    return bytes;
}

RamBuffer source(const Bytes& b) { return {nullptr,b.data(),b.size()}; }
RamBuffer destination(Bytes& b) { return {b.data(),nullptr,b.size()}; }

MappingToken bind(Rig& rig, ManagerSpan sm) {
    const auto token = rig.owner.bindMapping(sm);
    check(token.has_value(),"valid manager binding");
    return token.value_or(MappingToken{});
}

template<class Work>
FifoResult finish(Work& work, FifoResult r) {
    for (unsigned i = 0; i < 256 && r.detail.code == C::Pending; ++i) r = work.check();
    check(r.detail.code != C::Pending,"bounded work");
    return r;
}

ManagerSnapshot status(Rig& rig, unsigned index) {
    const auto r = rig.owner.readManager(index,deadline,1);
    check(r.detail.code == C::Success && r.manager && r.detail.attempts == (rig.chip.map.pdi == 0x82 ? 4u : 16u) &&
          flags(r.detail.open,false,false),"passive status");
    return r.manager.value_or(ManagerSnapshot{});
}

// Compare all frames for a 64-byte port. Direct transfers restart at
// each byte offset. FIFO data includes padding and a final idle poll.
bool matches(LaneCase lanes, const ChipModel& chip, std::size_t begin, bool sending, unsigned base,
             const Bytes& expected, const FifoResult& r, bool longer = false) {
    const bool count = chip.map.part != 0x9252;
    const auto n = expected.size();
    if (chip.map.pdi == 0x82) {
        std::size_t pos{}, bytes{}, calls{};
        while (pos < n) {
            if (begin >= chip.log.size()) return false;
            const auto address = base + static_cast<unsigned>(pos);
            auto countBytes = longer ? static_cast<unsigned>(n) :
                (std::min)(static_cast<unsigned>(n-pos), sending ? 61u : 60u-lanes.dummy-address%4);
            if (sending && lanes.active() && countBytes > 4-address%4) {
                // At 10 MHz a second group needs at least five clocks.
                const bool dual = lanes.write == 0x32 || lanes.write == 0xB2;
                const auto tail = (address+countBytes)%4;
                if (tail < (dual ? 2u : 3u)) countBytes -= tail;
            }
            const auto f = directFrame(address,countBytes,sending ? expected.data()+pos : nullptr,lanes);
            const auto& s = chip.log[begin++];
            if (s.requested != f || s.clocked != f.size() || s.miso.size() != f.size() ||
                s.reported.received != f.size() || !s.released || s.error != Error::None ||
                s.deadline != deadline || s.launched || s.staged) return false;
            if (!sending && !std::equal(expected.data()+pos,expected.data()+pos+countBytes,
                                        s.miso.data()+f.size()-countBytes)) return false;
            pos += countBytes;
            bytes += f.size();
            ++calls;
        }
        return !r.hostWords && begin == chip.log.size() && chip.bus.sessions == begin &&
               r.detail.attempts == calls && r.detail.sent == bytes && r.detail.received == bytes;
    }
    const Byte cmd = sending ? 20 : 12;
    Bytes poll{lanes.read,3,cmd};
    if (count) poll.push_back(4);
    poll.resize(poll.size()+lanes.dummy+4);
    std::vector<Bytes> frames{poll,{lanes.write,3,Byte(cmd-4),Byte(base),Byte(base>>8),Byte(n),Byte(n>>8)},
                             {lanes.write,3,cmd,0,0,0,128}};
    std::size_t pos = 0;
    unsigned skip = base%4;
    while (pos < n) {
        frames.push_back(poll);
        Bytes frame = sending ? Bytes{lanes.write,0,32} : Bytes{lanes.read,0,0};
        if (!sending) frame.resize(3u + unsigned(count) + lanes.dummy);
        const auto header = frame.size();
        const auto dataIndex = begin + frames.size();
        if (dataIndex >= chip.log.size()) return false;
        const auto& rx = chip.log[dataIndex].miso;
        while (pos < n && frame.size()+4 <= 64) {
            for (unsigned j = 0; j < 4; ++j) {
                const bool valid = !skip && pos < n;
                if (skip) --skip;
                if (!sending && valid && (frame.size() >= rx.size() || rx[frame.size()] != expected[pos]))
                    return false;
                frame.push_back(sending && valid ? expected[pos] : Byte{0});
                if (valid) ++pos;
            }
        }
        if (!sending && count) frame[3] = Byte(frame.size()-header);
        frames.push_back(frame);
    }
    frames.push_back(poll);
    if (begin + frames.size() != chip.log.size() || r.detail.attempts != frames.size() ||
        chip.bus.sessions != chip.log.size() || frames.size() > 4+2*r.hostWords) return false;
    std::size_t bytes{};
    for (const auto& frame : frames) {
        const auto& s = chip.log[begin++];
        bytes += frame.size();
        if (s.requested != frame || s.clocked != frame.size() || s.miso.size() != frame.size() ||
            s.reported.received != frame.size() || !s.released || s.error != Error::None ||
            s.deadline != deadline) return false;
    }
    return r.detail.sent == bytes && r.detail.received == bytes;
}

void mailbox(Part p, bool sending) {
    Rig rig(p,p.clock());
    auto& chip = rig.chip;
    const unsigned index = sending ? 1 : 0;
    const auto sm = sending ? outgoing : incoming;
    check(chip.configureBuffer(index,sm.start,128,true,!sending),"install mailbox");
    auto& bank = chip.buffers[index];
    Transfer work(rig.owner,bind(rig,sm),sm);
    Bytes peer(128,guard);
    auto message = pattern(128,33);
    if (!sending) check(chip.networkAccess(index,true,0,message),"network filled");
    check(!chip.networkAccess(index,!sending,0,peer) && bank.denied == 1,"wrong owner denied");
    const auto before = status(rig,index);
    check(before.mailboxFull == !sending && before.interruptWrite == !sending &&
          !before.readOpen && !before.writeOpen,"initial owner");
    const auto calls = chip.log.size();
    check(work.startMailbox({sm.start,1,sending ? source(message) : destination(peer)},false,deadline,1)
              .detail.code == C::InvalidRequest &&
          work.startProcessImage(source(message),true,deadline,1).detail.code == C::InvalidRequest &&
          chip.log.size() == calls,"permission and mode before CS");
    const auto span = [&](unsigned offset, unsigned n, bool repeat = false) {
        const Bytes bytes(message.data()+offset,message.data()+offset+n);
        Bytes received(n,guard);
        const auto start = chip.log.size();
        auto r = work.startMailbox({sm.start+offset,n,sending ? source(bytes) : destination(received)},
                                   true,deadline,1);
        if (repeat) check(chip.activateManager(index,3),"toggle repeat during transfer");
        r = finish(work,r);
        const bool closed = offset+n == 128;
        check(r.detail.code == C::Success && r.next && r.handshakePossiblyConsumed &&
              r.opened == (offset ? E::None : E::Completed) &&
              r.closed == (closed ? E::Completed : E::None) &&
              flags(r.detail.open,false,!closed) && r.spanValid() == !sending &&
              !r.imageValid() && (sending || received == bytes) &&
              matches(p.lanes,chip,start,sending,sm.start+offset,bytes,r),"mailbox span and wire");
        const auto m = status(rig,index);
        check(m.mailboxFull == (closed == sending) && m.readOpen == (!sending && !closed) &&
              m.writeOpen == (sending && !closed) && !m.lastBuffer &&
              m.interruptRead == (closed && !sending) && m.interruptWrite == (closed && sending) &&
              !(chip.core[0x221] & (1u << index)),"first access consumes, last closes");
    };
    span(0,6);
    span(6,13,sending);
    check(!chip.networkAccess(index,!sending,0,peer),"gap still protected");
    span(127,1);
    const auto after = chip.log.size();
    check(work.startMailbox({sm.start+127,1,sending ? source(message) : destination(peer)},true,deadline,1)
              .detail.code == C::InvalidRequest && chip.log.size() == after,"no double close");
    if (sending) {
        std::fill(message.begin()+19,message.end()-1,Byte{4});
        check(chip.networkAccess(index,false,0,peer) && peer == message,"short payload preserves gap");
        check(status(rig,index).interruptRead && (chip.core[0x221] & 2),"network read pending");
        check(chip.core[0x80E] == 3 && !chip.core[0x80F] && (chip.core[0x220] & 16) &&
              chip.changedManagers == 2,"no hidden activation read or repeat ack");
    } else {
        message = pattern(128,85);
        check(chip.networkAccess(index,true,0,message),"next incoming");
    }
    span(0,1);
    if (sending) message = pattern(128,77);
    span(0,19);
    span(127,1);
    if (sending) {
        std::fill(message.begin()+19,message.end()-1,Byte{4});
        check(chip.networkAccess(index,false,0,peer) && peer == message &&
              chip.core[0x80E] == 3 && !chip.core[0x80F] && (chip.core[0x220] & 16),"next outgoing");
    }
    check(bank.writes == 2 && bank.reads == 2 && bank.denied == 2,"two handoffs only");
}

void processImages(Part p) {
    Rig rig(p,p.clock());
    auto& chip = rig.chip;
    check(chip.configureBuffer(3,0x1130,112,false,false),"SM3");
    Transfer work(rig.owner,bind(rig,inputs),inputs);
    const auto denied = pattern(112,0);
    check(work.startProcessImage(source(denied),false,deadline,1).detail.code == C::InvalidRequest &&
          work.startMailbox({0x1130,1,source(denied)},true,deadline,1).detail.code == C::InvalidRequest &&
          chip.log.empty(),"process permission and mode before CS");
    const auto publish = [&](unsigned tag) {
        const auto bytes = pattern(112,tag);
        const auto start = chip.log.size();
        const auto r = finish(work,work.startProcessImage(source(bytes),true,deadline,1));
        check(r.detail.code == C::Success && r.handshakePossiblyConsumed && r.next &&
              r.closed == E::Completed && r.opened == E::Completed && flags(r.detail.open,false,false) &&
              matches(p.lanes,chip,start,true,0x1130,bytes,r,p.rate.longer),"one complete SM3 publication");
    };
    check(!status(rig,3).lastBuffer,"initially unwritten");
    publish(1);
    Bytes head(17), rest(95), full(112);
    check(chip.networkAccess(3,false,0,head),"pin network reader");
    for (unsigned tag = 2; tag <= 9; ++tag) publish(tag);
    const auto pinned = status(rig,3);
    check(pinned.readOpen && pinned.lastBuffer == chip.buffers[3].latest &&
          !pinned.mailboxFull.has_value() && chip.networkAccess(3,false,17,rest),"release pinned reader");
    head.insert(head.end(),rest.begin(),rest.end());
    check(head == pattern(112,1) && chip.networkAccess(3,false,0,full) && full == pattern(112,9),
          "skip intermediate images without tearing");
    check(chip.networkAccess(3,false,0,full) && full == pattern(112,9) &&
          chip.buffers[3].writes == 9 && chip.buffers[3].reads == 3,"stall repeats latest");

    check(chip.configureBuffer(2,0x1100,16,false,true),"SM2");
    Transfer receive(rig.owner,bind(rig,outputs),outputs);
    auto data = pattern(16,5);
    Bytes out(16);
    check(chip.networkAccess(2,true,0,data),"network producer");
    const auto start = chip.log.size();
    auto r = receive.startProcessImage(destination(out),true,deadline,1);
    check(r.detail.code == (p.direct() ? C::Success : C::Pending) && r.handshakePossiblyConsumed &&
          r.closed == (p.direct() ? E::Completed : E::Possible) &&
          r.hostBytes == (p.direct() ? 16u : 0u) && chip.buffers[2].reads == 1,"first frame can close");
    for (unsigned tag = 6; tag <= 9; ++tag) {
        auto next = pattern(16,tag);
        check(chip.networkAccess(2,true,0,next),"network outruns drain");
    }
    r = finish(receive,r);
    check(r.imageValid() && out == data && matches(p.lanes,chip,start,false,0x1100,data,r),"prefetched image");
    for (unsigned i = 0; i < 2; ++i) {
        r = finish(receive,receive.startProcessImage(destination(out),true,deadline,1));
        check(r.imageValid() && out == pattern(16,9),"read latest, no freshness claim");
    }
}

void lostReadLaunch(Part p, bool refused, unsigned lane, unsigned length) {
    Rig rig(p,p.clock());
    auto& chip = rig.chip;
    const ManagerSpan sm{2,read,SmMode::Buffered,0x1100+lane,length};
    auto data = pattern(length,5);
    Bytes out(length,guard);
    check(chip.configureBuffer(2,sm.start,length,false,true) && chip.networkAccess(2,true,0,data) &&
          chip.core[0x221] == 4,"SM2 write interrupt pending");
    Transfer work(rig.owner,bind(rig,sm),sm);
    if (refused) chip.fault(3).refuse = true;
    else chip.fault(3).loseAfter = 0;
    const auto r = work.startProcessImage(destination(out),true,deadline,1);
    const auto& d = r.detail;
    // The model fills 16 DWORDs immediately. Leading lanes take up FIFO space.
    const auto possible = refused ? 0u : (std::min)(length,64u-lane);
    const bool released = possible == length;
    check(d.code == (refused ? C::TransferError : C::LengthMismatch) && d.phase == P::FifoLaunch &&
          d.attempts == 3 && chip.log.size() == 3 && chip.bus.sessions == (refused ? 2u : 3u) &&
          chip.log.back().requested == Bytes{p.lanes.write,3,12,0,0,0,128} && !chip.log.back().reported.received &&
          flags(d.open,!refused,!refused,!refused) && r.handshakePossiblyConsumed == !refused &&
          r.opened == (refused ? E::None : E::Possible) && r.closed == (released ? E::Possible : E::None) &&
          !r.coreBytes && r.possibleBytes == possible && !r.hostBytes && !r.hostWords &&
          !r.next && !r.spanValid() && !r.imageValid() && out == Bytes(length,guard),
          "launch uncertainty with no host data");
    check(chip.reader.coreBytes == possible && !chip.reader.hostWords &&
          chip.buffers[2].reads == (released ? 1u : 0u) && chip.core[0x221] == (refused ? 4 : 0) &&
          (chip.core[0x815] & 0x43) == (refused ? 1 : released ? 2 : 0x40),
          "first byte acknowledges SM2, last byte releases it");
    Controller::FifoAbort abort(rig.owner);
    if (refused) {
        check(abort.start(deadline,1).detail.code == C::InvalidRequest,"no command to abort");
    } else {
        if (released) {
            data = pattern(length,9);
            check(chip.networkAccess(2,true,0,data) && chip.core[0x221] == 4,"new publication before abort");
        }
        check(abort.start(deadline,1).detail.code == C::Pending,"abort lost launch");
        const auto end = abort.check();
        check(end.detail.code == C::Success && flags(end.detail.open,false,true,true) &&
              chip.reader.words.empty() && chip.buffers[2].reads == (released ? 1u : 0u) &&
              chip.core[0x221] == (released ? 4 : 0) && bool(chip.core[0x815] & 0x40) == !released,
              "abort discards prefetch without closing SM2 or acknowledging a new publication");
    }
    check(work.startProcessImage(destination(out),true,deadline,1).detail.code == C::Invalidated &&
          chip.log.size() == (refused ? 3u : 5u),"no launch replay");
    if (!refused && !released) return; // Aborting a partial read leaves SM2 open.
    check(rig.owner.startup(deadline,{1,1,1}).detail.code == C::Success,"revalidate after launch failure");
    Transfer fresh(rig.owner,bind(rig,sm),sm);
    const auto next = finish(fresh,fresh.startProcessImage(destination(out),true,deadline,1));
    check(next.imageValid() && out == data && !chip.core[0x221] &&
          chip.buffers[2].reads == (refused ? 1u : 2u),"fresh transfer sees only the pending publication");
}

void slowReader(Part p, unsigned base, FifoWindow range) {
    Rig rig(p,p.clock());
    auto& chip = rig.chip;
    const ManagerSpan sm{2,read,SmMode::Buffered,base,400};
    check(chip.configureBuffer(2,base,400,false,true),"large buffered SM2");
    Transfer work(rig.owner,bind(rig,sm),sm,range);
    auto original = pattern(400,10);
    Bytes out(400,guard);
    check(chip.networkAccess(2,true,0,original),"network image");
    auto r = work.startProcessImage(destination(out),true,deadline,1);
    check(r.hostBytes == (p.direct() ? 59u-p.lanes.dummy : 0u) && r.handshakePossiblyConsumed && r.closed == E::None &&
          (chip.core[0x815] & 64) && !(chip.core[0x221] & 4),"open before second step");
    for (unsigned tag = 11; tag <= 18; ++tag) {
        auto newer = pattern(400,tag);
        check(chip.networkAccess(2,true,0,newer),"new image while PDI reader open");
    }
    r = finish(work,r);
    check(r.imageValid() && out == original && matches(p.lanes,chip,0,false,base,original,r) &&
          (chip.core[0x221] & 4),"reader retains first image and newer notification");
    r = finish(work,work.startProcessImage(destination(out),true,deadline,1));
    check(r.imageValid() && out == pattern(400,18) && !chip.core[0x221] &&
          chip.buffers[2].reads == 2 && chip.buffers[2].writes == 9,"next read takes latest");
}

void boundary(Part p, unsigned cut) {
    Rig rig(p,p.clock());
    auto& chip = rig.chip;
    check(chip.configureBuffer(3,0x1130,112,false,false),"SM3 boundary");
    Transfer work(rig.owner,bind(rig,inputs),inputs);
    const auto old = pattern(112,1), next = pattern(112,2);
    const auto initial = finish(work,work.startProcessImage(source(old),true,deadline,1));
    Bytes peer(112);
    check(initial.detail.code == C::Success && chip.networkAccess(3,false,0,peer) &&
          peer == old && chip.core[0x221] == 8,"known previous image");
    const auto begin = chip.log.size();
    chip.writer.pauseWriteAt = cut;
    if (cut == 112) chip.fault(begin+7).report = SpiTransfer{0,0,-12,0,ClockActivity::Unknown};
    const auto r = finish(work,work.startProcessImage(source(next),true,deadline,1));
    const bool published = cut == 112;
    const auto& d = r.detail;
    check(d.code == (published ? C::TransferError : C::NotReady) && d.nativeError == (published ? -12 : 0) &&
          flags(d.open,true,true,true) && r.handshakePossiblyConsumed && !r.next &&
          r.hostBytes == (published ? 60u : cut == 111 ? 112u : 64u) &&
          r.coreBytes == (published ? 60u : cut == 111 ? 108u : 0u) &&
          r.possibleBytes == (cut < 64 ? 64u : 112u) &&
          r.opened == (cut < 64 ? E::Possible : E::Completed) &&
          r.closed == (cut < 64 ? E::None : E::Possible) && chip.writer.coreBytes == cut &&
          d.attempts == (published ? 7u : 8u),"stop with bounded FIFO and buffer effects");
    check(chip.core[0x221] == (cut ? 0 : 8) &&
          bool(chip.core[0x81D] & 128) == (cut && !published) &&
          chip.buffers[3].writes == (published ? 2u : 1u) &&
          chip.networkAccess(3,false,0,peer) && peer == (published ? next : old),
          "only 119F publishes to the network");
    check(work.startProcessImage(source(next),true,deadline,1).detail.code == C::Invalidated &&
          chip.log.size() == begin+d.attempts,"no replay");
    Controller::FifoAbort abort(rig.owner);
    check(abort.start(deadline,1).detail.code == C::Pending,"explicit abort");
    const auto end = abort.check();
    check(end.detail.code == C::Success && flags(end.detail.open,false,true,true) &&
          chip.networkAccess(3,false,0,peer) && peer == (published ? next : old) &&
          chip.buffers[3].writes == (published ? 2u : 1u),"abort cannot retract or publish");
}

void revoke(Part p) {
    Rig rig(p,p.clock()), other(p,p.clock());
    auto& chip = rig.chip;
    check(chip.configureBuffer(1,0x1080,128,true,false),"mailbox revoke");
    const auto token = bind(rig,outgoing);
    Transfer work(rig.owner,token,outgoing), foreign(other.owner,token,outgoing);
    const auto data = pattern(128,12);
    const RamSpan header{0x1080,6,source(data)}, tail{0x10FF,1,source(data)};
    check(foreign.startMailbox(header,true,deadline,1).detail.code == C::InvalidRequest &&
          other.chip.log.empty(),"foreign controller");
    check(work.startMailbox(tail,true,deadline,1).detail.code == C::InvalidRequest &&
          work.startMailbox({0x1080,129,source(data)},true,deadline,1).detail.code == C::InvalidRequest &&
          chip.log.empty(),"silent out of order or out of range");
    chip.hooks.selected = [&] {
        check(work.startMailbox(header,true,deadline,1).detail.code == C::Busy &&
              work.check().detail.code == C::Busy,"reentry");
    };
    const auto first = finish(work,work.startMailbox(header,true,deadline,1));
    chip.hooks.selected = {};
    check(first.detail.code == C::Success && first.handshakePossiblyConsumed,"open header");
    const auto calls = chip.log.size();
    for (bool allowed : {false,true}) {
        if (allowed) rig.owner.revokeMappings();
        const auto r = work.startMailbox(tail,allowed,deadline,1);
        check(r.detail.code == C::InvalidRequest && flags(r.detail.open,false,true) &&
              r.handshakePossiblyConsumed && !r.next && chip.log.size() == calls &&
              !chip.buffers[1].writes && (chip.core[0x80D] & mailboxStatusMask) == 128,
              "refusal keeps open obligation");
    }
}

enum class Stop { Refused, Short, Lost, Late, Reset, Release };

void interrupted(Part p, bool sending, Stop stop) {
    Rig rig(p,p.clock());
    auto& chip = rig.chip;
    const auto sm = sending ? outgoing : incoming;
    const unsigned i = sending ? 1 : 0;
    check(chip.configureBuffer(i,sm.start,128,true,!sending),"interrupted mailbox");
    Transfer work(rig.owner,bind(rig,sm),sm);
    auto bytes = pattern(128,19);
    if (!sending) check(chip.networkAccess(i,true,0,bytes),"mailbox ready");
    Bytes out(128,guard);
    const RamSpan header{sm.start,6,sending ? source(bytes) : destination(out)};
    const auto first = finish(work,work.startMailbox(header,true,deadline,1));
    check(first.detail.code == C::Success && flags(first.detail.open,false,true),"header done");
    const auto begin = chip.log.size();
    const RamSpan tail{sm.start+127,1,{sending ? nullptr : out.data()+127,
                                      sending ? bytes.data()+127 : nullptr,1}};
    const auto call = begin + (p.direct() ? 1 : sending ? 5 : 3);
    const unsigned size = p.direct() ? (sending ? 4u : 8u+p.lanes.dummy) : 7u;
    auto& f = chip.fault(call);
    C code = C::LengthMismatch;
    switch (stop) {
    case Stop::Refused: f.refuse = true; code = C::TransferError; break;
    case Stop::Short: f.stopAfter = size-1; break;
    case Stop::Lost: f.loseAfter = 0; break;
    case Stop::Late: f.lateAfter = size; code = C::Deadline; break;
    case Stop::Reset: f.resetAfter = size; code = C::Invalidated; break;
    case Stop::Release: f.releaseAfter = size; code = C::CleanupError; break;
    }
    const auto r = finish(work,work.startMailbox(tail,true,deadline,1));
    const auto& d = r.detail;
    const bool refused = stop == Stop::Refused;
    const auto phase = p.direct() ? (sending ? P::DirectWrite : P::DirectRead)
                                  : (sending ? P::FifoData : P::FifoLaunch);
    check(d.code == code && d.phase == phase &&
          d.attempt.generationChanged == (stop == Stop::Reset) && d.attempt.lateReturn() == (stop == Stop::Late) &&
          d.cleanupError == (stop == Stop::Release ? -6 : 0) && d.nativeError == (refused ? -9 : 0) &&
          flags(d.open,!p.direct() && (sending || !refused),true,
                !refused && (sending || !p.direct()),stop == Stop::Release) &&
          !r.spanValid() && !r.next && r.handshakePossiblyConsumed && r.opened == E::None &&
          r.closed == (refused ? E::None : E::Possible) && !r.hostBytes && out.back() == guard &&
          chip.bus.sessions == call-(refused ? 1u : 0u),"failed last byte retains header and uncertainty");
    if (stop != Stop::Reset) {
        // FASTREAD fetches the last byte before it appears on MISO.
        const bool closed = !refused && (stop != Stop::Short || (p.direct() && !sending));
        const auto& bank = chip.buffers[i];
        check((sending ? bank.writes : bank.reads) == (closed ? 1u : 0u) &&
              bool(chip.core[0x805+8*i] & 8) == (sending == closed),"actual mailbox closure");
    }
    if (stop == Stop::Release) chip.release();
    check(work.startMailbox(tail,true,2*deadline,1).detail.code == C::Invalidated &&
          chip.log.size() == call,"inhibit repeat");
}

void deactivate(Part p) {
    Rig rig(p,p.clock());
    auto& chip = rig.chip;
    check(chip.configureBuffer(1,0x1080,128,true,false) &&
          chip.configureBuffer(0,0x1000,128,true,true),"configure two mailboxes");
    auto bytes = pattern(128,18);
    Bytes peer(128);
    check(chip.networkAccess(0,true,0,bytes) && chip.core[0x221] == 1,"pending SM0");
    Transfer work(rig.owner,bind(rig,outgoing),outgoing);
    const RamSpan span{0x1080,128,source(bytes)};
    check(finish(work,work.startMailbox(span,true,deadline,1)).detail.code == C::Success &&
          status(rig,1).mailboxFull == true,"full SM1");
    const auto control = [&](unsigned i, SmAction action) {
        const auto result = rig.owner.controlManager(i,action,deadline,1);
        check(result.detail.code == C::Success && result.pdiWrite == E::Completed,"explicit PDI control");
    };
    rig.owner.revokeMappings();
    control(1,SmAction::AcknowledgeHigh);
    control(1,SmAction::Deactivate);
    check(chip.core[0x80F] == 3 && !chip.networkAccess(1,false,0,peer) &&
          !(status(rig,1).status & mailboxStatusMask) && chip.core[0x221] == 1,"reset only this manager");
    control(1,SmAction::Reactivate);
    check(chip.core[0x80F] == 2 && !chip.networkAccess(1,false,0,peer) &&
          !chip.buffers[1].reads && chip.buffers[1].writes == 1,"no stale mailbox");
    control(0,SmAction::Deactivate);
    check(!chip.core[0x221] && !(status(rig,0).status & mailboxStatusMask),"clear pending manager interrupt");
    bytes = pattern(128,89);
    Transfer fresh(rig.owner,bind(rig,outgoing),outgoing);
    check(finish(fresh,fresh.startMailbox({0x1080,128,source(bytes)},true,deadline,1)).detail.code == C::Success &&
          chip.networkAccess(1,false,0,peer) && peer == bytes && chip.buffers[1].writes == 2,
          "fresh publication after reactivation");
}

void scratch(Part p, unsigned base, FifoWindow range) {
    Rig rig(p,p.clock());
    auto& chip = rig.chip;
    const auto bytes = pattern(400,12);
    Controller::FifoWrite send(rig.owner);
    const auto w = finish(send,send.startScratch({base,400,write,range},{base,400,source(bytes)},deadline,1));
    check(w.detail.code == C::Success && !w.handshakePossiblyConsumed &&
          matches(p.lanes,chip,0,true,base,bytes,w) &&
          std::equal(bytes.begin(),bytes.end(),chip.ram.data()+(base-0x1000)),"scratch write oracle");
    Controller::FifoRead receive(rig.owner);
    Bytes out(400);
    auto readBack = [&](bool repeated) {
        const auto start = chip.log.size();
        auto r = finish(receive,receive.startScratch({base,400,read,range},
                        {base,400,destination(out)},deadline,1));
        check(r.spanValid() && !r.handshakePossiblyConsumed && (out == bytes) != repeated &&
              matches(p.lanes,chip,start,false,base,bytes,r) != repeated,"detect repeated prefix in RX and storage");
    };
    readBack(false);
    std::copy_n(bytes.data(),144,chip.ram.data()+(base-0x1000)+256);
    readBack(true);
}
} // namespace

int main() {
    const auto exercise = [](Part p) {
        for (bool sending : {false,true}) {
            mailbox(p,sending);
            for (auto stop : {Stop::Refused,Stop::Short,Stop::Lost,Stop::Late,Stop::Reset,Stop::Release})
                interrupted(p,sending,stop);
        }
        processImages(p);
        if (!p.direct()) for (bool refused : {false,true}) {
            lostReadLaunch(p,refused,0,16);
            for (unsigned lane = 0; lane < 4; ++lane) {
                lostReadLaunch(p,refused,lane,64-lane);
                lostReadLaunch(p,refused,lane,65-lane);
            }
        }
        slowReader(p,0x1101,FifoWindow::Lower);
        if (!p.direct()) for (unsigned cut : {0u,1u,111u,112u}) boundary(p,cut);
        if (p.direct()) {
            scratch(p,0x1F01,FifoWindow::Lower);
            slowReader(p,0x1F01,FifoWindow::Lower);
        }
        revoke(p);
        deactivate(p);
        for (unsigned lane = 0; lane < 4; ++lane) scratch(p,0x1300+lane,FifoWindow::Lower);
#if defined(LAN925X_ENABLE_UPPER_FIFO_WINDOW) && LAN925X_ENABLE_UPPER_FIFO_WINDOW
        if (!p.direct() && p.modern()) {
            scratch(p,0x1F01,FifoWindow::ExtendedUnverified);
            slowReader(p,0x1F01,FifoWindow::ExtendedUnverified);
        }
#endif
    };
    for (auto p : {Part{Device::Lan9252,compat52},Part{Device::Lan9253,compat53},
                   Part{Device::Lan9254,compat54}}) {
        exercise(p);
        eachLane(p,exercise);
    }
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachLane(p,exercise);
        eachRate(p,processImages);
        exercise(p);
    }
#endif
    return failures ? 1 : 0;
}
