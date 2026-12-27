#pragma once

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

template<class Part>
constexpr Part directParts[]{{lan925x::Device::Lan9253,direct53},{lan925x::Device::Lan9254,direct54}};

} // namespace fixture
