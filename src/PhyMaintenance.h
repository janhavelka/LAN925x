#pragma once
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
#include "LAN925x/Controller.h"

namespace lan925x::detail {
enum class PhyStep : std::uint8_t {
    Modes, Control, EnergyMode, IdleTdr, Indication, Speed, Length, Setting,
    VerifySetting, VerifyPair, VerifyControl, PollTdr, VerifyOldControl, VerifyOldPair,
    Link, Hardware, UpdateHardware, VerifyHardware,
    SetPair, SetControl, Trigger, RestoreControl, RestorePair, SetSetting
};

struct PhySequence {
    const PhyStep* steps{};
    unsigned count{};
    constexpr bool writing(unsigned n) const noexcept { return steps[n] >= PhyStep::SetPair; }
};
PhySequence maintenanceSequence(PhyAction action) noexcept;
} // namespace lan925x::detail
#endif
