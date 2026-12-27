#include "support/FifoRig.h"
#include "support/SpiVectors.h"
#include "support/IrqModel.h"

#include <type_traits>

namespace {
using namespace fifo_test;
namespace fx = spanEffect;
using Work = Controller::SpanAccess;
static_assert(!std::is_copy_constructible_v<Work> && !std::is_move_constructible_v<Work>);

struct Access {
    unsigned address, length;
    bool write;
    Word effects{};
};

// Public HAL shapes. The source walk and exceptions are in the prompt report.
constexpr Access registers[]{
    {0x140,1,false}, {0x110,2,false}, {0x10,2,false}, {0x12,2,false}, {0x220,4,false},
    {0x120,2,false,fx::alControl}, {0x134,2,true}, {0x130,2,true},
    {0x134,2,false}, {0x130,2,false}, {0x204,4,true}, {0x204,4,false},
    {0x800,8,false,fx::activation}, {0x805,1,false}, {0x806,1,false,fx::activation},
    {0x807,1,false}, {0x807,1,true,fx::managerControl}, {0x440,2,false,fx::watchdog},
    {0x910,4,false,fx::snapshot}, {0x981,1,false}, {0x9A0,4,false}, {0x9A4,4,false},
    {0x980,5,false}, {0x9A0,8,false}, {0x220,2,false}
};
constexpr Access cyclic[]{
    {0x1100,16,false,fx::bufferStart|fx::bufferEnd},
    {0x1130,112,true,fx::bufferStart|fx::bufferEnd}
};
constexpr Access mailbox[]{
    {0x1000,6,false,fx::bufferStart}, {0x1006,13,false}, {0x107F,1,false,fx::bufferEnd},
    {0x1080,19,true,fx::bufferStart}, {0x10FF,1,true,fx::bufferEnd},
    {0x1080,1,true,fx::bufferStart}
};

RamSpan request(Access a, Bytes& data) {
    return {a.address,a.length,{a.write ? nullptr : data.data(),a.write ? data.data() : nullptr,data.size()}};
}

SpanResult run(Controller& owner, Access a, Bytes& data, SpanOptions options) {
    const auto span = request(a,data);
    return a.write ? owner.writeSpan(span,deadline,1,options) : owner.readSpan(span,deadline,1,options);
}

// Independent of production framing and register selectors.
struct Wire {
    bool modern;
    bool direct{};
    std::vector<Bytes> frames{};
    void read(Byte low) {
        frames.push_back(modern ? Bytes{11,3,low,4,0,0,0,0,0} : Bytes{11,3,low,0,0,0,0,0});
    }
    void csr(unsigned address, unsigned width, const Byte* src = nullptr) {
        if (direct) {
            frames.push_back(directFrame(address,width,src));
            return;
        }
        read(4);
        if (src) {
            Bytes data{2,3,0,0,0,0,0};
            for (unsigned i = 0; i < width; ++i) data[3+i] = src[i];
            frames.push_back(data);
        }
        frames.push_back({2,3,4,Byte(address),Byte(address>>8),Byte(width),Byte(src ? 128 : 192)});
        read(4);
        if (!src) read(0);
    }
    void manager(unsigned base) {
        csr(base,2);
        csr(base+2,2);
        for (unsigned i = 4; i < 8; ++i) csr(base+i,1);
    }
    void fifo(Access a, const Bytes& payload, RateCase rate = {}) {
        if (rate.hz == 80'000'000) {
            // Aligned cyclic pair, §9.3.2.3. Six initial FASTREAD
            // dummies and three gaps of three before later DWORDs.
            if (!a.write) {
                Bytes readFrame(35);
                readFrame[0] = 11;
                readFrame[1] = 0x51;
                readFrame[3] = 16;
                frames.push_back(readFrame);
            } else {
                Bytes frame{2,0xD1,0x30};
                for (std::size_t i = 0; i < payload.size(); ++i) {
                    if (i) frame.insert(frame.end(),i%4 ? 2u : 4u,0);
                    frame.push_back(payload[i]);
                }
                frames.push_back(frame);
            }
            return;
        }
        if (direct) {
            // The chosen reads fit in one frame. Short writes use a 64-byte port.
            const auto step = rate.longer ? a.length : 61u;
            for (unsigned i = 0; i < a.length; i += step)
                frames.push_back(directFrame(a.address+i,(std::min)(a.length-i,step),
                                             a.write ? payload.data()+i : nullptr));
            return;
        }
        const Byte cmd = a.write ? 20 : 12;
        read(cmd);
        frames.push_back({2,3,Byte(cmd-4),Byte(a.address),Byte(a.address>>8),Byte(a.length),0});
        frames.push_back({2,3,cmd,0,0,0,128});
        const auto skip = a.address%4;
        Bytes data((skip+payload.size()+3)/4*4);
        std::copy(payload.begin(),payload.end(),data.begin()+skip);
        for (std::size_t pos = 0; pos < data.size();) {
            read(cmd);
            const auto n = (std::min<std::size_t>)(data.size()-pos,(!a.write && modern) ? 56u : 60u);
            const auto header = a.write ? 3u : modern ? 5u : 4u;
            Bytes frame(header+n);
            frame[0] = a.write ? 2 : 11;
            if (a.write) {
                frame[2] = 32;
                for (std::size_t i = 0; i < n; ++i) frame[header+i] = data[pos+i];
            } else if (modern) frame[3] = Byte(n);
            frames.push_back(frame);
            pos += n;
        }
        read(cmd);
    }
    void verify(const ChipModel& m, std::size_t first, const SpanResult& r) const {
        std::size_t bytes{};
        if (direct) check(!r.lastCommand && !r.detail.open.csrCommandOutstanding &&
                          !r.detail.open.fifoEngineActive,"no indirect state on the direct map");
        check(m.log.size() == first+frames.size() && m.bus.sessions == m.log.size() &&
              r.detail.attempts == frames.size(),"exact CS and callback count");
        for (const auto& f : frames) {
            if (first >= m.log.size()) return;
            const auto& s = m.log[first++];
            check(s.requested == f && s.miso.size() == f.size() && s.reported.received == f.size() &&
                  s.clocked == f.size() && s.released && s.deadline == deadline && s.error == Error::None,
                  "exact MOSI, RX and deadline");
            bytes += f.size();
        }
        check(r.detail.sent == bytes && r.detail.received == bytes,"exact wire progress");
    }
};

void deny(Rig& rig, Access a, SpanOptions options = {}, Byte fill = guard) {
    const auto before = rig.chip.log.size();
    Bytes data(a.length,fill);
    const auto r = run(rig.owner,a,data,options);
    check(r.detail.code == C::InvalidRequest && !r.detail.attempts && !r.completed && !r.possible &&
          !r.possibleEffects && rig.chip.log.size() == before && data == Bytes(a.length,fill),
          "whole span refused before CS");
}

void replay(Part p) {
    Rig rig(p,p.clock());
    auto& m = rig.chip;
    check(m.requestAl(0x18) && m.activateManager(0,3),"post control and activation");
    m.core[0x220] |= 64;
    m.core[0x440] = 1;
    m.core[0x10] = 9;
    m.core[0x13] = 6;
    m.core[0x981] = 3;
    m.core[0x9A2] = 5;
    m.core[0x9A4] = 99;
    m.systemNs = 0x1234567887654321ull;
    for (auto a : registers) {
        // A missing managerControl bit must reject an otherwise valid Repeat Ack.
        if (a.effects) deny(rig,a,{~a.effects},a.write ? Byte{2} : guard);
        const auto before = m.log.size();
        const auto pending = m.core[0x220];
        Bytes expected(m.core.data()+a.address,m.core.data()+a.address+a.length);
        Wire wire{p.modern(),p.direct()};
        if (a.write) {
            if (a.address == 0x134) expected = {0x20,0x10};
            if (a.address == 0x130) expected = {0x14,0};
            if (a.address == 0x204) expected = {0x41,0x0F,0,0x80};
            if (a.address == 0x807) expected = {2};
            if (a.address == 0x130) wire.csr(0x141,1);
            wire.csr(a.address,a.length,expected.data());
            if (a.address == 0x204) wire.csr(0x204,4);
        } else if (a.address == 0x800) wire.manager(0x800);
        else if (a.address == 0x980) {
            wire.csr(0x980,1);
            wire.csr(0x981,1);
            wire.csr(0x982,2);
            wire.csr(0x984,1);
        } else if (a.length == 8) {
            wire.csr(0x9A0,4);
            wire.csr(0x9A4,4);
        } else wire.csr(a.address,a.length);
        if (a.address == 0x910) expected = {0x21,0x43,0x65,0x87};
        Bytes data = a.write ? expected : Bytes(a.length,guard);
        const auto r = run(rig.owner,a,data,{a.effects});
        wire.verify(m,before,r);
        check(r.detail.code == C::Success && r.completed == a.length && r.possible == a.length &&
              r.completedEffects == a.effects && r.possibleEffects == a.effects &&
              r.detail.operation == (a.write ? Operation::SpanWrite : Operation::SpanRead) &&
              data == expected && std::equal(expected.begin(),expected.end(),m.core.data()+a.address),
              "stack call and byte order");
        const auto cleared = a.address == 0x120 ? 1 : a.address == 0x800 ? 16 : a.address == 0x440 ? 64 : 0;
        check(m.core[0x220] == (pending & ~cleared),"exact AL events cleared");
    }
    check(!m.changedManagers && m.systemLatches == 1 && m.requestAl(4),"one time latch, AL released");
}

void images(Part p, bool mail) {
    Rig rig(p,p.clock());
    auto& m = rig.chip;
    if (p.direct())
        check(m.configurations == unsigned(p.rate.configure) &&
              m.core[0x150] == Byte(p.rate.pin()),"selected configuration and WAIT_ACK routing");
    const unsigned rx = mail ? 0 : 2;
    const unsigned tx = rx+1;
    const ManagerSpan out{rx,SmDirection::PdiRead,mail ? SmMode::Mailbox : SmMode::Buffered,
                          mail ? 0x1000u : 0x1100u, mail ? 128u : 16u};
    const ManagerSpan in{tx,SmDirection::PdiWrite,out.mode,mail ? 0x1080u : 0x1130u,mail ? 128u : 112u};
    check(m.configureBuffer(rx,Word(out.start),Word(out.length),mail,true) &&
          m.configureBuffer(tx,Word(in.start),Word(in.length),mail,false),"configure pair");
    auto read = rig.owner.bindMapping(out).value();
    auto write = rig.owner.bindMapping(in).value();
    Bytes message(out.length), response(in.length), peer(in.length);
    for (unsigned i = 0; i < message.size(); ++i) message[i] = Byte(i+10);
    for (unsigned i = 0; i < response.size(); ++i) response[i] = Byte(i+80);
    if (mail) {
        message[0] = response[0] = 13;
        message[1] = response[1] = response.back() = 0;
    }
    check(m.networkAccess(rx,true,0,message),"peer fills image");
    SpanOptions options{};
    unsigned total{};
    auto transfer = [&](Access a) {
        if (a.address == out.start) options.window = read;
        if (a.address == in.start && !m.buffers[tx].writes) options.window = write;
        for (auto bit : {fx::bufferStart,fx::bufferEnd}) {
            if (!(a.effects & bit)) continue;
            options.effects = a.effects & ~bit;
            deny(rig,a,options);
        }
        options.effects = a.effects;
        auto& payload = a.write ? response : message;
        const auto head = payload.data()+(a.address-(a.write ? in.start : out.start));
        Bytes expected(head,head+a.length);
        if (a.write && a.length == 1) expected[0] = 0;
        Bytes data = a.write ? expected : Bytes(a.length,guard);
        Wire wire{p.modern(),p.direct()};
        wire.fifo(a,expected,p.rate);
        const auto first = m.log.size();
        const bool fast = p.rate.hz == 80'000'000;
        const bool held = p.rate.held();
        if (fast) {
            // ceil(bytes / 10) plus two ticks per stop and posted hold.
            m.hooks.observing = {};
            const auto limit = m.bus.nowUs + (a.write ? (held ? 96 : 42) : (held ? 12 : 4));
            const auto span = request(a,data);
            const auto refused = a.write ? rig.owner.writeSpan(span,limit,1,options) :
                                           rig.owner.readSpan(span,limit,1,options);
            check(refused.detail.code == C::Deadline && !refused.detail.attempts &&
                  !refused.fifo.handshakePossiblyConsumed && m.log.size() == first,
                  "exclusive cyclic wire and wait budget before CS");
            m.hooks.observing = [&m] { m.bus.advance(1); };
        }
        const auto r = run(rig.owner,a,data,options);
        wire.verify(m,first,r);
        if (fast && m.log.size() == first+1) {
            const auto& s = m.log[first];
            std::vector<std::size_t> slices;
            if (held && !a.write) slices = {10,7,7,7,4};
            if (held && a.write) {
                slices.assign(28,14);
                slices.front() = 17;
                slices.back() = 10;
            }
            check(s.segments == slices && s.pinOffsets.size() ==
                  (p.rate.pin() ? 1 + 2*(slices.size()-1) : 0),"cyclic slices and pin calls");
        }
        if (p.direct()) {
            for (auto i = first; i < m.log.size(); ++i)
                check(m.log[i].segments.empty() != held && m.log[i].pinOffsets.empty() != p.rate.pin(),
                      "selected held-CS policy on every RAM command");
        }
        total += r.detail.sent;
        check(r.detail.code == C::Success && data == expected && r.completed == a.length &&
              r.possible == a.length && r.fifo.next && r.fifo.handshakePossiblyConsumed &&
              r.completedEffects == a.effects && r.possibleEffects == a.effects &&
              r.detail.open.bufferPossiblyOpened == !(a.effects & fx::bufferEnd) &&
              !(m.core[0x221] & (1u << (a.write ? tx : rx))),"window byte and boundary effects");
        if (r.fifo.next) options.window = *r.fifo.next;
        if (a.write && (a.effects & fx::bufferEnd)) {
            if (mail) std::fill(response.begin()+19,response.end()-1,Byte{4});
            check(m.networkAccess(tx,false,0,peer) && peer == response,"peer sees published bytes");
        }
    };
    if (mail) {
        for (auto a : mailbox) transfer(a);
        check(m.log.size() == (p.direct() ? 6u : 36u) && total == (p.direct() ? 70u : p.modern() ? 326u : 305u) &&
              (m.core[0x80D] & 0xCB) == 128 && !(m.core[0x805] & 0xC8),"mailbox cost and ack open");
        for (auto polls : {0,1}) {
            const auto r = rig.owner.writeSpan({0x1080,19,{nullptr,response.data(),polls ? 1u : 19u}},
                                               deadline,std::uint16_t(polls),options);
            check(r.detail.code == C::InvalidRequest && r.detail.open.bufferPossiblyOpened &&
                  r.fifo.handshakePossiblyConsumed && r.fifo.detail.open.bufferPossiblyOpened &&
                  m.log.size() == (p.direct() ? 6u : 36u),"silent refusal retains ack opening");
        }
        transfer(mailbox[3]);
        transfer(mailbox[4]);
        check(m.buffers[tx].writes == 2,"restart after ack");
        deny(rig,mailbox[1],{0,read});
    } else {
        for (auto a : cyclic) transfer(a);
        const auto calls = p.rate.longer ? 2u : p.direct() ? 3u : 14u;
        const auto bytes = p.rate.hz == 80'000'000 ? 426u : p.rate.longer ? 136u :
                           p.direct() ? 139u : p.modern() ? 230u : 222u;
        check(m.log.size() == calls && total == bytes,"cyclic cost");
        deny(rig,{0x1100,15,false},{fx::bufferStart,read});
    }
    check(m.buffers[rx].reads == 1 && !m.buffers[rx].denied && !m.buffers[tx].denied,
          "one release, no wrong owner");
    rig.owner.revokeMappings();
    deny(rig,mail ? mailbox[0] : cyclic[0],{~Word{},read});
}


void rights(Part p) {
    Rig rig(p,p.clock());
    auto& m = rig.chip;
    // Network-only writes, even with every consuming effect declared.
    for (unsigned a : {0x20u,0x21u,0x30u,0x31u})
        deny(rig,{a,1,true},{~Word{}},1);
    deny(rig,{0x40,1,true},{~Word{}},0x52);
    deny(rig,{0xF00,p.device == Device::Lan9254 ? 4u : 2u,true},{~Word{}});
    check(!m.bus.sessions,"network writes never select the chip");
    for (unsigned a = 0xE00; a < 0xF80; ++a) deny(rig,{a,1,true},{~Word{}});
    for (unsigned a : {0xE00u,0xE08u,0xF00u,0xF18u,0x220u,0x510u,0x500u,0x120u,0x800u})
        deny(rig,{a,2,true},{~Word{}});
    for (Access a : {Access{0x120,3,false},{0x130,4,false},{0x800,7,true},{0x806,1,true},
                     {0x807,1,true},{0x600,14,false},{0xE00,13,false},{0xFFF,2,true},
                     {0x1000,1,false},{0x204,5,true},{0x130,2,true},{0x910,5,false},
                     {0x304,2,false},{0xF10,2,true},{0x980,6,false},{0x9B0,8,false}})
        deny(rig,a,{~Word{}});
    deny(rig,{0x800,p.modern() ? 65u : 33u,false},{~Word{}});
    deny(rig,{0x220,4,true},{~Word{}});
    Bytes id{0x21,0};
    check(run(rig.owner,{0x130,2,true},id,{}).detail.code == C::InvalidRequest,"reserved AL status bit");
    if (!p.modern()) {
        deny(rig,{0x30D,2,false});
        deny(rig,{0xF00,4,false});
    }
    Byte data[128]{};
    const auto max = ~std::size_t{};
    for (RamSpan s : {RamSpan{max,1,{data,nullptr,1}}, {0x440,max,{data,nullptr,max}},
                      {0x120,2,{data,nullptr,1}},{0x120,2,{data,data,2}},{0,0,{data,nullptr,1}}})
        check(rig.owner.readSpan(s,deadline,1,{~Word{}}).detail.code == C::InvalidRequest,"invalid bounds");
    check(m.log.empty(),"all static checks silent");
    Bytes user(127);
    for (unsigned i = 0; i < user.size(); ++i) user[i] = Byte(i);
    auto r = run(rig.owner,{0xF81,127,true},user,{});
    check(r.detail.code == C::Success && r.completed == 127 && r.detail.attempts == (p.direct() ? 33u : 132u) &&
          std::equal(user.begin(),user.end(),m.core.data()+0xF81),"unaligned user write through last byte");
    check(rig.owner.readSpan({0xF81,127,{data,nullptr,127}},deadline,1).completed == 127 &&
          std::equal(user.begin(),user.end(),data),"unaligned read");
    m.core[0x152] = 255;
    SpanOptions options{};
    options.gpio = {p.device == Device::Lan9254 ? PinPackage::Tqfp80 : PinPackage::Qfn64,0xFFFF,255,0};
    Bytes value{0xAB,0xCD};
    r = run(rig.owner,{0xF10,2,true},value,options);
    check(r.detail.code == C::Success && r.completed == 2 && m.core[0xF10] == 0xAB &&
          m.core[0xF11] == 0xCD,"guarded GPO write");
    m.core[0x141] = 1;
    check(run(rig.owner,{0x134,2,true},value,{}).completed == 2,"independent status code");
    value = {4,0};
    r = run(rig.owner,{0x130,2,true},value,{});
    check(r.detail.code == C::ConfigurationMismatch && r.detail.attempts == (p.direct() ? 1u : 4u) &&
          !r.possible && m.core[0x130] == 1 && rig.owner.state() == AccessState::Uncertain,
          "changed emulation contradicts startup");
}

void interrupted(Part p) {
    for (bool write : {false,true}) for (unsigned k = 0; k < 6; ++k) {
        Rig rig(p,p.clock());
        auto& m = rig.chip;
        const ManagerSpan sm{0,write ? SmDirection::PdiWrite : SmDirection::PdiRead,
                             SmMode::Mailbox,0x1000,128};
        check(m.configureBuffer(0,0x1000,128,true,!write),"install mailbox");
        Bytes bytes(128,12);
        if (!write) check(m.networkAccess(0,true,0,bytes),"peer request");
        const auto token = rig.owner.bindMapping(sm).value();
        const auto header = run(rig.owner,{0x1000,6,write},bytes,{fx::bufferStart,token});
        check(header.fifo.next.has_value(),"retain cursor");
        if (!header.fifo.next) continue;
        const auto n = m.log.size() + (p.direct() ? 1 : write ? 5 : 3);
        const auto size = p.direct() ? (write ? 4u : 9u) : 7u;
        auto& f = m.fault(n);
        if (!k) f.refuse = true;
        if (k == 1) f.stopAfter = size-1;
        if (k == 2) f.loseAfter = 0;
        if (k == 3) f.lateAfter = size;
        if (k == 4) f.resetAfter = size;
        if (k == 5) f.releaseAfter = size;
        const SpanOptions tail{fx::bufferEnd,*header.fifo.next};
        const auto r = run(rig.owner,{0x107F,1,write},bytes,tail);
        constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                            C::Invalidated,C::CleanupError};
        check(r.detail.code == codes[k] && r.fifo.detail.code == codes[k] &&
              flags(r.detail.open,!p.direct() && (write || k),true,k && (write || !p.direct()),k == 5) &&
              r.fifo.handshakePossiblyConsumed && !r.fifo.next && !r.completed &&
              r.possible == unsigned(k != 0) && r.possibleEffects == (k ? fx::bufferEnd : 0) &&
              !r.completedEffects && m.log.size() == n,"failed close and recovery obligations");
        const bool closed = k >= 2 || (k == 1 && p.direct() && !write);
        if (k != 4) check((write ? m.buffers[0].writes : m.buffers[0].reads) == unsigned(closed),
                          "actual handoff despite short or lost reply");
        if (p.direct() && !k) {
            // No clocks on the only frame. The prior header remains open.
            check(rig.owner.state() == AccessState::Ready && m.bus.sessions == n-1 &&
                  !r.detail.deviceEffectPossible, "refused before direct close");
            continue;
        }
        check(run(rig.owner,{0x107F,1,write},bytes,tail).detail.code == C::NotReady &&
              m.log.size() == n,"failed span cannot replay");
    }
}

void banks(Part p) {
    Rig rig(p,p.clock());
    auto& m = rig.chip;
    const unsigned count = p.modern() ? 8 : 4;
    Bytes data(8*count,guard);
    for (unsigned i = 0; i < count; ++i) check(m.activateManager(i,3),"arm whole bank");
    deny(rig,{0x800,8*count+1,false},{fx::activation});
    check(m.changedManagers == (1u << count)-1,"gap after last manager leaves every change");
    const auto r = run(rig.owner,{0x800,8*count,false},data,{fx::activation});
    const unsigned stride = p.direct() ? 6u : 24u;
    check(r.completed == data.size() && r.detail.attempts == stride*count &&
          std::equal(data.begin(),data.end(),m.core.data()+0x800) &&
          !m.changedManagers && !m.core[0x220],"all available managers");
    for (unsigned i = 0; i < count && m.log.size() == stride*count; ++i)
        check(m.log[stride*i+(p.direct() ? 4u : 18u)].activationCleared == (1u<<i),"individual activation effect");

    // A stack can also acknowledge each change with a separate byte read.
    for (unsigned i = 0; i < count; ++i) check(m.activateManager(i,1),"change Repeat Request");
    for (unsigned i = 0; i < 8; ++i) {
        const Access ack{0x806+8*i,1,false,fx::activation};
        if (i >= count) {
            deny(rig,ack,{fx::activation});
            continue;
        }
        deny(rig,ack);
        const auto first = m.log.size();
        Wire wire{p.modern(),p.direct()};
        wire.csr(ack.address,1);
        const auto single = run(rig.owner,ack,data,{fx::activation});
        wire.verify(m,first,single);
        const auto pending = (1u << count) - (2u << i);
        check(single.detail.code == C::Success && single.completed == 1 && data[0] == 1 &&
              single.completedEffects == fx::activation && m.changedManagers == pending &&
              (m.core[0x220] & 16) == (pending ? 16 : 0),"only last acknowledgement clears AL");
    }
    if (!p.modern()) return;
    const ManagerSpan high{4,SmDirection::PdiWrite,SmMode::Mailbox,0x2000,16};
    const auto token = rig.owner.bindMapping(high).value();
    check(m.configureBuffer(4,0x2000,16,true,false),"upper mailbox");
    const Access send{0x2000,16,true,fx::bufferStart | fx::bufferEnd};
    const SpanOptions upper{send.effects,ImageWindow(token,high,FifoWindow::ExtendedUnverified)};
    if (p.direct()) {
        deny(rig,send,upper);
        check(run(rig.owner,send,data,{send.effects,token}).completed == 16 &&
              m.buffers[4].writes == 1,"direct upper window without FIFO option");
        return;
    }
    deny(rig,send,{send.effects,token});
#if defined(LAN925X_ENABLE_UPPER_FIFO_WINDOW) && LAN925X_ENABLE_UPPER_FIFO_WINDOW
    check(run(rig.owner,send,data,upper).completed == 16 && m.buffers[4].writes == 1,
          "explicit upper window with feature");
#else
    deny(rig,send,upper);
#endif
}

void syncOwnership(Part p) {
    for (Access a : {Access{0x981,1,true},{0x9A0,4,true},{0x9A4,4,true},{0x9A0,8,true}}) {
        Rig rig(p,p.clock());
        auto& m = rig.chip;
        m.core[0x980] = 0x30;
        Bytes data(a.length,1);
        Wire wire{p.modern(),p.direct()};
        wire.csr(0x980,1);
        auto r = run(rig.owner,a,data,{});
        wire.verify(m,0,r);
        check(r.detail.code == C::ConfigurationMismatch && !r.completed && !r.possible &&
              !r.detail.open.writePossiblyCommitted && !r.detail.open.csrCommandOutstanding &&
              rig.owner.state() == AccessState::Ready,"network owns SYNC, no target write");
        check(run(rig.owner,{0x980,1,false},data,{}).completed == 1 && data[0] == 0x30,
              "stack can read after clean ownership refusal");
    }
    Rig rig(p,p.clock());
    rig.chip.core[0x980] = 0xFF;
    Bytes data(1,1);
    const auto r = run(rig.owner,{0x981,1,true},data,{});
    check(r.detail.code == C::FloatingBus && !r.possible && r.detail.attempts == (p.direct() ? 1u : 4u) &&
          rig.owner.state() == AccessState::Uncertain,"invalid SYNC guard still closes access");
}

void clocks(Part p) {
    for (unsigned fail : {0u,19u,23u,24u}) {
        IrqModel m(p.map);
        Controller owner(m.port(),{p.device,SpiPdi(p.map.pdi),0x1234,3,p.clock(),80000000,true},
                         p.modern() ? StartupBoard{0x5678,0,1,0} : StartupBoard{0x5678,0,1});
        m.elapsed = 0;
        check(owner.startup(deadline,{1,1,1}).detail.code == C::Success,"clock startup");
        m.log.clear();
        if (p.direct()) m.hooks.observing = [&] { m.bus.advance(1); };
        m.core[0x980] = 0x11;
        m.core[0x9A8] = 1;
        m.latchLevel(0,true,0x0807060504030201ull);
        SpanOptions options{};
        options.latch = {LatchChannel::Latch0,LatchRoute::SharedPad,true};
        Bytes data(8,guard);
        for (auto mask : {fx::latch,fx::snapshot}) {
            options.effects = mask;
            check(run(owner,{0x9B0,8,false},data,options).detail.code == C::InvalidRequest &&
                  m.log.empty(),"both edge effects required");
        }
        options.effects = fx::latch | fx::snapshot;
        if (fail && p.direct()) {
            auto& fault = m.fault(fail == 19 ? 6 : 7);
            if (fail == 24) fault.loseAfter = 0;
            else fault.stopAfter = 4;
        } else if (fail) m.fault(fail+unsigned(p.modern())).refuse = true;
        auto r = run(owner,{0x9B0,8,false},data,options);
        if (fail) {
            check(r.detail.code == (p.direct() ? C::LengthMismatch : C::TransferError) && !r.completed && data == Bytes(8,guard) &&
                  r.possible == (fail == 19 ? 4u : 8u) && r.possibleEffects == options.effects &&
                  r.completedEffects == (fail == 19 ? 0u : options.effects) &&
                  r.detail.open.csrCommandOutstanding == (!p.direct() && fail != 24) &&
                  m.edgeReads[0] == unsigned(p.direct() || fail != 19),"lost edge progress");
            continue;
        }
        check(r.detail.code == C::Success && r.completed == 8 && data == Bytes{1,2,3,4,5,6,7,8} &&
              r.completedEffects == options.effects && m.edgeReads[0] == 1 && !m.core[0x220],
              "consume edge once");
        check(run(owner,{0x9A8,1,true},data,options).completed == 1,"latch control");
        check(run(owner,{0x9AE,1,false},data,options).completed == 1 && data[0] == 4,"pin level");
        m.core[0x151] = 0x88;
        m.pulse(0);
        m.pulse(1);
        r = run(owner,{0x98F,1,false},data,{fx::sync1});
        check(r.completed == 1 && r.completedEffects == fx::sync1 && data[0] == 1 &&
              m.core[0x220] == 4 && m.releases[1] == 1,"selected SYNC only");
        check(run(owner,{0x9A0,8,true},data,{}).completed == 8 &&
              std::equal(data.begin(),data.end(),m.core.data()+0x9A0),"guard both cycles");
        for (unsigned address : {0x918u,0x990u,0x998u}) {
            std::copy(data.begin(),data.end(),m.core.data()+address);
            Bytes pair(8,guard);
            check(run(owner,{address,8,false},pair,{}).completed == 8 && pair == data,
                  "coherent named observation");
        }
    }
}

void bounds(Part p) {
    Rig rig(p,40000000), other(p,40000000);
    auto& m = rig.chip;
    Bytes data(8,guard);
    const auto span = request({0x800,8,false},data);
    const SpanOptions options{fx::activation};
    Work work(rig.owner);
    const auto minimum = p.modern() ? 41 : 38; // ceil(6 * (7+3*readBytes) / 5)
    check(work.startRead(span,m.bus.nowUs+minimum,1,options).detail.code == C::Deadline &&
          m.log.empty(),"reserve all commands");
    m.hooks.selected = [&] {
        check(work.check().detail.code == C::Busy &&
              work.startRead(span,deadline,1,options).detail.code == C::Busy,"reentry");
    };
    auto r = work.startRead(span,m.bus.nowUs+minimum+1,1,options);
    while (r.detail.code == C::Pending) r = work.check();
    check(r.completed == 8 && r.detail.attempts == 24,"tight complete deadline");
    m.hooks.selected = {};
    m.stuck = true;
    r = rig.owner.readSpan(span,deadline,3,options);
    check(r.detail.code == C::NotReady && r.detail.attempts == 5 && r.detail.open.csrCommandOutstanding,
          "bounded stalled poll");
    check(other.owner.readSpan(span,deadline,1,options).completed == 8,"second binding unaffected");
    {
        Work pending(other.owner);
        check(pending.startRead(span,deadline,1,options).detail.code == C::Pending,"pending launch");
    }
    check(other.owner.state() == AccessState::Uncertain,"abandonment");
}

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
void directLimits(Part p) {
    Rig rig(p,p.clock());
    auto& m = rig.chip;
    m.hooks.observing = {};
    Bytes data(8,guard);
    // Two single-DWORD writes need 14 wire bytes plus two posted holds.
    const auto hz = p.rate.hz ? p.rate.hz : p.clock();
    const auto cost = (14u*8'000'000 + hz-1)/hz + 4;
    const auto span = request({0xF80,8,true},data);
    check(rig.owner.writeSpan(span,m.bus.nowUs+cost,1).detail.code == C::Deadline &&
          m.log.empty(),"reserve both writes before first CS");
    if (p.rate.pacing == Pacing::Pause) m.hooks.observing = [&] { m.bus.advance(1); };
    m.core[0x140] = 0x80;
    const auto wrong = run(rig.owner,{0x140,1,false},data,{});
    check(wrong.detail.code == C::ConfigurationMismatch && !wrong.completed &&
          data[0] == guard && m.log.size() == 1,"do not publish a changed binding");

    Rig image(p,p.clock());
    auto& chip = image.chip;
    const ManagerSpan sm{3,SmDirection::PdiWrite,SmMode::Buffered,0x1130,112};
    check(chip.configureBuffer(3,0x1130,112,false,false),"cyclic input manager");
    const auto token = image.owner.bindMapping(sm).value();
    Bytes payload(112,0xAA);
    // Clock through 116D in both layouts. The one-CS command has
    // no earlier confirmed prefix, even though CS commits byte 62.
    const auto calls = p.rate.longer ? 1u : 2u;
    chip.fault(calls).stopAfter = p.rate.longer ? 65u : 4u;
    const auto r = run(image.owner,cyclic[1],payload,{cyclic[1].effects,token});
    check(r.detail.code == C::LengthMismatch && r.completed == (p.rate.longer ? 0u : 61u) &&
          r.possible == 112 && r.completedEffects == (p.rate.longer ? 0 : fx::bufferStart) &&
          r.possibleEffects == cyclic[1].effects &&
          flags(r.detail.open,false,true,true) && !r.fifo.next && chip.log.size() == calls &&
          chip.log.back().directAddresses.size() == (p.rate.longer ? 62u : 1u) &&
          chip.log.back().directAddresses.back() == 0x116D &&
          !chip.buffers[3].writes && image.owner.state() == AccessState::Uncertain,
          "partial final command commits a byte without closing or retrying");
}
#endif

void writeFaults(Part p) {
    for (unsigned n = 1; n <= (p.direct() ? 2u : 8u); ++n) for (unsigned k = 0; k < 6; ++k) {
        Rig rig(p,p.clock());
        auto& m = rig.chip;
        auto& f = m.fault(n);
        const auto size = p.direct() || n%4 == 2 || n%4 == 3 ? 7u : p.modern() ? 9u : 8u;
        if (!k) f.refuse = true;
        if (k == 1) f.stopAfter = size-1;
        if (k == 2) f.loseAfter = 0;
        if (k == 3) f.lateAfter = 1;
        if (k == 4) f.resetAfter = size;
        if (k == 5) f.releaseAfter = 1;
        Bytes data{1,2,3,4,5,6,7,8};
        const auto r = run(rig.owner,{0xF80,8,true},data,{});
        const unsigned done = n > (p.direct() ? 1u : 4u) ? 4 : 0;
        const bool sent = p.direct() ? k != 0 : n%4 == 0 || (n%4 == 3 && k);
        check(r.detail.code != C::Success && r.completed == done &&
              r.possible == done + (sent ? 4 : 0) && r.detail.attempts == n && m.log.size() == n &&
              r.detail.open.csrCommandOutstanding == (!p.direct() && sent) &&
              r.detail.open.writePossiblyCommitted == (done || sent || (n == 2 && k)) &&
              r.detail.open.busNotReleased == (k == 5),"write prefix and staging obligations");
        if (k == 2 && n == (p.direct() ? 2u : 8u))
            check(std::equal(data.begin(),data.end(),m.core.data()+0xF80),"lost poll after final commit");
    }
    Rig rig(p,p.clock());
    const auto verify = p.direct() ? 2u : 5u;
    rig.chip.fault(verify).refuse = true;
    Bytes data{5,6,7,8};
    const auto r = run(rig.owner,{0x204,4,true},data,{});
    check(r.detail.code == C::TransferError && r.completed == 4 && r.detail.open.writePossiblyCommitted &&
          rig.chip.log.size() == verify,"mask committed before failed readback");
}

void faults(Part p) {
    Wire wire{p.modern(),p.direct()};
    wire.manager(0x800);
    for (unsigned n = 1; n <= wire.frames.size(); ++n) for (unsigned k = 0; k < 7; ++k) {
        Rig rig(p,p.clock());
        auto& m = rig.chip;
        check(m.activateManager(0,3),"post change");
        auto& f = m.fault(n);
        const auto size = wire.frames[n-1].size();
        if (!k) f.refuse = true;
        if (k == 1) f.stopAfter = size-1;
        if (k == 2) f.loseAfter = 0;
        if (k == 3) f.lateAfter = 1;
        if (k == 4) f.resetAfter = size;
        if (k >= 5) f.releaseAfter = 1;
        if (k == 6) f.report = SpiTransfer{0,0,-12,-6,ClockActivity::Possible};
        Bytes data(8,guard);
        Work work(rig.owner);
        auto r = work.startRead(request({0x800,8,false},data),deadline,1,{fx::activation});
        while (r.detail.code == C::Pending) {
            const auto prior = r.detail.attempts;
            check(rig.owner.readField(EscRegister::Type,deadline,1).detail.code == C::Busy,"exclusive");
            r = work.check();
            check(r.detail.attempts-prior <= 2,"read step bound");
        }
        const auto& d = r.detail;
        constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                            C::Invalidated,C::CleanupError,C::TransferError};
        constexpr unsigned done[]{0,2,4,5,6,7,8};
        const auto i = p.direct() ? n-1 : (n-1)/4;
        const bool launch = !p.direct() && n%4 == 2 && k;
        const bool poll = !p.direct() && n%4 == 3;
        const bool possible = p.direct() ? k != 0 : launch || poll || n%4 == 0;
        const unsigned activation = p.direct() ? 5 : 18;
        const auto& o = d.open;
        check(d.code == codes[k] && d.attempts == n && m.log.size() == n &&
              d.cleanupError == (k >= 5 ? -6 : 0) && d.nativeError == (k == 6 ? -12 : k ? 0 : -9) &&
              d.attempt.lateReturn() == (k == 3) && d.attempt.generationChanged == (k == 4) &&
              o.csrCommandOutstanding == (launch || poll) && o.writePossiblyCommitted == launch &&
              o.busNotReleased == (k >= 5) && !o.fifoEngineActive && !o.bufferPossiblyOpened &&
              !o.transferNotRetired && !o.eepromClaimUnresolved && !o.eepromCommandOutstanding &&
              !o.miiClaimUnresolved && !o.miiCommandOutstanding,"fault and obligations");
        check(r.completed == done[i] && r.possible == done[i+unsigned(possible)] &&
              r.possibleEffects == (n > activation || (n == activation && k) ? fx::activation : 0) &&
              r.completedEffects == (n >= (p.direct() ? 6u : 20u) ? fx::activation : 0) &&
              std::all_of(data.begin()+done[i],data.end(),[](Byte b){ return b == guard; }),
              "confirmed prefix and possible effect");
        check(work.check().detail.code == C::InvalidRequest && m.log.size() == n,"no replay");
        if (k == 2 && n == (p.direct() ? 5u : 19u))
            check(m.log.back().activationCleared == 1 && !m.changedManagers,"lost consuming poll");
    }
}
} // namespace

int main() {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        for (auto pacing : {Pacing::Continuous,Pacing::Pause,Pacing::WaitAck})
            images({p.device,p.map,{80'000'000,true,true,pacing}},false);
#endif
        eachRate(p,[](Part q) {
            replay(q);
            images(q,false);
            images(q,true);
            faults(q);
            writeFaults(q);
            directLimits(q);
        });
        replay(p);
        images(p,false);
        images(p,true);
        interrupted(p);
        rights(p);
        banks(p);
        syncOwnership(p);
        clocks(p);
        faults(p);
        writeFaults(p);
        directLimits(p);
    }
#endif
    for (auto p : {Part{Device::Lan9252,compat52},Part{Device::Lan9253,compat53},
                   Part{Device::Lan9254,compat54}}) {
        replay(p);
        images(p,false);
        images(p,true);
        interrupted(p);
        banks(p);
        rights(p);
        syncOwnership(p);
        clocks(p);
        bounds(p);
        writeFaults(p);
        faults(p);
    }
    return failures ? 1 : 0;
}
