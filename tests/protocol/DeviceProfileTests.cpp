#include <catch2/catch_test_macros.hpp>
#include "sony/protocol/DeviceProfileRegistry.h"

using namespace sony::protocol;

TEST_CASE("DeviceProfileRegistry: identifies model from advertised device names", "[protocol][profile]")
{
    REQUIRE(DeviceProfileRegistry::identifyModel("WH-1000XM3") == SonyModel::WH1000XM3);
    REQUIRE(DeviceProfileRegistry::identifyModel("Sony WH-1000XM3") == SonyModel::WH1000XM3);

    REQUIRE(DeviceProfileRegistry::identifyModel("WH-1000XM4") == SonyModel::WH1000XM4);
    REQUIRE(DeviceProfileRegistry::identifyModel("WH-1000XM4C") == SonyModel::WH1000XM4);
    REQUIRE(DeviceProfileRegistry::identifyModel("LE_WH-1000XM4") == SonyModel::WH1000XM4);
    REQUIRE(DeviceProfileRegistry::identifyModel("wh-1000xm4") == SonyModel::WH1000XM4);

    REQUIRE(DeviceProfileRegistry::identifyModel("WH-1000XM5") == SonyModel::WH1000XM5);
    REQUIRE(DeviceProfileRegistry::identifyModel("Sony WH-1000XM5") == SonyModel::WH1000XM5);

    REQUIRE(DeviceProfileRegistry::identifyModel("WH-1000XM6") == SonyModel::WH1000XM6);

    REQUIRE(DeviceProfileRegistry::identifyModel("WF-1000XM4") == SonyModel::WF1000XM4);
    REQUIRE(DeviceProfileRegistry::identifyModel("LE_WF-1000XM4") == SonyModel::WF1000XM4);

    REQUIRE(DeviceProfileRegistry::identifyModel("WF-1000XM5") == SonyModel::WF1000XM5);

    REQUIRE(DeviceProfileRegistry::identifyModel("WH-CH720N") == SonyModel::WHCH720N);
    REQUIRE(DeviceProfileRegistry::identifyModel("Sony WH-CH720N") == SonyModel::WHCH720N);

    REQUIRE(DeviceProfileRegistry::identifyModel("ULT WEAR") == SonyModel::ULTWear);
    REQUIRE(DeviceProfileRegistry::identifyModel("WH-ULT900N") == SonyModel::ULTWear);

    REQUIRE(DeviceProfileRegistry::identifyModel("LinkBuds S") == SonyModel::LinkBudsS);
    REQUIRE(DeviceProfileRegistry::identifyModel("WF-LS900N") == SonyModel::LinkBudsS);

    REQUIRE(DeviceProfileRegistry::identifyModel("Bose QC45") == SonyModel::Unknown);
    REQUIRE(DeviceProfileRegistry::identifyModel("") == SonyModel::Unknown);
}

TEST_CASE("DeviceProfileRegistry: provides immediate capabilities for known models", "[protocol][profile]")
{
    SECTION("WH-1000XM3 advertises verified V1 codec readback")
    {
        auto profile = DeviceProfileRegistry::getProfileForDevice("WH-1000XM3");
        REQUIRE(profile.model == SonyModel::WH1000XM3);
        REQUIRE(profile.protocol == SonyProtocolVersion::V1);
        REQUIRE(profile.capabilities.codecInfo);
        REQUIRE_FALSE(profile.capabilities.firmwareInfo);
    }

    SECTION("WH-1000XM4 (V1)")
    {
        auto profile = DeviceProfileRegistry::getProfile(SonyModel::WH1000XM4);
        REQUIRE(profile.has_value());
        REQUIRE(profile->model == SonyModel::WH1000XM4);
        REQUIRE(profile->protocol == SonyProtocolVersion::V1);
        REQUIRE(profile->capabilities.battery == true);
        REQUIRE(profile->capabilities.dualBattery == false);
        REQUIRE(profile->capabilities.noiseCancelling == true);
        REQUIRE(profile->capabilities.ambientSound == true);
        REQUIRE(profile->capabilities.focusOnVoice == true);
        REQUIRE(profile->capabilities.equalizer == true);
        REQUIRE(profile->capabilities.clearBass == true);
        REQUIRE(profile->capabilities.firmwareInfo == true);
        REQUIRE(profile->capabilities.codecInfo == true);
        REQUIRE(profile->capabilities.dsee == false);
        REQUIRE(profile->capabilities.speakToChat == true);
        REQUIRE(profile->capabilities.adaptiveVolume == false);
        REQUIRE(profile->capabilities.wearSensor == true);
        REQUIRE(profile->capabilities.multipoint == true);
    }

    SECTION("WH-1000XM5 (V2)")
    {
        auto profile = DeviceProfileRegistry::getProfile(SonyModel::WH1000XM5);
        REQUIRE(profile.has_value());
        REQUIRE(profile->model == SonyModel::WH1000XM5);
        REQUIRE(profile->protocol == SonyProtocolVersion::V2);
        REQUIRE(profile->capabilities.battery == true);
        REQUIRE(profile->capabilities.dualBattery == false);
        REQUIRE(profile->capabilities.noiseCancelling == true);
        REQUIRE(profile->capabilities.ambientSound == true);
        REQUIRE(profile->capabilities.equalizer == true);
        REQUIRE(profile->capabilities.clearBass == true);
        REQUIRE(profile->capabilities.dsee == true);
        REQUIRE(profile->capabilities.speakToChat == true);
        REQUIRE(profile->capabilities.adaptiveVolume == true);
        REQUIRE(profile->capabilities.autoPowerOff == true);
        // Sound Connect offers the same two values as on the XM6, and the
        // XM5 (fw 2.5.1) ignores a timer value (28 05 01 01 -> 29 05 10 00).
        REQUIRE(profile->capabilities.autoPowerOffChoices == AutoPowerOffChoices::WearOrNever);
        REQUIRE_FALSE(autoPowerOffIndexSupported(profile->capabilities, 2));
        REQUIRE(profile->capabilities.firmwareInfo == true);
        REQUIRE(profile->capabilities.codecInfo == true);
    }

    SECTION("WH-1000XM6 (V2, 10-band equalizer, no Clear Bass)")
    {
        auto profile = DeviceProfileRegistry::getProfile(SonyModel::WH1000XM6);
        REQUIRE(profile.has_value());
        REQUIRE(profile->model == SonyModel::WH1000XM6);
        REQUIRE(profile->protocol == SonyProtocolVersion::V2);
        REQUIRE(profile->capabilities.equalizer == true);
        // No separate Clear Bass slot on the wire in the 10-band layout --
        // see issue #10.
        REQUIRE(profile->capabilities.clearBass == false);
        REQUIRE(profile->capabilities.tenBandEqualizer == true);
        // Sound Connect lists no adaptive volume for the XM6 (fw 3.1.5) and
        // the headset ACKs f6 0a without answering it.
        REQUIRE(profile->capabilities.adaptiveVolume == false);
        // Sound Connect offers only "Off when headphones are removed" (10 00)
        // and "Do not turn off" (11 00) on the XM6 (fw 3.1.5).
        REQUIRE(profile->capabilities.autoPowerOff == true);
        REQUIRE(profile->capabilities.autoPowerOffChoices == AutoPowerOffChoices::WearOrNever);
        REQUIRE(autoPowerOffIndexSupported(profile->capabilities, 0));
        REQUIRE(autoPowerOffIndexSupported(profile->capabilities, 5));
        for (int index : {1, 2, 3, 4})
            REQUIRE_FALSE(autoPowerOffIndexSupported(profile->capabilities, index));
    }

    SECTION("WF-1000XM5 (TWS Earbuds, V2)")
    {
        auto profile = DeviceProfileRegistry::getProfile(SonyModel::WF1000XM5);
        REQUIRE(profile.has_value());
        REQUIRE(profile->model == SonyModel::WF1000XM5);
        REQUIRE(profile->protocol == SonyProtocolVersion::V2);
        REQUIRE(profile->capabilities.battery == true);
        REQUIRE(profile->capabilities.dualBattery == true); // Dual battery for TWS
        REQUIRE(profile->capabilities.wearSensor == true);
        REQUIRE(profile->capabilities.adaptiveVolume == true);
        // Models not checked on hardware keep the six timer choices.
        REQUIRE(profile->capabilities.autoPowerOffChoices == AutoPowerOffChoices::Timer);
        for (int index = 0; index < 6; ++index)
            REQUIRE(autoPowerOffIndexSupported(profile->capabilities, index) == profile->capabilities.autoPowerOff);
    }
}

TEST_CASE("DeviceProfileRegistry: handles unknown devices with fallback profile", "[protocol][profile]")
{
    auto profile = DeviceProfileRegistry::getProfileForDevice("Unknown Headset 9000");
    REQUIRE(profile.model == SonyModel::Unknown);
    REQUIRE_FALSE(DeviceProfileRegistry::isKnownDevice(profile.model));
    // Capabilities are all false for unknown devices so dynamic probing is allowed
    REQUIRE_FALSE(profile.capabilities.equalizer);
    REQUIRE_FALSE(profile.capabilities.dsee);
}

TEST_CASE("DeviceProfileRegistry: string conversions", "[protocol][profile]")
{
    REQUIRE(to_string(SonyModel::WH1000XM4) == "WH-1000XM4");
    REQUIRE(to_string(SonyModel::WH1000XM5) == "WH-1000XM5");
    REQUIRE(to_string(SonyModel::WHCH720N) == "WH-CH720N");
    REQUIRE(to_string(SonyModel::Unknown) == "Unknown");

    REQUIRE(to_string(SonyProtocolVersion::V1) == "V1");
    REQUIRE(to_string(SonyProtocolVersion::V2) == "V2");
}

// ---------------------------------------------------------------------------
// Equalizer preset table
//
// The desktop controller used to carry its own copy of this mapping, off by one
// with bass and treble swapped. These pin the values against the
// reverse-engineered reference in Client/Constants.h so a second copy cannot
// drift again.
#include "sony/protocol/EqualizerPresets.h"

TEST_CASE("Equalizer preset codes match the protocol reference", "[protocol][eq]") {
    CHECK(static_cast<int>(EqualizerPreset::Off)         == 0x00);
    CHECK(static_cast<int>(EqualizerPreset::Bright)      == 0x10);
    CHECK(static_cast<int>(EqualizerPreset::Excited)     == 0x11);
    CHECK(static_cast<int>(EqualizerPreset::Mellow)      == 0x12);
    CHECK(static_cast<int>(EqualizerPreset::Relaxed)     == 0x13);
    CHECK(static_cast<int>(EqualizerPreset::Vocal)       == 0x14);
    CHECK(static_cast<int>(EqualizerPreset::TrebleBoost) == 0x15);
    CHECK(static_cast<int>(EqualizerPreset::BassBoost)   == 0x16);
    CHECK(static_cast<int>(EqualizerPreset::Speech)      == 0x17);
    CHECK(static_cast<int>(EqualizerPreset::Manual)      == 0xa0);
}

TEST_CASE("Equalizer preset names round-trip", "[protocol][eq]") {
    for (const auto& info : equalizerPresets()) {
        const int code = static_cast<int>(info.preset);
        CHECK(equalizerPresetFromName(info.id) == code);
        CHECK(equalizerPresetFromName(info.displayName) == code);
        CHECK(equalizerPresetId(code) == info.id);
        CHECK(equalizerPresetName(code) == std::string(info.displayName));
    }
}

TEST_CASE("Equalizer preset lookup is case-insensitive and accepts aliases", "[protocol][eq]") {
    CHECK(equalizerPresetFromName("BASS-BOOST") == 0x16);
    CHECK(equalizerPresetFromName("bass") == 0x16);
    CHECK(equalizerPresetFromName("treble") == 0x15);
    CHECK(equalizerPresetFromName("Bass Boost") == 0x16);
    CHECK(equalizerPresetFromName("nonsense") == -1);
}

TEST_CASE("DeviceProfileRegistry scopes noise layouts to verified models", "[protocol][profile]") {
    CHECK(DeviceProfileRegistry::getProfileForDevice("WF-1000XM4").capabilities.noiseControlLayout == NoiseControlLayout::Wf1000Xm4);
    CHECK(DeviceProfileRegistry::getProfileForDevice("WH-1000XM6").capabilities.noiseControlLayout == NoiseControlLayout::Wh1000Xm6);
    for (auto name : {"WH-1000XM4", "WH-1000XM5", "WF-1000XM5", "Unknown"})
        CHECK(DeviceProfileRegistry::getProfileForDevice(name).capabilities.noiseControlLayout == NoiseControlLayout::Standard);
}
