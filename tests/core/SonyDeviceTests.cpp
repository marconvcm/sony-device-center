#include <catch2/catch_test_macros.hpp>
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

TEST_CASE("SonyDevice preserves valid state across transient timeouts and stops unanswered optional polls", "[core][device]") {
    class Xm6PollFakeTransport : public FakeTransport {
    public:
        bool dropBatteryOnce{false};
        int firmwareQueries{0};
        int adaptiveVolumeQueries{0};
        uint8_t respSeq{0};

        size_t send(std::span<const std::byte> data) override {
            const size_t sent = FakeTransport::send(data);
            std::vector<uint8_t> bytes(data.size());
            for (size_t i = 0; i < data.size(); ++i) bytes[i] = static_cast<uint8_t>(data[i]);
            try {
                auto frame = FrameCodec::decode(bytes);
                if (frame.type != DataType::DataMdr || frame.payload.empty()) return sent;
                queueIncoming(FrameCodec::encode(SonyFrame{
                    .type = DataType::Ack,
                    .sequence = static_cast<uint8_t>(1 - (frame.sequence & 1)),
                    .payload = {}
                }));
                const auto& p = frame.payload;
                std::vector<uint8_t> reply;
                if (p[0] == 0x00) reply = {0x01, 0x00};
                else if (p[0] == 0x22 && p.size() >= 2 && p[1] == 0x00) {
                    if (dropBatteryOnce) dropBatteryOnce = false;
                    else reply = {0x23, 0x00, 85, 0x00};
                } else if (p[0] == 0x66 && p.size() >= 2) {
                    reply = {0x67, p[1], 0x01, 0x01, 0x00, 0x00, 0x0a, 0x00, 0x00};
                } else if (p[0] == 0x56 && p.size() >= 2 && p[1] == 0x04) {
                    reply = {0x57, 0x04, 0xa0, 0x0a, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6};
                } else if (p[0] == 0xe6 && p.size() >= 2 && p[1] == 0x01) {
                    reply = {0xe7, 0x01, 0x01};
                } else if (p[0] == 0x12) {
                    reply = {0x13, 0x02, 0x02};
                } else if (p[0] == 0x04) {
                    ++firmwareQueries;
                    reply = {0x05, 0x02, 0x05, '3', '.', '1', '.', '5'};
                } else if (p[0] == 0xf6 && p.size() >= 2) {
                    if (p[1] == 0x0c) reply = {0xf7, 0x0c, 0x01, 0x01};
                    else if (p[1] == 0x0a) ++adaptiveVolumeQueries; // ACK only, no F7 0A response
                } else if (p[0] == 0x26) {
                    reply = {0x27, 0x05, 0x10, 0x00};
                }
                if (!reply.empty()) {
                    queueIncoming(FrameCodec::encode(SonyFrame{
                        .type = DataType::DataMdr,
                        .sequence = static_cast<uint8_t>(respSeq++ & 1),
                        .payload = std::move(reply)
                    }));
                }
            } catch (...) {}
            return sent;
        }
    };

    auto transport = std::make_shared<Xm6PollFakeTransport>();
    SonyDevice dev(transport, SonyProtocolVersion::V2);
    dev.connect(DeviceAddress("11:22:33:44:55:66"), "WH-1000XM6");
    REQUIRE(dev.snapshot()->features.at("battery").availability == "valid");

    // 1. Single transient Timeout on battery must NOT wipe availability to stale
    transport->dropBatteryOnce = true;
    dev.refreshBattery();
    CHECK(dev.snapshot()->features.at("battery").availability == "valid");

    // 2. Repeated unanswered 0xF6 0x0A polls mark adaptiveVolume unsupported and stop future polling,
    // while static firmware is queried only once across subsequent cycles.
    for (int cycle = 0; cycle < 3; ++cycle) {
        for (int step = 0; step < 8; ++step) {
            dev.refreshSettingsStep();
        }
    }
    CHECK(transport->firmwareQueries == 1);
    CHECK(transport->adaptiveVolumeQueries == 2);
    CHECK(dev.snapshot()->features.at("firmware").availability == "valid");
    CHECK(dev.snapshot()->features.at("adaptiveVolume").availability == "unsupported");
    CHECK_FALSE(dev.hasUnsettledFeatures());

    // 3. Disconnecting still marks previously valid features as stale
    dev.disconnect();
    CHECK(dev.snapshot()->features.at("battery").availability == "stale");
}
