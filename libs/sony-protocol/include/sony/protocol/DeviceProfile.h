#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace sony::protocol {

enum class SonyProtocolVersion : signed char
{
    V1 = 0,
    V2 = 1
};

enum class SonyModel
{
    Unknown,

    WH1000XM3,
    WH1000XM4,
    WH1000XM5,
    WH1000XM6,
    WHXB910N,

    WF1000XM4,
    WF1000XM5,
    WF1000XM6,

    WHCH720N,
    ULTWear,
    LinkBudsS
};

enum class NoiseControlLayout : uint8_t { Standard = 0x17, Wf1000Xm4 = 0x15, Wh1000Xm6 = 0x19, WhXb910N = 0x16 };

// Auto power off values a model offers.
enum class AutoPowerOffChoices : uint8_t {
    // All six values of the ProtocolV2 table (off, timers, when removed).
    Timer,
    // Only "when removed" (index 5) and "never" (index 0), as on the
    // WH-1000XM6 (Sound Connect, fw 3.1.5).
    WearOrNever
};

struct DeviceCapabilities
{
    bool battery = false;
    bool dualBattery = false;

    bool noiseCancelling = false;
    bool ambientSound = false;
    bool focusOnVoice = false;

    bool equalizer = false;
    bool clearBass = false;
    // True on devices that speak the newer 10-band equalizer layout (inquired
    // type 0x04, no separate Clear Bass slot) instead of the legacy 5-band +
    // Clear Bass layout (inquired type 0x00/0x01). Verified on the WH-1000XM6
    // via a Sound Connect btsnoop capture -- see issue #10.
    bool tenBandEqualizer = false;
    // Model-specific noise-control GET and SET layouts.
    NoiseControlLayout noiseControlLayout = NoiseControlLayout::Standard;

    bool dsee = false;
    // Most V2 models use 0x01; WH-XB910N confirms 0x00.
    uint8_t dseeInquiredType = 0x01;

    bool speakToChat = false;
    bool adaptiveVolume = false;

    bool autoPowerOff = false;
    // Which auto power off values the device offers. Indices follow the
    // ProtocolV2 code table: 0 = off/never (11 00), 1-4 = timers,
    // 5 = when removed (10 00).
    AutoPowerOffChoices autoPowerOffChoices = AutoPowerOffChoices::Timer;

    bool firmwareInfo = false;
    bool codecInfo = false;

    bool wearSensor = false;

    bool multipoint = false;
};

[[nodiscard]] inline bool autoPowerOffIndexSupported(const DeviceCapabilities& c, int index) noexcept {
    if (!c.autoPowerOff || index < 0 || index > 5) return false;
    return c.autoPowerOffChoices == AutoPowerOffChoices::Timer || index == 0 || index == 5;
}

struct DeviceProfile
{
    SonyModel model{SonyModel::Unknown};
    SonyProtocolVersion protocol{SonyProtocolVersion::V1};
    DeviceCapabilities capabilities{};
};

[[nodiscard]] constexpr std::string_view to_string(SonyModel model) noexcept {
    switch (model) {
        case SonyModel::WH1000XM3: return "WH-1000XM3";
        case SonyModel::WH1000XM4: return "WH-1000XM4";
        case SonyModel::WH1000XM5: return "WH-1000XM5";
        case SonyModel::WH1000XM6: return "WH-1000XM6";
        case SonyModel::WHXB910N: return "WH-XB910N";
        case SonyModel::WF1000XM4: return "WF-1000XM4";
        case SonyModel::WF1000XM5: return "WF-1000XM5";
        case SonyModel::WF1000XM6: return "WF-1000XM6";
        case SonyModel::WHCH720N:  return "WH-CH720N";
        case SonyModel::ULTWear:    return "ULT WEAR";
        case SonyModel::LinkBudsS:  return "LinkBuds S";
        case SonyModel::Unknown:   return "Unknown";
    }
    return "Unknown";
}

[[nodiscard]] constexpr std::string_view to_string(SonyProtocolVersion version) noexcept {
    switch (version) {
        case SonyProtocolVersion::V1: return "V1";
        case SonyProtocolVersion::V2: return "V2";
    }
    return "Unknown";
}

} // namespace sony::protocol
