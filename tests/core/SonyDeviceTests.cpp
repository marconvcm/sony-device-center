#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include "../protocol/ReplyingFakeTransport.h"
#include "sony/core/SonyDevice.h"
#include "sony/protocol/FrameCodec.h"
#include "sony/transport/FakeTransport.h"
#include "sony/transport/SonyError.h"

#include <algorithm>
#include <chrono>
#include <thread>
#include <atomic>
#include <vector>

using namespace sony;
using namespace sony::core;
using namespace sony::protocol;
using namespace sony::transport;

namespace {

class AutoAckFakeTransport : public FakeTransport {
public:
    size_t send(std::span<const std::byte> data) override {
        size_t res = FakeTransport::send(data);
        if (!data.empty()) {
            std::vector<uint8_t> bytes(data.size());
            std::transform(data.begin(), data.end(), bytes.begin(), [](std::byte b) {
                return static_cast<uint8_t>(b);
            });
            try {
                auto frame = FrameCodec::decode(bytes);
                if (frame.type == DataType::DataMdr) {
                    SonyFrame ackFrame{
                        .type = DataType::Ack,
                        .sequence = frame.sequence,
                        .payload = {}
                    };
                    queueIncoming(FrameCodec::encode(ackFrame));

                    // Auto-respond to known inquiry requests
                    if (!frame.payload.empty()) {
                        uint8_t op = frame.payload[0];
                        if (op == 0x00) { // Init query
                            queueIncoming(FrameCodec::encode(SonyFrame{
                                .type = DataType::DataMdr,
                                .sequence = _nextRespSeq(),
                                .payload = {0x01, 0x00}
                            }));
                        } else if (op == 0x22) { // Battery query
                            queueIncoming(FrameCodec::encode(SonyFrame{
                                .type = DataType::DataMdr,
                                .sequence = _nextRespSeq(),
                                .payload = {0x23, 0x00, 85, 0x00}
                            }));
                        } else if (op == 0x66) { // NC query
                            queueIncoming(FrameCodec::encode(SonyFrame{
                                .type = DataType::DataMdr,
                                .sequence = _nextRespSeq(),
                                .payload = {0x67, 0x17, 0x01, 0x01, 0x00, 0x00, 0x00}
                            }));
                        } else if (op == 0x56) { // EQ query
                            queueIncoming(FrameCodec::encode(SonyFrame{
                                .type = DataType::DataMdr,
                                .sequence = _nextRespSeq(),
                                .payload = {0x57, 0x00, 0x00, 0x06, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a}
                            }));
                        } else if (op == 0xe6) { // DSEE query
                            queueIncoming(FrameCodec::encode(SonyFrame{
                                .type = DataType::DataMdr,
                                .sequence = _nextRespSeq(),
                                .payload = {0xe7, 0x01, 0x00}
                            }));
                        }
                    }
                }
            } catch (...) {}
        }
        return res;
    }

private:
    uint8_t _nextRespSeq() {
        return _respSeq++;
    }
    uint8_t _respSeq{0};
};

} // namespace

TEST_CASE("SonyDevice lifecycle and profile identification", "[core][device]") {
    auto transport = std::make_shared<AutoAckFakeTransport>();
    SonyDevice dev(transport, SonyProtocolVersion::V2);

    CHECK_FALSE(dev.isConnected());
    CHECK(dev.protocolVersion() == SonyProtocolVersion::V2);
    CHECK(dev.profile().model == SonyModel::Unknown);

    DeviceAddress addr("11:22:33:44:55:66");
    dev.connect(addr, "WH-1000XM5");

    CHECK(dev.isConnected());
    CHECK(dev.profile().model == SonyModel::WH1000XM5);
    CHECK(dev.capabilities().noiseCancelling);
    CHECK(dev.capabilities().ambientSound);
    CHECK(dev.capabilities().equalizer);
    CHECK(dev.capabilities().dsee);
    CHECK(dev.capabilities().speakToChat);

    dev.disconnect();
    CHECK_FALSE(dev.isConnected());
}

TEST_CASE("SonyDevice control methods and state updates", "[core][device]") {
    auto transport = std::make_shared<AutoAckFakeTransport>();
    SonyDevice dev(transport, SonyProtocolVersion::V2);
    dev.connect(DeviceAddress("11:22:33:44:55:66"), "WH-1000XM5");

    std::atomic<int> stateChangeCount{0};
    std::atomic<int> ncChangeCount{0};
    std::atomic<int> eqChangeCount{0};

    dev.events().onStateChanged([&](const DeviceStateChanged&) {
        stateChangeCount.fetch_add(1);
    });

    dev.events().onNoiseControlChanged([&](const NoiseControlChanged&) {
        ncChangeCount.fetch_add(1);
    });

    dev.events().onEqualizerChanged([&](const EqualizerChanged&) {
        eqChangeCount.fetch_add(1);
    });

    SECTION("ANC control") {
        dev.setAnc(true);
        auto snap1 = dev.snapshot();
        CHECK(snap1->noiseControl.mode == NoiseControlMode::NoiseCancelling);
        CHECK(ncChangeCount.load() >= 1);

        dev.setAnc(false);
        auto snap2 = dev.snapshot();
        CHECK(snap2->noiseControl.mode == NoiseControlMode::Off);
    }

    SECTION("Ambient control") {
        dev.setAmbient(15, false);
        auto snap = dev.snapshot();
        CHECK(snap->noiseControl.mode == NoiseControlMode::Ambient);
        CHECK(snap->noiseControl.ambientLevel == 15);
        CHECK_FALSE(snap->noiseControl.focusOnVoice);
    }

    SECTION("Equalizer preset control") {
        dev.setEqualizerPreset(0x16); // Bass Boost
        auto snap = dev.snapshot();
        CHECK(snap->equalizer.preset == 0x16);
        CHECK(eqChangeCount.load() >= 1);

        for (int preset : {-1, 256, 272}) {
            dev.setEqualizerPreset(preset);
            auto unchanged = dev.snapshot();
            CHECK(unchanged->equalizer.preset == snap->equalizer.preset);
            CHECK(unchanged->equalizer.clearBass == snap->equalizer.clearBass);
            CHECK(unchanged->equalizer.bands == snap->equalizer.bands);
        }
    }

    SECTION("Equalizer custom control") {
        dev.setEqualizerCustom(4, {1, 2, 3, 4, 5});
        auto snap = dev.snapshot();
        CHECK(snap->equalizer.preset == 0xa0);
        CHECK(snap->equalizer.clearBass == 4);
        CHECK(snap->equalizer.bands[0] == 1);
        CHECK(snap->equalizer.bands[4] == 5);
    }

    SECTION("Feature toggles") {
        dev.setDsee(true);
        CHECK(dev.snapshot()->dsee == true);

        dev.setAutoPowerOff(3);
        CHECK(dev.snapshot()->autoPowerOff == 3);

        dev.setSpeakToChat(true);
        CHECK(dev.snapshot()->speakToChat == true);

        dev.setAdaptiveVolume(true);
        CHECK(dev.snapshot()->adaptiveVolume == true);
    }

    dev.disconnect();
}

TEST_CASE("SonyDevice unsolicited notification dispatch", "[core][device]") {
    auto transport = std::make_shared<AutoAckFakeTransport>();
    SonyDevice dev(transport, SonyProtocolVersion::V2);
    dev.connect(DeviceAddress("11:22:33:44:55:66"), "WH-1000XM5");

    std::atomic<int> batteryLevel{-1};
    dev.events().onBatteryChanged([&](const BatteryChanged& evt) {
        if (evt.battery.main.has_value()) {
            batteryLevel.store(*evt.battery.main);
        }
    });

    // Device notification for battery: 0x25, 0x00, level 88, not charging
    SonyFrame batNotif{
        .type = DataType::DataMdr,
        .sequence = 100,
        .payload = {0x25, 0x00, 88, 0x00}
    };
    transport->queueIncoming(FrameCodec::encode(batNotif));

    // Allow background session thread to process notification
    for (int i = 0; i < 50 && batteryLevel.load() != 88; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    CHECK(batteryLevel.load() == 88);
    CHECK(dev.snapshot()->battery.main.value_or(-1) == 88);

    dev.disconnect();
}

TEST_CASE("WH-CH520 validates V2 and confirms settings from device replies", "[core][ch520]") {
    class Ch520Transport : public sony::test::ReplyingFakeTransport {
    public:
        bool v2 = true;
        std::optional<bool> connectedToV2Service() const noexcept override { return v2; }
    };

    auto transport = std::make_shared<Ch520Transport>();
    SonyDevice dev(transport, SonyProtocolVersion::V1);
    const DeviceAddress address("11:22:33:44:55:66");
    const SonyFrame handshake{.type = DataType::DataMdr, .sequence = 1,
                              .payload = {0x01, 0x00, 0x03, 0x00, 0x10, 0x01, 0x00, 0x00}};
    const SonyFrame ackFirst{.type = DataType::Ack, .sequence = 1};
    const SonyFrame ackSecond{.type = DataType::Ack, .sequence = 0};

    SECTION("A V1 RFCOMM service is rejected before sending any bytes") {
        transport->v2 = false;
        CHECK_THROWS_AS(dev.connect(address, "WH-CH520"), SonyException);
        CHECK_FALSE(transport->isConnected());
        CHECK(transport->sentFrames().empty());
    }
    SECTION("An ACK alone cannot establish a Sony session") {
        transport->queueReply({ackFirst});
        CHECK_THROWS_AS(dev.connect(address, "WH-CH520"), SonyException);
        CHECK_FALSE(dev.isConnected());
        REQUIRE(transport->sentFrames().size() == 1);
        CHECK(FrameCodec::decode(transport->sentFrames().front()).payload ==
              std::vector<uint8_t>{0x00, 0x00});
    }
    SECTION("A malformed handshake prevents any battery inquiry") {
        transport->queueReply({ackFirst, {.type = DataType::DataMdr, .sequence = 1,
                                         .payload = {0x01, 0x00}}});
        CHECK_THROWS_AS(dev.connect(address, "WH-CH520"), SonyException);
        CHECK_FALSE(dev.isConnected());
        for (const auto& bytes : transport->sentFrames()) {
            CHECK(FrameCodec::decode(bytes).payload != std::vector<uint8_t>{0x22, 0x00});
        }
    }
    SECTION("A valid V2 handshake enables a battery reading") {
        transport->queueReply({ackFirst, handshake});
        transport->queueReply({ackSecond, {.type = DataType::DataMdr, .sequence = 0,
                                          .payload = {0x23, 0x00, 85, 1}}});
        dev.connect(address, "Sony wh-ch520");
        CHECK(dev.isConnected());
        CHECK(dev.profile().model == SonyModel::WHCH520);
        CHECK(dev.protocolVersion() == SonyProtocolVersion::V2);
        CHECK(dev.state().battery.main == 85);
        CHECK(dev.state().battery.charging);
        CHECK_FALSE(dev.capabilities().noiseCancelling);
        CHECK_FALSE(dev.capabilities().ambientSound);
        CHECK_THROWS_AS(dev.setAnc(true), SonyException);
        CHECK_THROWS_AS(dev.setEqualizerPreset(1), SonyException);
        REQUIRE(transport->sentFrames().size() == 4);
        CHECK(FrameCodec::decode(transport->sentFrames()[2]).payload ==
              std::vector<uint8_t>{0x22, 0x00});
    }
    SECTION("Firmware metadata is optional and leaves battery and connection intact") {
        const int responseLength = GENERATE(0, 5, 6);
        const bool valid = responseLength == 5;
        transport->queueReply({ackFirst, handshake});
        transport->queueReply({ackSecond, {.type = DataType::DataMdr, .sequence = 0,
                                          .payload = {0x23, 0x00, 70, 0}}});
        dev.connect(address, "WH-CH520");
        transport->queueReply({ackFirst, {.type = DataType::DataMdr, .sequence = 1, .payload = {0x13, 0x02, 0x01}}});
        if (responseLength == 0) {
            transport->queueReply({ackSecond});
        } else {
            transport->queueReply({ackSecond, {.type = DataType::DataMdr, .sequence = 0,
                .payload = {0x05, 0x02, static_cast<uint8_t>(responseLength), '1', '.', '0', '.', '6'}}});
        }
        for (int step = 0; step <= 4; ++step) dev.refreshSettingsStep();
        const auto state = dev.state();
        CHECK(dev.isConnected());
        CHECK(state.battery.main == 70);
        CHECK(state.codec == "SBC");
        CHECK(state.firmware == (valid ? "1.0.6" : ""));
        CHECK(state.features.at("firmware").availability == (valid ? "valid" : "unknown"));
        REQUIRE(transport->sentFrames().size() == (responseLength == 0 ? 7 : 8));
        CHECK(FrameCodec::decode(transport->sentFrames()[6]).payload == std::vector<uint8_t>{0x04, 0x02});
    }
    SECTION("The active codec is read from the V2 audio status") {
        const auto codec = GENERATE(0x00, 0x01, 0x02);
        transport->queueReply({ackFirst, handshake});
        transport->queueReply({ackSecond, {.type = DataType::DataMdr, .sequence = 0,
                                          .payload = {0x23, 0x00, 70, 0}}});
        dev.connect(address, "WH-CH520");
        transport->queueReply({ackFirst, {.type = DataType::DataMdr, .sequence = 1,
            .payload = {0x13, 0x02, static_cast<uint8_t>(codec)}}});
        for (int step = 0; step <= 3; ++step) dev.refreshSettingsStep();
        const auto state = dev.state();
        CHECK(dev.isConnected());
        CHECK(state.battery.main == 70);
        CHECK(state.codec == (codec == 1 ? "SBC" : codec == 2 ? "AAC" : ""));
        CHECK(state.features.at("codec").availability == (codec ? "valid" : "unknown"));
        REQUIRE(transport->sentFrames().size() == 6);
        CHECK(FrameCodec::decode(transport->sentFrames()[4]).payload == std::vector<uint8_t>{0x12, 0x02});
    }
    SECTION("Equalizer displays the device readback after writing a preset") {
        const bool accepted = GENERATE(true, false);
        transport->queueReply({ackFirst, handshake});
        transport->queueReply({ackSecond, {.type = DataType::DataMdr, .sequence = 0,
                                          .payload = {0x23, 0x00, 70, 0}}});
        dev.connect(address, "WH-CH520");
        transport->queueReply({ackFirst, {.type = DataType::DataMdr, .sequence = 1,
            .payload = {0x57, 0, 0, 6, 10, 10, 10, 10, 10, 10}}});
        dev.refreshEqualizer();
        transport->queueReply({ackSecond});
        transport->queueReply({ackFirst, {.type = DataType::DataMdr, .sequence = 0,
            .payload = {0x57, 0, static_cast<uint8_t>(accepted ? 0x16 : 0), 6, 10, 10, 10, 10, 10, 10}}});
        if (accepted) CHECK_NOTHROW(dev.setEqualizerPreset(0x16));
        else CHECK_THROWS_AS(dev.setEqualizerPreset(0x16), SonyException);
        CHECK(dev.state().equalizer.preset == (accepted ? 0x16 : 0));
        CHECK(dev.state().battery.main == 70);
        CHECK(FrameCodec::decode(transport->sentFrames()[6]).payload == std::vector<uint8_t>{0x58, 0, 0x16, 0});
    }
    SECTION("Custom equalizer requires a valid five-band layout and verifies Clear Bass") {
        transport->queueReply({ackFirst, handshake});
        transport->queueReply({ackSecond, {.type = DataType::DataMdr, .sequence = 0,
                                          .payload = {0x23, 0x00, 70, 0}}});
        dev.connect(address, "WH-CH520");
        transport->queueReply({ackFirst, {.type = DataType::DataMdr, .sequence = 1,
            .payload = {0x57, 0, 0, 6, 10, 10, 10, 10, 10, 10}}});
        dev.refreshEqualizer();
        CHECK_THROWS_AS(dev.setEqualizerCustom(2, {1, 0}), SonyException);
        transport->queueReply({ackSecond});
        transport->queueReply({ackFirst, {.type = DataType::DataMdr, .sequence = 0,
            .payload = {0x57, 0, 0xa0, 6, 12, 11, 10, 10, 10, 10}}});
        CHECK_NOTHROW(dev.setEqualizerCustom(2, {1, 0, 0, 0, 0}));
        CHECK(dev.state().equalizer.clearBass == 2);
        CHECK(dev.state().equalizer.bands == std::vector<int>{1, 0, 0, 0, 0});
    }
    SECTION("DSEE reports the setting returned by the device after a write") {
        const bool accepted = GENERATE(true, false);
        transport->queueReply({ackFirst, handshake});
        transport->queueReply({ackSecond, {.type = DataType::DataMdr, .sequence = 0,
                                          .payload = {0x23, 0x00, 70, 0}}});
        dev.connect(address, "WH-CH520");
        CHECK_THROWS_AS(dev.setDsee(true), SonyException);
        transport->queueReply({ackFirst, {.type = DataType::DataMdr, .sequence = 1, .payload = {0xe7, 1, 0}}});
        dev.refreshDsee();
        transport->queueReply({ackSecond});
        transport->queueReply({ackFirst, {.type = DataType::DataMdr, .sequence = 0,
            .payload = {0xe7, 1, static_cast<uint8_t>(accepted)}}});
        if (accepted) CHECK_NOTHROW(dev.setDsee(true));
        else CHECK_THROWS_AS(dev.setDsee(true), SonyException);
        CHECK(dev.state().dsee == accepted);
        CHECK(dev.state().battery.main == 70);
        CHECK(FrameCodec::decode(transport->sentFrames()[6]).payload == std::vector<uint8_t>{0xe8, 1, 1});
    }
    SECTION("An out-of-range battery response leaves the value unknown") {
        transport->queueReply({ackFirst, handshake});
        transport->queueReply({ackSecond, {.type = DataType::DataMdr, .sequence = 0,
                                          .payload = {0x23, 0x00, 255, 0}}});
        dev.connect(address, "WH-CH520");
        CHECK(dev.isConnected());
        const auto state = dev.state();
        CHECK_FALSE(state.battery.main.has_value());
        CHECK(state.features.at("battery").availability == "unknown");
        CHECK(state.features.at("battery").error == "Invalid WH-CH520 single-battery response");
        REQUIRE(transport->sentFrames().size() == 4);
    }
}
