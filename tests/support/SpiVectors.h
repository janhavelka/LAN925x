#pragma once

#include <LAN925x/Controller.h>
#include "ChipModel.h"

namespace fixture {

inline lan925x::SpiProfile testSpi(lan925x::Device device, Map map, Word hz) {
    if (!hz) hz = map.pdi == 0x82 ? 12000000u : 40000000u;
    return {device,lan925x::SpiPdi(map.pdi),0x1234,3,hz,80000000,true};
}

// Literal layouts independent of the planner and model decoder. DS00003421B
// sections 9.3.2.1-2, DS00003422B sections 9.3.2.1-2, reset dummy counts.
inline Bytes directFrame(unsigned address, unsigned width, const Byte* data = nullptr) {
    const unsigned header = data ? 3 : 5 + address % 4;
    Bytes bytes(header + width);
    bytes[0] = data ? 2 : 11;
    bytes[1] = Byte((data && width > 1 ? 0xC0u : 0x40u) | (address >> 8));
    bytes[2] = Byte(address);
    if (data) std::copy_n(data, width, bytes.data()+header);
    else bytes[3] = Byte(width);
    return bytes;
}

inline Bytes directWord(unsigned address, unsigned width, std::optional<Word> value = {}) {
    const Word v = value.value_or(0);
    const Byte bytes[]{Byte(v),Byte(v>>8),Byte(v>>16),Byte(v>>24)};
    return directFrame(address,width,value ? bytes : nullptr);
}

// One-based failing CS in a trace with one CSR poll or one direct frame
// per field. The short case omits the final byte. Commands start only
// after their high byte. A failed CS release is resolved by the test.
struct ServiceFault {
    std::size_t index;
    bool issued, outstanding, uncertainWrite, accepted;
    ServiceFault(bool direct, const std::vector<Bytes>& frames, std::size_t n, unsigned fault)
        : index((n-1)/(direct ? 1u : 4u)) {
        const auto offset = (n-1)%4;
        const auto& f = frames[direct ? index : 4*index+1];
        const bool write = f[0] == 2 && (direct || f[2] == 0);
        const auto launch = write ? 2u : 1u;
        outstanding = !direct && ((fault && offset == launch) || offset == launch+1);
        issued = direct ? fault != 0 : outstanding;
        uncertainWrite = direct ? write && issued :
                         (fault && (offset == launch || (write && offset == 1))) ||
                         (write && offset == 3);
        accepted = direct ? fault >= 2 : offset > launch || (offset == launch && fault >= 2);
    }

    lan925x::CoreEffect effect(std::size_t field, std::size_t completion) const {
        using E = lan925x::CoreEffect;
        if (index > completion) return E::Completed;
        return index > field || (index == field && issued) ? E::Possible : E::None;
    }
    lan925x::CoreEffect effect(std::size_t field) const { return effect(field,field); }
    bool committed(std::size_t field) const { return index > field || (index == field && accepted); }
};

template<class Part>
constexpr Part directParts[]{{lan925x::Device::Lan9253,direct53},{lan925x::Device::Lan9254,direct54}};

} // namespace fixture
