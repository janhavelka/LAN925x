// Synthetic declarations for compiler and linker checks only. Never flash.
constexpr bringup::Fixture fixtureConfig{
    {{lan925x::Device::Lan9254, lan925x::SpiPdi::Compatibility, 0x1234, 0,
      40'000'000, 40'000'000, true}, 12, 11, 13, 10},
    {0x5678,0,1,0}, 40, 64, {8,false}, {9,true}, true,true,true,true,true,true,
    lan925x::IrqPin::OpenDrainLow, 3};

#if LAN925X_BENCH_FRAME
constexpr std::uint8_t measurementFrame[]{11,0,100,4,0,0,0,0,0};
#endif
#if LAN925X_CLI_MAINTENANCE
lan925x::examples::Range reservedScratch() { return {}; }
#endif
