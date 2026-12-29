#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include "sony/core/SonyDevice.h"
#include "sony/core/DeviceService.h"
#include "sony/core/JsonProtocol.h"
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
    uint8_t codec{0x01};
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
                        } else if (op == 0x22 || op == 0x10) { // V2 / V1 battery query
                            queueIncoming(FrameCodec::encode(SonyFrame{
                                .type = DataType::DataMdr,
                                .sequence = _nextRespSeq(),
                                .payload = {static_cast<uint8_t>(op + 1), 0x00, 85, 0x00}
                            }));
                        } else if (op == 0x66) { // NC query
                            queueIncoming(FrameCodec::encode(SonyFrame{
                                .type = DataType::DataMdr,
                                .sequence = _nextRespSeq(),
                                .payload = frame.payload[1] == 0x02
                                    ? std::vector<uint8_t>{0x67, 0x02, 1, 2, 0, 1, 0, 10}
                                    : std::vector<uint8_t>{0x67, 0x17, 1, 1, 0, 0, 0}
                            }));
                        } else if (op == 0x56) { // EQ query
                            queueIncoming(FrameCodec::encode(SonyFrame{
                                .type = DataType::DataMdr,
                                .sequence = _nextRespSeq(),
                                .payload = {0x57, frame.payload[1], 0x00, 0x06, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a}
                            }));
                        } else if (op == 0x18) {
                            queueIncoming(FrameCodec::encode(SonyFrame{
                                .type = DataType::DataMdr,
                                .sequence = _nextRespSeq(),
                                .payload = {0x19, 0x00, codec}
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

TEST_CASE("WH-1000XM3 EQ writes require SBC and leave state unchanged on rejection", "[core][device][regression]") {
    auto transport = std::make_shared<AutoAckFakeTransport>();
    SonyDevice dev(transport);
    dev.connect("11:22:33:44:55:66", "WH-1000XM3");
    const auto before = dev.state().equalizer;

    SECTION("LDAC rejects both preset and custom writes before sending EQ") {
        transport->codec = 0x10;
        const auto start = transport->sentFrames().size();
        const std::string error = "WH-1000XM3 equalizer requires SBC. Select the SBC Bluetooth audio profile and retry.";
        REQUIRE_THROWS_WITH(dev.setEqualizerPreset(0xa0), error);
        REQUIRE_THROWS_WITH(dev.setEqualizerCustom(-1, {-1, 0, 0, 0, 0}), error);
        CHECK(dev.state().equalizer.preset == before.preset);
        CHECK(dev.state().equalizer.clearBass == before.clearBass);
        CHECK(dev.state().equalizer.bands == before.bands);
        const auto frames = transport->sentFrames();
        for (size_t i = start; i < frames.size(); ++i) {
            const auto frame = FrameCodec::decode(frames[i]);
            if (frame.type == DataType::DataMdr && !frame.payload.empty()) CHECK(frame.payload[0] != 0x58);
        }
    }
    SECTION("SBC accepts preset and custom writes") {
        REQUIRE_NOTHROW(dev.setEqualizerPreset(0xa0));
        REQUIRE_NOTHROW(dev.setEqualizerCustom(-1, {-1, 0, 0, 0, 0}));
        CHECK(dev.state().equalizer.preset == 0xa0);
        CHECK(dev.state().equalizer.clearBass == -1);
        CHECK(dev.state().equalizer.bands == std::vector<int>{-1, 0, 0, 0, 0});
    }
}

TEST_CASE("WH-XB900N EQ writes require SBC and leave state unchanged on rejection", "[core][device][regression]") {
    auto transport = std::make_shared<AutoAckFakeTransport>();
    SonyDevice dev(transport);
    dev.connect("11:22:33:44:55:66", "WH-XB900N");
    REQUIRE(dev.profile().model == SonyModel::WHXB900N);
    REQUIRE(dev.protocolVersion() == SonyProtocolVersion::V1);
    const auto before = dev.state().equalizer;

    SECTION("LDAC rejects both preset and custom writes before sending EQ") {
        transport->codec = 0x10;
        const auto start = transport->sentFrames().size();
        const std::string error = "WH-XB900N equalizer requires SBC. Select the SBC Bluetooth audio profile and retry.";
        REQUIRE_THROWS_WITH(dev.setEqualizerPreset(0xa0), error);
        REQUIRE_THROWS_WITH(dev.setEqualizerCustom(-1, {-1, 0, 0, 0, 0}), error);
        CHECK(dev.state().equalizer.preset == before.preset);
        CHECK(dev.state().equalizer.clearBass == before.clearBass);
        CHECK(dev.state().equalizer.bands == before.bands);
        const auto frames = transport->sentFrames();
        for (size_t i = start; i < frames.size(); ++i) {
            const auto frame = FrameCodec::decode(frames[i]);
            if (frame.type == DataType::DataMdr && !frame.payload.empty()) CHECK(frame.payload[0] != 0x58);
        }
    }
    SECTION("SBC accepts preset and custom writes") {
        REQUIRE_NOTHROW(dev.setEqualizerPreset(0xa0));
        REQUIRE_NOTHROW(dev.setEqualizerCustom(-1, {-1, 0, 0, 0, 0}));
        CHECK(dev.state().equalizer.preset == 0xa0);
        CHECK(dev.state().equalizer.clearBass == -1);
        CHECK(dev.state().equalizer.bands == std::vector<int>{-1, 0, 0, 0, 0});
    }
    SECTION("aptX rejects writes (hardware fw 4.5.2: preset ACKed but read back Off)") {
        transport->codec = 0x20; // aptX, as negotiated by Windows
        const auto start = transport->sentFrames().size();
        const std::string error = "WH-XB900N equalizer requires SBC. Select the SBC Bluetooth audio profile and retry.";
        REQUIRE_THROWS_WITH(dev.setEqualizerPreset(0x16), error);
        REQUIRE_THROWS_WITH(dev.setEqualizerCustom(5, {1, 2, 3, 4, 5}), error);
        CHECK(dev.state().equalizer.preset == before.preset);
        const auto frames = transport->sentFrames();
        for (size_t i = start; i < frames.size(); ++i) {
            const auto frame = FrameCodec::decode(frames[i]);
            if (frame.type == DataType::DataMdr && !frame.payload.empty()) CHECK(frame.payload[0] != 0x58);
        }
    }
}

TEST_CASE("WH-XB900N noise cancelling uses single mode on the wire", "[core][device][xb900n]") {
    // The XB900N rejects the XM3/XM4 dual-NC byte (0x02): a SET with it
    // read back as Off on hardware, while its native NC state is single
    // (0x01). SonyDevice must select the single layout for this model.
    auto transport = std::make_shared<AutoAckFakeTransport>();
    SonyDevice dev(transport);
    dev.connect("11:22:33:44:55:66", "WH-XB900N");

    dev.setAnc(true);
    bool sawNcSet = false;
    for (const auto& raw : transport->sentFrames()) {
        const auto frame = FrameCodec::decode(raw);
        if (frame.type == DataType::DataMdr && !frame.payload.empty() && frame.payload[0] == 0x68) {
            REQUIRE(frame.payload == std::vector<uint8_t>{0x68, 0x02, 0x11, 0x01, 0x01, 0x01, 0x00, 0x00});
            sawNcSet = true;
        }
    }
    REQUIRE(sawNcSet);
}

TEST_CASE("WH-XB900N has no wear-sensor auto power off and labels DSEE HX", "[core][device]") {
    auto transport = std::make_shared<AutoAckFakeTransport>();
    DeviceService service(transport);
    service.connect(DeviceAddress("11:22:33:44:55:66"), "WH-XB900N");
    auto* dev = service.activeDevice();
    REQUIRE(dev != nullptr);
    REQUIRE(dev->profile().model == SonyModel::WHXB900N);

    // Index 5 is the wearing-sensor shutdown on V1; the XB900N has no
    // wearing sensor, so only idle timers are offered (as on the XM3).
    REQUIRE_THROWS_WITH(dev->setAutoPowerOff(5),
                        "WH-XB900N has no wearing sensor; select an idle timer instead.");
    REQUIRE_NOTHROW(dev->setAutoPowerOff(3));

    // The XB900N's DSEE is the V1 DSEE HX generation, not DSEE Extreme.
    const auto snapshot = JsonProtocol::snapshot(service);
    CHECK(snapshot["capabilities"]["dseeName"] == "DSEE HX");
    CHECK(snapshot["capabilities"]["speakToChat"] == false);
    CHECK(snapshot["capabilities"]["wearSensor"] == false);
    CHECK(snapshot["protocol"] == "V1");
}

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

    SECTION("ANC keeps the ambient level (#34)") {
        // Sound Connect switches to NC/Off with the headset's ambient level in
        // the frame; the headset ignores it outside Ambient and keeps its own.
        dev.setAmbient(15, false);
        dev.setAnc(true);
        auto snap = dev.snapshot();
        CHECK(snap->noiseControl.mode == NoiseControlMode::NoiseCancelling);
        CHECK(snap->noiseControl.ambientLevel == 15);
        std::vector<uint8_t> lastNc;
        for (const auto& raw : transport->sentFrames()) {
            auto f = FrameCodec::decode(raw);
            if (f.type == DataType::DataMdr && !f.payload.empty() && f.payload[0] == 0x68) lastNc = f.payload;
        }
        REQUIRE(lastNc.size() >= 7);
        CHECK(lastNc[4] == 0x00);   // NC
        CHECK(lastNc[6] == 15);     // level unchanged, not 1
        dev.setAnc(false);
        CHECK(dev.snapshot()->noiseControl.ambientLevel == 15);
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

        dev.setAutoPowerOff(5); // WH-1000XM5 offers when removed (5) and never (0)
        CHECK(dev.snapshot()->autoPowerOff == 5);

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
