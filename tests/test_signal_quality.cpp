#include "support/MiiRig.h"

namespace {
using namespace mii_test;

void rawAccess(Part part) {
    Rig rig(part,3);
    rig.m.testWriteRegister = 21; // Synthetic address on this fixture only.
    for (auto phy : {P::A,P::B}) {
        for (auto reg : {13u,14u,20u,21u}) {
            const auto value = reg == 21 ? 0x7200u : 0x400u;
            check(rig.work.startRead(phy,reg,deadline,2,1).detail.code == C::InvalidRequest &&
                  rig.work.startConsume(phy,reg,deadline,2,1).detail.code == C::InvalidRequest,
                  "generic reads cannot use test registers or MMD selection");
            check(rig.work.startWrite(phy,reg,0xFFFF,value,deadline,2,1).detail.code == C::InvalidRequest,
                  "generic writes cannot select MMD or enter test mode");
        }
#if defined(LAN925X_ENABLE_PHY_MMD) && LAN925X_ENABLE_PHY_MMD
        for (unsigned index = 16; index <= 29; ++index)
            check(rig.work.startMmdRead(phy,{MmdDevice::Vendor1,index},deadline,2,1).detail.code ==
                  C::InvalidRequest,"no generic MMD access to signal quality");
#endif
    }
    check(rig.m.log.empty() && !rig.m.bus.sessions && !rig.m.miWrites &&
          !rig.m.extended[2].dcq.step && !rig.m.extended[1].dcq.step,
          "startup and refused access leave both PHYs untouched");
}

#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
void settings() {
    SignalQualitySettings s{};
    check(s.enabledWord() == 0x146E &&
          s.thresholds == std::array<Word,7>{0xA3,0x82,0x67,0x52,0x41,0x34,0x29},"reset settings");
    for (unsigned fields = 0; fields < 8192; ++fields) {
        s.mseFilter = fields % 32;
        s.mseScale = fields / 32 % 4;
        s.peakFilter = fields / 128 % 16;
        s.peakScale = fields / 2048;
        check(s.enabledWord() == 256 * (fields / 32) + 96 + fields % 32,
              "square and enable set, reset clear, independent scales and filters");
    }
    s.thresholds.fill(511);
    check(s.enabledWord() == 0xFF7F,"largest settings");
    auto overflow = [&](Word& field) {
        const auto saved = field;
        for (auto value : {saved+1,0x10000u,0xFFFFFFFFu}) {
            field = value;
            check(!s.enabledWord(),"invalid field refused before narrowing");
        }
        field = saved;
    };
    overflow(s.mseFilter);
    overflow(s.mseScale);
    overflow(s.peakFilter);
    overflow(s.peakScale);
    for (auto& threshold : s.thresholds) overflow(threshold);
}

void reading(SignalQualityReading r, unsigned mse, unsigned index, unsigned peak) {
    const auto status = peak < 64 ? PeakStatus::Valid :
                        peak < 255 ? PeakStatus::Invalid : PeakStatus::NotReady;
    check(r.mse == mse % 512 && r.mseValid == (mse % 1024 < 512) &&
          r.index == index && r.peak == peak && r.peakStatus == status,
          "independent validity, raw data and SQI");
}

void captures() {
    // Each column visits all 16-bit words in a different order.
    for (unsigned raw = 0; raw < 65536; ++raw) {
        const auto mse = static_cast<std::uint16_t>(raw);
        const auto worst = static_cast<std::uint16_t>(65535 - raw);
        const auto indices = static_cast<std::uint16_t>(raw * 17 + 3);
        const auto peaks = static_cast<std::uint16_t>(raw * 257 + 19);
        const SignalQuality sample{0xBCDE,mse,worst,indices,peaks};
        reading(sample.current(),mse,indices / 2u % 8,peaks % 256u);
        reading(sample.worst(),worst,indices / 32u % 8,peaks / 256u);
        check(sample.meanError == 0xBCDE && sample.mseWord == mse && sample.worstMseWord == worst &&
              sample.indexWord == indices && sample.peakWord == peaks,"preserve the complete capture");
    }
    const SignalQuality limits{0,511,0x200,0xF1,0xFF40};
    reading(limits.current(),511,0,64);
    reading(limits.worst(),512,7,255);
}
#endif
} // namespace

int main() {
    for (auto part : mii_test::parts) rawAccess(part);
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    settings();
    captures();
#endif
    return mii_test::failures ? 1 : 0;
}
