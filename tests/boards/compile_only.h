// Synthetic compiler input only. These pins and revision describe no qualified board.
constexpr bringup::Board board{
    {lan925x::Device::Lan9252, lan925x::SpiPdi::Compatibility, 0x1234, 0,
     40'000'000, 40'000'000, true},
    12, 11, 13, 10};
