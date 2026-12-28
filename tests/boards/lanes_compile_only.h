// Synthetic build input only. No qualified board or pin timing.
constexpr bringup::LaneBoard board{
    {{lan925x::Device::Lan9253, lan925x::SpiPdi::Compatibility, 0x1234, 0,
      20'000'000, 20'000'000, true}, 12, 11, 13, 10},
    14, 9, lan925x::LaneFormat::QuadIo, {0x5678, 0, 1, 0}};
