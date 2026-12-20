#pragma once

#include "sony/transport/SonyError.h"
#include "SemanticTypes.h"
#include <string>
#include <vector>

namespace sony::protocol {

enum class ProtocolGeneration {
    V1,
    V2
};

class IProtocol {
public:
    virtual ~IProtocol() = default;

    [[nodiscard]] virtual ProtocolGeneration generation() const noexcept = 0;

    virtual void initDevice() = 0;

    virtual BatteryState getBattery() = 0;

    virtual NoiseControlState getNoiseControl() = 0;
    virtual void setNoiseControl(const NoiseControlState& state) = 0;

    virtual EqualizerState getEqualizer() = 0;
    virtual void setEqualizerPreset(int preset) = 0;
    // bands.size() is 5 for legacy devices, 10 for tenBandEqualizer devices
    // (clearBass is ignored by implementations in the latter case).
    virtual void setEqualizerCustom(int clearBass, const std::vector<int>& bands) = 0;

    virtual bool getDsee() = 0;
    virtual void setDsee(bool enabled) = 0;

    virtual std::string getFirmwareVersion() = 0;
    // Sony's code for the color of this headset. V2 only.
    virtual int getColorCode() {
        throw SonyException(SonyErrorCode::Unsupported, "Color is not supported on this protocol");
    }
    virtual std::string getCodec() = 0;

    virtual int getAutoPowerOff() = 0;
    virtual void setAutoPowerOff(int index) = 0;

    virtual bool getSpeakToChat() = 0;
    virtual void setSpeakToChat(bool enabled) = 0;

    virtual bool getAdaptiveVolume() = 0;
    virtual void setAdaptiveVolume(bool enabled) = 0;
};

} // namespace sony::protocol
