// Synthetic compiler input only. These pins have no fixture declaration.
constexpr auto board = [] {
    bringup::Board value{{lan925x::Device::Lan9253, lan925x::SpiPdi::Beckhoff, 0x1234,
                          1, 10'000'000, 10'000'000, true}, 12, 11, 13, 10};
    value.beckhoff = lan925x::BeckhoffPortSettings{1, false, true, 1000};
    return value;
}();
