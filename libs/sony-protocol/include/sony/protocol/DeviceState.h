#pragma once

#include "SemanticTypes.h"
#include <memory>
#include <map>
#include <chrono>
#include <optional>

namespace sony::protocol {

struct FeatureStatus {
    std::string availability{"unknown"};
    int64_t lastSuccessMs{0};
    std::string error;
};
inline int64_t stateTimestamp() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}
struct DeviceState {
    std::map<std::string, FeatureStatus> features;
    BatteryState battery;
    NoiseControlState noiseControl;
    EqualizerState equalizer;

    bool dsee{false};

    std::string firmware;
    std::string codec;
    // Raw code as reported. Only 1 (black) has been seen, on a WH-1000XM5 and a
    // WH-1000XM6, so there is no table of color names yet.
    std::optional<int> colorCode;

    int autoPowerOff{0};
    bool speakToChat{false};
    bool adaptiveVolume{false};
};

using DeviceStateSnapshot = std::shared_ptr<const DeviceState>;

} // namespace sony::protocol
