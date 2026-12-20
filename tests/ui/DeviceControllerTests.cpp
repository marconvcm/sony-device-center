#include <QtTest>
#include "DeviceCenterController.h"
#include "DeviceBackend.h"
#include "sony/core/DeviceService.h"
#include "../support/ReplyTransport.h"
#include <chrono>
#include <condition_variable>
using namespace sony;
using namespace sony::devicecenter;
class SlowService : public core::IDeviceService {
public:
    std::atomic<int> ticks{0};
    void tick() override { ++ticks; std::this_thread::sleep_for(std::chrono::milliseconds(200)); }
    std::vector<core::DiscoveredDevice> discoverDevices() override { return {}; }
    void connect(const transport::DeviceAddress&, std::string_view) override {}
    void disconnect() noexcept override {}
    bool isConnected() const noexcept override { return false; }
    core::SonyDevice* activeDevice() noexcept override { return nullptr; }
    protocol::DeviceStateSnapshot snapshot() const override { return std::make_shared<const protocol::DeviceState>(); }
};
class CancellableService : public SlowService {
public:
    std::atomic<bool> entered{false};
    std::mutex mutex;
    std::condition_variable changed;
    bool cancelled{false};
    void tick() override {
        std::unique_lock lock(mutex);
        entered = true;
        changed.wait_for(lock, std::chrono::seconds(2), [this] { return cancelled; });
    }
    void cancelPending() noexcept override {
        std::lock_guard lock(mutex);
        cancelled = true;
        changed.notify_all();
    }
};
class DeviceControllerTests : public QObject {
    Q_OBJECT
private slots:
    void xm3AudioFeaturesUseModelSpecificNamesAndTimers() {
        auto transport = std::make_shared<ReplyTransport>();
        auto service = std::make_shared<core::DeviceService>(transport);
        service->connect(transport::DeviceAddress("11:22:33:44:55:66"), "WH-1000XM3");
        DeviceCenterController controller(nullptr, service);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 2000);
        QVERIFY(controller.hasDsee());
        QCOMPARE(controller.dseeName(), QString("DSEE HX"));
        QCOMPARE(controller.autoPowerOffOptions(), QStringList({"Off", "5 Minutes", "30 Minutes", "1 Hour", "3 Hours"}));
        QVERIFY(controller.dsee());
        QVERIFY_EXCEPTION_THROWN(service->activeDevice()->setAutoPowerOff(5), sony::SonyException);
    }
    void twsBatteryReadingsAreExposedAndCleared() {
        auto transport = std::make_shared<ReplyTransport>();
        auto service = std::make_shared<core::DeviceService>(transport);
        service->connect(transport::DeviceAddress("11:22:33:44:55:66"), "WF-1000XM4");
        DeviceCenterController controller(nullptr, service);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 2000);
        QCOMPARE(controller.batteryLeft(), 81);
        QCOMPARE(controller.batteryRight(), 79);
        QCOMPARE(controller.batteryCase(), 85);
        controller.disconnectDevice();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 2000);
        QCOMPARE(controller.batteryLeft(), -1);
        QCOMPARE(controller.batteryRight(), -1);
        QCOMPARE(controller.batteryCase(), -1);
    }
    void destructionCancelsPendingBackendWork() {
        auto service = std::make_shared<CancellableService>();
        auto controller = std::make_unique<DeviceCenterController>(nullptr, service);
        QTRY_VERIFY_WITH_TIMEOUT(service->entered.load(), 1500);
        QElapsedTimer elapsed; elapsed.start();
        controller.reset();
        QVERIFY(elapsed.elapsed() < 500);
    }
    void startupCompletesBeforeBluetoothMaintenance() {
        auto service = std::make_shared<SlowService>();
        DeviceBackend backend(service);
        QSignalSpy completed(&backend, &DeviceBackend::completed);
        backend.start();
        QCOMPARE(completed.count(), 1);
        QCOMPARE(service->ticks.load(), 0);
        backend.shutdown();
    }
    void startupDoesNotBlockGui() {
        auto service = std::make_shared<SlowService>();
        QElapsedTimer elapsed; elapsed.start();
        DeviceCenterController controller(nullptr, service);
        QVERIFY(elapsed.elapsed() < 100);
        QVERIFY(controller.busy());
        bool guiTick = false;
        QTimer::singleShot(10, [&] { guiTick = true; });
        QTRY_VERIFY_WITH_TIMEOUT(guiTick, 100);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 2000);
        QCOMPARE(controller.batteryLevel(), -1);
        QCOMPARE(controller.noiseControlMode(), QString("unknown"));
        QCOMPARE(controller.codec(), QString("Unknown"));
    }
    void equalizerCapabilities_data() {
        QTest::addColumn<QString>("model");
        QTest::addColumn<bool>("tenBand");
        QTest::newRow("WH-1000XM6") << QString("WH-1000XM6") << true;
        QTest::newRow("WH-1000XM5") << QString("WH-1000XM5") << false;
    }
    void equalizerCapabilities() {
        QFETCH(QString, model);
        QFETCH(bool, tenBand);
        auto transport = std::make_shared<ReplyTransport>();
        auto service = std::make_shared<core::DeviceService>(transport);
        service->connect(transport::DeviceAddress("11:22:33:44:55:66"), model.toStdString());
        DeviceCenterController controller(nullptr, service);
        QSignalSpy capabilitiesChanged(&controller, &DeviceCenterController::capabilitiesChanged);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 2000);
        QVERIFY(!capabilitiesChanged.isEmpty());
        QVERIFY(controller.hasEqualizer());
        QCOMPARE(controller.tenBandEqualizer(), tenBand);
        QCOMPARE(controller.property("tenBandEqualizer"), QVariant(tenBand));
        QCOMPARE(controller.hasClearBass(), !tenBand);
    }
    void searchingUntilConnectedOrManuallyDisconnected() {
        auto transport = std::make_shared<ReplyTransport>();
        auto discovery = std::make_shared<transport::FakeDeviceDiscovery>();
        auto service = std::make_shared<core::DeviceService>(transport, discovery);
        service->startAutoConnect();
        DeviceCenterController controller(nullptr, service);
        QVERIFY(controller.searching());
        // Nothing paired: the service keeps retrying, so this is still a search.
        QTRY_COMPARE_WITH_TIMEOUT(controller.connectionState(), QString("retrying"), 3000);
        QVERIFY(controller.searching());
        discovery->setDevices({{"WH-1000XM6", transport::DeviceAddress("11:22:33:44:55:66"), true, true}});
        QTRY_VERIFY_WITH_TIMEOUT(controller.isConnected(), 8000);
        QVERIFY(!controller.searching());
        controller.disconnectDevice();
        QTRY_COMPARE_WITH_TIMEOUT(controller.connectionState(), QString("manually_disconnected"), 3000);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 2000);
        QVERIFY(!controller.searching());
    }
    void heroImageFollowsColorCode_data() {
        QTest::addColumn<QString>("model");
        QTest::addColumn<int>("code"); // -1: the headset doesn't answer
        QTest::addColumn<QString>("image");
        QTest::newRow("black XM6") << "WH-1000XM6" << 1 << "wh-1000xm6-black.png";
        QTest::newRow("other XM6 color") << "WH-1000XM6" << 2 << "wh-1000xm6.png";
        QTest::newRow("XM6 without an answer") << "WH-1000XM6" << -1 << "wh-1000xm6.png";
        QTest::newRow("XM5") << "WH-1000XM5" << 1 << "wh-1000xm5.png";
        QTest::newRow("earbuds") << "WF-1000XM6" << 1 << "wf-1000xm6.png";
    }
    void heroImageFollowsColorCode() {
        QFETCH(QString, model); QFETCH(int, code); QFETCH(QString, image);
        auto transport = std::make_shared<ReplyTransport>();
        if (code >= 0) transport->colorReply = {0x05, 0x03, 0x30, static_cast<uint8_t>(code)};
        auto service = std::make_shared<core::DeviceService>(transport);
        service->connect(transport::DeviceAddress("11:22:33:44:55:66"), model.toStdString());
        DeviceCenterController controller(nullptr, service);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 2000);
        QCOMPARE(controller.heroImagePath(), "resources/devices/" + image);
        controller.disconnectDevice();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 2000);
        QCOMPARE(controller.heroImagePath(), "resources/devices/" + image);
    }
    void failedActionPreservesConfirmedValue() {
        auto transport = std::make_shared<ReplyTransport>();
        auto service = std::make_shared<core::DeviceService>(transport);
        service->connect(transport::DeviceAddress("11:22:33:44:55:66"),"WH-1000XM5");
        DeviceCenterController controller(nullptr, service);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),2000);
        QCOMPARE(controller.noiseControlMode(),QString("cancelling"));
        transport->simulateTimeoutOnSend();
        controller.setNoiseControlOff();
        QVERIFY(controller.busy());
        QCOMPARE(controller.noiseControlMode(),QString("cancelling"));
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),3000);
        QVERIFY(!controller.lastError().isEmpty());
        QCOMPARE(controller.noiseControlMode(),QString("cancelling"));
    }
    void notificationsUpdateStateAndBands() {
        auto transport = std::make_shared<ReplyTransport>();
        auto service = std::make_shared<core::DeviceService>(transport);
        service->connect(transport::DeviceAddress("11:22:33:44:55:66"),"WH-1000XM5");
        DeviceCenterController controller(nullptr, service);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),2000);
        QCOMPARE(controller.equalizerBands().size(),5);
        QCOMPARE(controller.equalizerBands()[4].toInt(),5);
        transport->notify({0x69,0x17,1,1,1,0,12});
        QTRY_COMPARE_WITH_TIMEOUT(controller.noiseControlMode(),QString("ambient"),1000);
        QCOMPARE(controller.ambientLevel(),12);
    }
    void ambientWithUnknownLevelUsesFallback() {
        auto transport = std::make_shared<ReplyTransport>();
        auto service = std::make_shared<core::DeviceService>(transport);
        service->connect(transport::DeviceAddress("11:22:33:44:55:66"),"WH-1000XM6");
        DeviceCenterController controller(nullptr, service);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),2000);
        QCOMPARE(controller.ambientLevel(),0);
        auto lastAmbientLevel = [&transport]() -> int {
            int level = -1;
            for (const auto& bytes : transport->sentFrames()) {
                const auto p = protocol::FrameCodec::decode(bytes).payload;
                if (p.size() == 9 && p[0] == 0x68 && p[1] == 0x19) level = p[6];
            }
            return level;
        };
        controller.setAmbient(controller.ambientLevel(), false);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),2000);
        QVERIFY2(controller.lastError().isEmpty(), qPrintable(controller.lastError()));
        QCOMPARE(lastAmbientLevel(),10);
        controller.setAmbient(15, false);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),2000);
        controller.setAmbient(0, true);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),2000);
        QVERIFY2(controller.lastError().isEmpty(), qPrintable(controller.lastError()));
        QCOMPARE(lastAmbientLevel(),15);
    }
    void destructionDrainsWorkerAndCallbacks() {
        auto service = std::make_shared<SlowService>();
        auto controller = std::make_unique<DeviceCenterController>(nullptr,service);
        QTest::qWait(20);
        controller.reset();
        QCoreApplication::processEvents();
    }
};
QTEST_GUILESS_MAIN(DeviceControllerTests)
#include "DeviceControllerTests.moc"
