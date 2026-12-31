// Synthetic host-only campaign. Never flash.
extern const char* campaignSeal;
inline fixture::ChipModel fakeChip{fixture::compat54};
constexpr bringup::Fixture fixtureConfig{
    {{lan925x::Device::Lan9254, lan925x::SpiPdi::Compatibility, 0x1234, 0,
      40'000'000, 41'000'000, true}, 12, 11, 13, 10},
    {0x5678, 0, 1, 0}, 86, 64, {8, false}, {9, true},
    true, false, false, false, false, true, lan925x::IrqPin::OpenDrainLow, 3, 192};
constexpr bringup::Settings campaignSettings{lan925x::PinPackage::Tqfp80, 1, 0, 8, 2000, 1500, 400, 1000};
constexpr bringup::Trial campaignTrials[]{{}, {bringup::Action::Probe}};
