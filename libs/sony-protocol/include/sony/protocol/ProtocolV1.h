#pragma once

#include "IProtocol.h"
#include "SonyProtocolSession.h"

namespace sony::protocol {

// Legacy command set spoken by WH-1000XM3/XM4 and their contemporaries.
//
// Critical: opcode 0x22 is POWER OFF on this generation (it is BATTERY GET on
// V2). Nothing in this class may ever emit it; the battery lives behind
// 0x10/0x11 instead.
class ProtocolV1 : public IProtocol {
public:
    // singleNoiseCancelling selects dualSingle 0x01 (single) instead of
    // 0x02 (dual) for noise cancelling SETs; the WH-XB900N requires it.
    explicit ProtocolV1(SonyProtocolSession& session, bool singleNoiseCancelling = false);
    ~ProtocolV1() override = default;

    [[nodiscard]] ProtocolGeneration generation() const noexcept override {
        return ProtocolGeneration::V1;
    }

    void initDevice() override;

    BatteryState getBattery() override;

    NoiseControlState getNoiseControl() override;
    void setNoiseControl(const NoiseControlState& state) override;

    EqualizerState getEqualizer() override;
    void setEqualizerPreset(int preset) override;
    void setEqualizerCustom(int clearBass, const std::vector<int>& bands) override;

    bool getDsee() override;
    void setDsee(bool enabled) override;

    std::string getFirmwareVersion() override;
    std::string getCodec() override;

    int getAutoPowerOff() override;
    void setAutoPowerOff(int index) override;

    bool getSpeakToChat() override;
    void setSpeakToChat(bool enabled) override;

    bool getAdaptiveVolume() override;
    void setAdaptiveVolume(bool enabled) override;

    // V1-specific surround & positioning commands
    void setVpt(int preset);
    void setSoundPosition(int preset);

private:
    SonyProtocolSession& _session;
    bool _singleNoiseCancelling;
};

} // namespace sony::protocol
