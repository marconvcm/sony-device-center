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

    REQUIRE(DeviceProfileRegistry::identifyModel("WH-XB900N") == SonyModel::WHXB900N);
    REQUIRE(DeviceProfileRegistry::identifyModel("Sony WH-XB900N") == SonyModel::WHXB900N);
    REQUIRE(DeviceProfileRegistry::identifyModel("LE_WH-XB900N") == SonyModel::WHXB900N);
    REQUIRE(DeviceProfileRegistry::identifyModel("wh-xb900n") == SonyModel::WHXB900N);
    REQUIRE(DeviceProfileRegistry::identifyModel("WHXB900N") == SonyModel::WHXB900N);
    // The V2 XB910N must not be matched by a loose XB9 prefix.
    REQUIRE(DeviceProfileRegistry::identifyModel("WH-XB910N") == SonyModel::Unknown);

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
        REQUIRE(profile.capabilities.firmwareInfo);
    }

    SECTION("WH-1000XM3 advertises verified five-band EQ and Clear Bass")
    {
        const auto profile = DeviceProfileRegistry::getProfileForDevice("WH-1000XM3");
        REQUIRE(profile.capabilities.equalizer);
        REQUIRE(profile.capabilities.clearBass);
        REQUIRE_FALSE(profile.capabilities.tenBandEqualizer);
    }

    SECTION("WH-1000XM3 advertises verified DSEE HX, idle timers and firmware")
    {
        const auto profile = DeviceProfileRegistry::getProfileForDevice("WH-1000XM3");
        REQUIRE(profile.capabilities.dsee);
        REQUIRE(profile.capabilities.autoPowerOff);
        REQUIRE(profile.capabilities.firmwareInfo);
        REQUIRE_FALSE(profile.capabilities.wearSensor);
        REQUIRE_FALSE(profile.capabilities.speakToChat);
        REQUIRE_FALSE(profile.capabilities.adaptiveVolume);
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

    SECTION("WH-XB900N (V1)")
    {
        auto profile = DeviceProfileRegistry::getProfile(SonyModel::WHXB900N);
        REQUIRE(profile.has_value());
        REQUIRE(profile->model == SonyModel::WHXB900N);
        REQUIRE(profile->protocol == SonyProtocolVersion::V1);
        REQUIRE(profile->capabilities.battery == true);
        REQUIRE(profile->capabilities.dualBattery == false);
        REQUIRE(profile->capabilities.noiseCancelling == true);
        REQUIRE(profile->capabilities.ambientSound == true);
        REQUIRE(profile->capabilities.focusOnVoice == true);
        REQUIRE(profile->capabilities.equalizer == true);
        REQUIRE(profile->capabilities.clearBass == true);
        REQUIRE(profile->capabilities.tenBandEqualizer == false);
        REQUIRE(profile->capabilities.dsee == true);
        REQUIRE(profile->capabilities.speakToChat == false);
        REQUIRE(profile->capabilities.adaptiveVolume == false);
        REQUIRE(profile->capabilities.autoPowerOff == true);
        REQUIRE(profile->capabilities.firmwareInfo == true);
        REQUIRE(profile->capabilities.codecInfo == true);
        REQUIRE(profile->capabilities.wearSensor == false);
        REQUIRE(profile->capabilities.multipoint == true);
        // No wearing sensor, so the wear index (5) is not offered; idle
        // timers (0-4) follow the V1 table.
        REQUIRE(autoPowerOffIndexSupported(profile->capabilities, 0));
        REQUIRE(autoPowerOffIndexSupported(profile->capabilities, 4));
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
    REQUIRE(to_string(SonyModel::WHXB900N) == "WH-XB900N");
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

TEST_CASE("WH-1000XM6 equalizer presets carry the Sound Connect names", "[protocol][eq]") {
    // IDs from the XM6's capability reply (fw 3.1.5):
    //   51 04 0a 0d 09 00 00 30 00 31 00 32 00 33 00 20 00 a0 00 a1 00 a2 00
    // Names as Sound Connect shows them; each was selected in Sound Connect and
    // matched to its 58 04 <id> 00 frame in a btsnoop capture.
    const std::vector<std::pair<int, std::string>> xm6{
        {0x00, "Off"}, {0x30, "Heavy"}, {0x31, "Clear"}, {0x32, "Hard"}, {0x33, "Soft"},
        {0x20, "Game"}, {0xa0, "Manual"}, {0xa1, "Custom 1"}, {0xa2, "Custom 2"}};
    for (const auto& [code, name] : xm6) {
        CHECK(equalizerPresetName(code) == name);
        CHECK(equalizerPresetFromName(name) == code);
    }
    CHECK(equalizerPresetFromName("custom-1") == 0xa1);
    CHECK(equalizerPresetFromName("custom-2") == 0xa2);
    CHECK(equalizerPresetFromName("heavy") == 0x30);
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
