#include <LAN925x/LAN925x.h>
#include "support/SpiVectors.h"

#include <cstdio>
#include <limits>

namespace {
using namespace fixture;
using namespace lan925x;
using D = SmDirection;
using M = SmMode;
using E = CoreEffect;
constexpr auto lower = FifoWindow::Lower;
constexpr auto extended = FifoWindow::ExtendedUnverified;
constexpr auto big = (std::numeric_limits<std::size_t>::max)();
#if defined(LAN925X_ENABLE_UPPER_FIFO_WINDOW) && LAN925X_ENABLE_UPPER_FIFO_WINDOW
constexpr bool option = true;
#else
constexpr bool option = false;
#endif

unsigned failures{};
void check(bool pass, const char* message) {
    if (!pass && ++failures <= 12) std::fprintf(stderr, "FAIL: %s\n", message);
}

struct Part {
    Device device;
    Map map;
    RateCase rate{};
    bool first() const { return map.part == 0x9252; }
    bool direct() const { return map.pdi == 0x82; }
    SpiProfile profile() const {
        return {device, SpiPdi(map.pdi), 0x1234, 3, direct() ? 12000000u : 40000000u, 40'000'000, true};
    }
    StartupBoard board() const {
        StartupBoard b{0x5678, 0, 1};
        if (!first()) b.spiConfiguration = 0;
        return b;
    }
};

struct Rig {
    ChipModel chip;
    ParitySetup setup;
    Controller owner;
    Byte bytes[128]{};
    const Byte source[128]{};
    RamBuffer read{bytes, nullptr, sizeof bytes};
    RamBuffer write{nullptr, source, sizeof source};
    explicit Rig(Part p) : chip(p.map),
        setup(chip,p.rate,p.profile(), p.board(),p.first() ? 8 : 9),
        owner(setup.port,setup.spi,setup.board) {
        check(!owner.planScratch({0x1000,1,D::PdiRead}, {0x1000,1,read}) &&
              chip.log.empty(), "scratch requires startup");
        check(owner.startup(10000,{1,1,1}).detail.code == OperationCode::Success, "startup");
        chip.log.clear();
        chip.bus.sessions = 0;
    }
    ~Rig() {
        check(chip.log.empty() && chip.bus.sessions == 0, "no exchange or CS after startup");
        for (auto b : bytes) check(!b, "planning leaves storage alone");
    }
};

void scratch(Part p) {
    Rig r(p);
    auto& c = r.owner;
    const ScratchWindow region{0x1000,4096,D::PdiRead};
    check(c.planScratch(region,{0x1FFC,4,r.read}) &&
          !c.planScratch(region,{0x1FFC,5,r.read}) &&
          c.planScratch({0x1FFF,1,D::PdiWrite},{0x1FFF,1,r.write}), "last scratch bytes");
    for (auto s : {RamSpan{0x1000,0,r.read}, RamSpan{0x1000,big,r.read},
                   RamSpan{big,1,r.read}, RamSpan{0xFFF,2,r.read}, RamSpan{0x2000,1,r.read},
                   RamSpan{0x1000,1,r.write}, RamSpan{0x1000,1,{}},
                   RamSpan{0x1000,1,{r.bytes,r.source,1}}, RamSpan{0x1000,129,r.read}})
        check(!c.planScratch(region,s), "scratch range, direction and capacity");
    for (auto w : {ScratchWindow{0x1000,big,D::PdiRead}, ScratchWindow{big,1,D::PdiRead},
                   ScratchWindow{0x1000,0,D::PdiRead}, ScratchWindow{0x1000,2,D::Reserved},
                   ScratchWindow{0x1000,2,D::PdiRead,static_cast<FifoWindow>(42)},
                   ScratchWindow{0x1001,8,D::PdiRead}, ScratchWindow{0x1000,1,D::PdiRead}})
        check(!c.planScratch(w,{0x1000,2,r.read}), "whole scratch declaration and containment");
    unsigned observations{};
    r.chip.hooks.observing = [&] {
        ++observations;
        c.revokeMappings();
    };
    check(!c.planScratch(region,{0x1000,1,r.read}) && observations == 1,
          "remap during scratch validation");
}

void mailbox(Part p, D direction) {
    Rig r(p);
    auto& c = r.owner;
    const bool read = direction == D::PdiRead;
    const ManagerSpan sm{read ? 0u : 1u,direction,M::Mailbox,read ? 0x1000u : 0x1080u,128};
    const auto token = c.bindMapping(sm);
    check(token.has_value(), "mailbox binding");
    if (!token) return;
    const ImageWindow w(*token,sm);
    const auto base = sm.start;
    auto b = read ? r.read : r.write;
    b.capacity = 6;
    check(!c.planSpan(w,{base+1,1,b}) && !c.planImage(w,b), "need first byte and enough storage");
    const auto header = c.planSpan(w,{base,6,b});
    check(header && header->opened() == E::Completed && header->closed() == E::None,
          "six-byte header opens");
    if (!header) return;
    b.capacity = 128;
    const auto payload = c.planSpan(*header,{base+6,23,b});
    check(payload && payload->closed() == E::None, "payload follows header");
    if (!payload) return;
    check(!c.planSpan(*payload,{base+28,2,b}) && !c.planSpan(*payload,{base+1,1,b}) &&
          !c.planSpan(*payload,{base+127,2,b}) && !c.planSpan(*payload,{base+128,1,b}),
          "overlap, backwards and cross-manager");
    const RamSpan restart{base,1,b};
    const auto shorter = c.planSpan(*payload,restart);
    check(shorter && c.planSpan(*shorter,{base+1,1,b}), "restart replaces the old cursor");
    const auto skipped = c.planSpan(*payload,restart,E::None);
    check(skipped && skipped->opened() == E::Completed && skipped->closed() == E::None &&
          !c.planSpan(*skipped,{base+1,1,b}) && c.planSpan(*skipped,{base+29,1,b}),
          "unstarted restart preserves the old cursor");
    check(!c.planSpan(*payload,restart,static_cast<E>(255)), "unknown effect");
    const auto end = c.planSpan(*payload,{base+127,1,b});
    check(end && end->closed() == E::Completed && !c.planSpan(*end,{base+127,1,b}),
          "gap then last byte, no double close");
    if (!end) return;
    const auto ack = c.planSpan(*end,{base,1,b});
    check(ack && ack->opened() == E::Completed && ack->closed() == E::None, "first byte alone");
    if (!ack) return;
    const auto possible = c.planSpan(*end,{base,1,b},E::Possible);
    check(possible && possible->uncertain() && possible->opened() == E::Possible &&
          possible->closed() == E::None && !c.planSpan(*possible,{base,1,b}), "possible first byte");
    if (!read) {
        const auto combined = c.planSpan(*ack,{base,29,b});
        check(combined && combined->closed() == E::None, "combined header and payload write");
        if (combined) {
            const auto sent = c.planSpan(*combined,{base+127,1,b});
            check(sent && sent->closed() == E::Completed, "final write skips unused bytes");
        }
    }
    const auto full = c.planSpan(*ack,{base,128,b});
    check(full && full->opened() == E::Completed && full->closed() == E::Completed,
          "restart at first byte without finishing previous session");
    const auto next = c.planImage(*payload,b);
    check(next && next->closed() == E::Completed, "whole image wraps session");
    const auto none = c.planSpan(*header,{base+6,1,b},E::None);
    check(none && c.planSpan(*none,{base+6,1,b}), "unstarted span leaves cursor");
    const auto maybe = c.planImage(w,b,E::Possible);
    check(maybe && maybe->uncertain() && maybe->opened() == E::Possible &&
          maybe->closed() == E::Possible && !c.planImage(*maybe,b), "uncertain whole image");
    const auto middle = c.planSpan(*header,{base+6,1,b},E::Possible);
    check(middle && middle->uncertain() && middle->opened() == E::Completed &&
          middle->closed() == E::None && !c.planSpan(*middle,{base+8,1,b}), "uncertain middle");
    const auto last = c.planSpan(*payload,{base+127,1,b},E::Possible);
    check(last && last->opened() == E::Completed && last->closed() == E::Possible,
          "ambiguous last byte");
}

void ownership(Part p) {
    Rig r(p), other(p);
    auto& c = r.owner;
    const ManagerSpan sm{3,D::PdiWrite,M::Buffered,0x1130,112};
    auto modified = sm;
    modified.length = 1;
    check(!c.bindMapping(modified), "one-byte watchdog");
    const auto token = c.bindMapping(sm);
    check(token.has_value(), "buffer binding");
    if (!token) return;
    const ImageWindow w(*token,sm);
    const RamSpan start{0x1130,1,r.write};
    const auto a = c.planSpan(w,start);
    check(a && c.planSpan(*a,{0x119F,1,r.write}) && !c.planSpan(*a,{0x119F,2,r.write}),
          "single buffered copy");
    Byte allocation[336]{};
    const RamBuffer large{nullptr,allocation,336};
    check(c.planImage(w,large) && !c.planSpan(w,{0x1130,336,large}) &&
          !c.planSpan(w,{0x1130,0,large}) && !c.planSpan(w,{0x1130,big,large}) &&
          !c.planSpan(w,{big,1,large}) && !c.planImage(w,r.read) &&
          !c.planImage(w,{nullptr,r.source,111}) && !other.owner.planImage(w,large),
          "storage, direction, length and binding");
    for (unsigned i = 0; i < 5; ++i) {
        modified = sm;
        if (i == 0) modified.length = 336;
        if (i == 1) modified.start++;
        if (i == 2) modified.manager--;
        if (i == 3) modified.mode = M::Mailbox;
        if (i == 4) modified.direction = D::PdiRead;
        check(!c.planImage({*token,modified},i == 4 ? r.read : large), "exact token match");
    }
    r.chip.hooks.observing = [&] { c.revokeMappings(); };
    check(!c.planSpan(w,start), "revoked during observation");
    r.chip.hooks.observing = {};
    check(a && !c.planSpan(*a,{0x1131,1,r.write}) && !c.planImage(w,r.write), "revoked copies");
    const auto fresh = c.bindMapping(sm);
    ++r.chip.generation;
    check(fresh && !c.planImage({*fresh,sm},r.write) && c.state() == AccessState::Closed,
          "reset invalidates the session");
}

void upperMailbox(Part p, D direction) {
    Rig r(p);
    auto& c = r.owner;
    const auto budget = ramBudget(p.device,{4096,4096,0,0,0});
    check(budget.fits() == !p.first(), "independent 8 KiB budget");
    const ManagerSpan sm{1,direction,M::Mailbox,0x2000,4096};
    const auto token = c.bindMapping(sm);
    check(token.has_value() == !p.first(), "upper mailbox reservation");
    if (!token) return;
    Byte bytes[4096]{};
    const auto b = direction == D::PdiRead ? RamBuffer{bytes,nullptr,sizeof bytes}
                                          : RamBuffer{nullptr,bytes,sizeof bytes};
    check(c.planImage({*token,sm},b).has_value() == p.direct(), "only direct reaches upper RAM by default");
    const auto full = c.planImage({*token,sm,extended},b);
    check(option && !p.direct() ? full && full->closed() == E::Completed : !full, "explicit upper mailbox");
}

void boundary(Part p) {
    Rig r(p);
    auto& c = r.owner;
    const bool upper = option && !p.first();
    for (auto d : {D::PdiRead,D::PdiWrite}) {
        const auto b = d == D::PdiRead ? r.read : r.write;
        const auto dir = d == D::PdiRead ? FifoDirection::Read : FifoDirection::Write;
        const RamSpan cross{0x1FFF,2,b};
        check(!c.planScratch({0x1000,8192,d},cross) &&
              !c.planScratch({0x2000,4096,d},{0x2000,1,b}) &&
              !planFifoBurst(p.profile(),dir,0x1FFF,2,0,2,64), "budget grants no upper access");
        const ScratchWindow region{0x1000,8192,d,extended};
        check(c.planScratch(region,cross) == upper &&
              c.planScratch(region,{0x2FFC,4,b}) == upper &&
              !c.planScratch(region,{0x2FFC,5,b}) &&
              !c.planScratch({0x2FFC,5,d,extended},{0x2FFC,1,b}) &&
              c.planScratch({0x1000,1,d,extended},{0x1000,1,b}) == upper,
              "extended declaration and last DWORD");
        const auto burst = planWindowBurst(p.profile(),extended,dir,0x1FFF,2,0,2,64);
        check(upper ? burst && burst->words == 2 && burst->firstLane == 3 && burst->imageBytes == 2
                    : !burst, "unaligned crossing");
        const auto second = planWindowBurst(p.profile(),extended,dir,0x1FFF,2,1,1,64);
        check(upper ? second && second->firstLane == 0 && second->imageOffset == 1 &&
                      second->imageBytes == 1 : !second, "crossing split at one credit");
        const auto tail = planWindowBurst(p.profile(),extended,dir,0x1FFE,4098,1024,16,64);
        check(upper ? tail && tail->words == 1 && tail->firstLane == 0 &&
                      tail->imageOffset == 4094 && tail->imageBytes == 4 : !tail,
              "last DWORD after 1024 words of an unaligned transfer");
        const std::size_t minimum = dir == FifoDirection::Write ? 7u : p.first() ? 8u : 9u;
        check(planWindowBurst(p.profile(),lower,dir,0x1FFF,1,0,1,minimum) &&
              !planWindowBurst(p.profile(),lower,dir,0x1FFF,1,0,1,minimum-1), "frame capacity");
        const ManagerSpan sm{0,d,M::Mailbox,0x1FFF,2};
        const auto token = c.bindMapping(sm);
        check(token.has_value() == !p.first(), "physical mapping independent of FIFO");
        if (token) {
            check(!c.planSpan({*token,sm},{0x1FFF,1,b}) &&
                  c.planImage({*token,sm,extended},b).has_value() == upper, "entire mapped window");
        }
        // Only the first copy needs FIFO reach. All three must fit in physical RAM.
        const ManagerSpan edge{2,d,M::Buffered,0x1FFE,2};
        const auto buffered = c.bindMapping(edge);
        check(buffered.has_value() == !p.first(), "backing copies beyond the lower window");
        if (buffered) {
            const ImageWindow w{*buffered,edge};
            check(c.planImage(w,b) && !c.planSpan(w,{0x1FFE,6,b}), "only one copy accessible");
        }
    }
}
} // namespace

int main() {
    const auto exercise = [](Part p) {
        scratch(p);
        mailbox(p,D::PdiRead);
        mailbox(p,D::PdiWrite);
        upperMailbox(p,D::PdiRead);
        upperMailbox(p,D::PdiWrite);
        ownership(p);
        if (!p.direct()) boundary(p);
    };
    for (Part p : {Part{Device::Lan9252,compat52}, Part{Device::Lan9253,compat53},
                   Part{Device::Lan9254,compat54}}) exercise(p);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,exercise);
        exercise(p);
    }
#endif
    return failures ? 1 : 0;
}
