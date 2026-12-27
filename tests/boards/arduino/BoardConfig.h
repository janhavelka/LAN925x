// Synthetic compiler input only. Never flash.
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
constexpr arduino_cli::Declaration boardConfig{
    {{lan925x::Device::Lan9254, lan925x::SpiPdi::Direct, 0x1234, 0,
      10'000'000, 10'000'000, true}, 12, 11, 13, 10},
    {0x5678, 0, 1, 0}, 64, 53, true};
#else
constexpr arduino_cli::Declaration boardConfig{
    {{lan925x::Device::Lan9253, lan925x::SpiPdi::Compatibility, 0x1234, 0,
      40'000'000, 40'000'000, true}, 12, 11, 13, 10},
    {0x5678, 0, 1, 0}, 64, 41, true};
#endif
