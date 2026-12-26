// Synthetic declarations for compiler and linker checks only. Never flash.
constexpr bringup::Fixture fixtureConfig{
    {{lan925x::Device::Lan9252, lan925x::SpiPdi::Compatibility, 0x1234, 0,
      20'000'000, 40'000'000, true}, 12, 11, 13, 10},
    {0x5678,0,1}, 20, 64, {8,false}, {9,true}, true,false,false,false,false,false};
