// Synthetic declaration for compiler and linker checks only. Never flash.
constexpr bringup::Fixture fixtureConfig{
    {{lan925x::Device::Lan9253, lan925x::SpiPdi::Direct, 0x1234, 0,
      10'000'000, 10'000'000, true}, 12, 11, 13, 10},
    {0x5678,0,1,0}, 53, 64, {8,false}, {9,true}, true,false,false,false,false,false};
