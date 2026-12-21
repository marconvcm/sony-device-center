#include <catch2/catch_test_macros.hpp>
#include "sony/core/DeviceService.h"
#include "sony/core/IpcProtocol.h"
#include "sony/core/JsonProtocol.h"
#include "sony/core/IpcServer.h"
#include "sony/core/IpcClient.h"
#include "../support/PrivateSocket.h"
#include "../support/ReplyTransport.h"
#include <future>
#include <fstream>
#include <condition_variable>
#ifndef _WIN32
#include <sys/socket.h>
#include <sys/un.h>
#include <poll.h>
#include <cstring>
#endif
using namespace sony;
using namespace sony::core;
using namespace sony::transport;
using Json = JsonProtocol::Json;

TEST_CASE("Service cancellation reaches native connect without waiting for the service mutex", "[core][recovery][cancel]") {
    class PendingTransport : public FakeTransport {
    public:
        std::atomic<bool> entered{false};
        std::mutex mutex;
        std::condition_variable changed;
        bool cancelled{false};
        void connect(const DeviceAddress&) override {
            std::unique_lock lock(mutex);
            entered = true;
            changed.wait_for(lock, std::chrono::seconds(2), [this] { return cancelled; });
            throw SonyException(SonyErrorCode::Disconnected, "Cancelled native open");
        }
        void cancelPending() noexcept override {
            std::lock_guard lock(mutex);
            cancelled = true;
            changed.notify_all();
        }
    };
    auto transport = std::make_shared<PendingTransport>();
    DeviceService service(transport);
    auto connection = std::async(std::launch::async, [&] {
        try { service.connect(DeviceAddress("11:22:33:44:55:66"), "WH-1000XM4"); }
        catch (const SonyException&) { return true; }
        return false;
    });
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    while (!transport->entered && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    REQUIRE(transport->entered);
    service.cancelPending();
    CHECK(connection.wait_for(std::chrono::milliseconds(200)) == std::future_status::ready);
    CHECK(connection.get());
}

TEST_CASE("Lifecycle retries with backoff and rediscovers without a restart", "[core][recovery]") {
    auto now = DeviceService::Clock::time_point{};
    auto transport = std::make_shared<ReplyTransport>();
    auto discovery = std::make_shared<FakeDeviceDiscovery>();
    DeviceService service(transport, discovery, [&] { return now; });
    service.startAutoConnect(); service.tick();
    CHECK(service.connectionState() == "retrying");
    discovery->addDevice({"WH-1000XM3", DeviceAddress("11:22:33:44:55:66"), true, true});
    service.tick(); CHECK(transport->attempts.empty());
    now += std::chrono::seconds(1); service.tick();
    REQUIRE(service.isConnected());
    CHECK(transport->attempts.size() == 1);
    transport->simulateDisconnect(); service.tick();
    REQUIRE(service.isConnected());
    CHECK(transport->attempts.size() == 2);
    service.disconnect(); now += std::chrono::hours(1); service.tick();
    CHECK_FALSE(service.isConnected()); CHECK(transport->attempts.size() == 2);
    CHECK(service.connectionState() == "manually_disconnected");
    for (const auto& raw : transport->sentFrames()) {
        const auto frame = protocol::FrameCodec::decode(raw);
        if (!frame.payload.empty()) CHECK(frame.payload[0] != 0x22);
    }
}
TEST_CASE("Lifecycle reconnects a V2 device that leaves the init handshake unanswered", "[core][recovery]") {
    // Issue #11: a WH-1000XM6 that is busy with another multipoint host ACKs
    // the init request but never answers it or anything after it. The link
    // stays up, so without a failed connect the service would report a
    // connected device with no battery for the whole session.
    auto now = DeviceService::Clock::time_point{};
    auto transport = std::make_shared<ReplyTransport>();
    auto discovery = std::make_shared<FakeDeviceDiscovery>();
    discovery->addDevice({"WH-1000XM5", DeviceAddress("11:22:33:44:55:66"), true, true});
    transport->silentConnections = 1;
    DeviceService service(transport, discovery, [&] { return now; });
    service.startAutoConnect("11:22:33:44:55:66");

    service.tick();
    CHECK(transport->attempts.size() == 1);
    CHECK_FALSE(service.isConnected());
    CHECK(service.connectionState() == "retrying");

    now += std::chrono::seconds(1); service.tick();
    REQUIRE(service.isConnected());
    CHECK(transport->attempts.size() == 2);
    REQUIRE(service.snapshot()->battery.main.has_value());
    CHECK(*service.snapshot()->battery.main == 85);
}

TEST_CASE("Codec and firmware can be read without the polling loop", "[core][device]") {
    // Replies captured from a WH-1000XM6 (fw 3.1.5) and a WH-1000XM5 (fw 2.5.1).
    auto transport = std::make_shared<ReplyTransport>();
    auto discovery = std::make_shared<FakeDeviceDiscovery>();
    DeviceService service(transport, discovery);
    const auto info = [&service] {
        return IpcProtocol::execute(IpcProtocol::parseCommand("info"), service).data;
    };
    const auto read = [&service] {
        service.activeDevice()->refreshCodec();
        service.activeDevice()->refreshFirmware();
    };
    const DeviceAddress address("11:22:33:44:55:66");

    SECTION("WH-1000XM6") {
        transport->firmwareReply = {0x05, 0x02, 0x05, 0x33, 0x2e, 0x31, 0x2e, 0x35};
        transport->codecReply = {0x13, 0x02, 0x10};
        service.connect(address, "WH-1000XM6");
        CHECK(info().find("Firmware: Unknown") != std::string::npos);
        read();
        CHECK(info().find("Firmware: 3.1.5\n") != std::string::npos);
        CHECK(info().find("Codec: LDAC\n") != std::string::npos);
    }
    SECTION("WH-1000XM5") {
        transport->firmwareReply = {0x05, 0x02, 0x05, 0x32, 0x2e, 0x35, 0x2e, 0x31};
        transport->codecReply = {0x13, 0x02, 0x10};
        service.connect(address, "WH-1000XM5");
        read();
        CHECK(info().find("Firmware: 2.5.1\n") != std::string::npos);
        CHECK(info().find("Codec: LDAC\n") != std::string::npos);
    }
    SECTION("An unanswered firmware inquiry leaves the rest intact") {
        transport->codecReply = {0x13, 0x02, 0x10};
        service.connect(address, "WH-1000XM6");
        CHECK_NOTHROW(read());
        CHECK(service.isConnected());
        CHECK(info().find("Firmware: Unknown\n") != std::string::npos);
        CHECK(info().find("Codec: LDAC\n") != std::string::npos);
        CHECK(info().find("Battery: 85%\n") != std::string::npos);
    }
    SECTION("A model without these capabilities is not asked") {
        service.connect(address, "Some Unknown Device");
        const auto sent = transport->sentFrames().size();
        read();
        CHECK(transport->sentFrames().size() == sent);
    }
}
TEST_CASE("Color code is read once and retried when unanswered", "[core][device]") {
    auto transport = std::make_shared<ReplyTransport>();
    auto discovery = std::make_shared<FakeDeviceDiscovery>();
    DeviceService service(transport, discovery);
    const DeviceAddress address("11:22:33:44:55:66");
    const auto requests = [&transport] {
        int count = 0;
        for (const auto& raw : transport->sentFrames())
            if (protocol::FrameCodec::decode(raw).payload == std::vector<uint8_t>{0x04, 0x03}) ++count;
        return count;
    };
    const auto info = [&service] {
        return IpcProtocol::execute(IpcProtocol::parseCommand("info"), service).data;
    };

    SECTION("Captured reply (fw 3.1.5)") {
        transport->colorReply = {0x05, 0x03, 0x30, 0x01};
        service.connect(address, "WH-1000XM6");
        CHECK(service.snapshot()->colorCode == 1);
        // Two rounds of the nine polling steps sonyd runs.
        for (int i = 0; i < 18; ++i) service.activeDevice()->refreshSettingsStep();
        CHECK(requests() == 1);
        CHECK(JsonProtocol::snapshot(service)["colorCode"] == 1);
        CHECK(info().find("Color code: 1\n") != std::string::npos);
    }
    SECTION("Captured WH-1000XM5 reply (fw 2.5.1)") {
        transport->colorReply = {0x05, 0x03, 0x30, 0x01};
        service.connect(address, "WH-1000XM5");
        CHECK(requests() == 1);
        CHECK(service.snapshot()->colorCode == 1);
    }
    SECTION("Short reply") {
        transport->colorReply = {0x05, 0x03, 0x30};
        service.connect(address, "WH-1000XM6");
        for (int i = 0; i < 5; ++i) service.activeDevice()->refreshColor();
        CHECK(requests() == 3);
        CHECK_FALSE(service.snapshot()->colorCode.has_value());
        CHECK(info().find("Color code") == std::string::npos);
    }
    SECTION("First request unanswered") {
        service.connect(address, "WH-1000XM6");
        CHECK_FALSE(service.snapshot()->colorCode.has_value());
        transport->colorReply = {0x05, 0x03, 0x30, 0x01};
        for (int i = 0; i < 18; ++i) service.activeDevice()->refreshSettingsStep();
        CHECK(service.snapshot()->colorCode == 1);
        CHECK(requests() == 2);
    }
    SECTION("No reply") {
        service.connect(address, "WH-1000XM6");
        for (int i = 0; i < 5; ++i) service.activeDevice()->refreshColor();
        CHECK(requests() == 3);
        CHECK(service.isConnected());
        CHECK_FALSE(service.snapshot()->colorCode.has_value());
    }
    SECTION("Models without a captured reply are not asked") {
        for (const char* name : {"WH-1000XM4", "Some Unknown Device"}) {
            service.connect(address, name);
            service.activeDevice()->refreshColor();
            CHECK(requests() == 0);
        }
    }
}
TEST_CASE("Lifecycle prefers connected candidates and honors explicit selection", "[core][recovery]") {
    auto transport = std::make_shared<ReplyTransport>();
    auto discovery = std::make_shared<FakeDeviceDiscovery>();
    discovery->setDevices({{"WH-1000XM3",DeviceAddress("11:22:33:44:55:66"),true,false},
        {"WH-1000XM3",DeviceAddress("22:22:33:44:55:66"),true,true}});
    DeviceService service(transport, discovery);
    SECTION("Connected candidate first") {
        service.startAutoConnect(); service.tick();
        CHECK(service.selectedAddress() == "22:22:33:44:55:66");
    }
    SECTION("Failed candidate falls through") {
        transport->failAddress = "22:22:33:44:55:66";
        service.startAutoConnect(); service.tick();
        CHECK(service.selectedAddress() == "11:22:33:44:55:66");
        CHECK(transport->attempts.size() == 2);
    }
    SECTION("Explicit address is the only candidate") {
        service.startAutoConnect("11:22:33:44:55:66"); service.tick();
        CHECK(service.selectedAddress() == "11:22:33:44:55:66");
        CHECK(transport->attempts.size() == 1);
    }
}
TEST_CASE("Lifecycle follows the headset that is connected to the computer", "[core][recovery]") {
    const std::string first = "11:22:33:44:55:66", second = "22:22:33:44:55:66";
    auto now = DeviceService::Clock::time_point{};
    auto transport = std::make_shared<ReplyTransport>();
    auto discovery = std::make_shared<FakeDeviceDiscovery>();
    const auto setConnected = [&](bool firstConnected, bool secondConnected) {
        discovery->setDevices({{"WH-1000XM6",DeviceAddress(first),true,firstConnected},
            {"WH-1000XM5",DeviceAddress(second),true,secondConnected}});
    };
    const auto turnOff = [&](const std::string& address) {
        setConnected(false, false);
        transport->failAddress = address;
        transport->simulateDisconnect();
    };
    const auto run = [&](DeviceService& service, int seconds) {
        for (int i = 0; i < seconds * 2; ++i) { now += std::chrono::milliseconds(500); service.tick(); }
    };
    DeviceService service(transport, discovery, [&] { return now; });

    SECTION("After a headset was chosen by hand") {
        setConnected(true, false);
        service.connect(DeviceAddress(first), "WH-1000XM6");
        REQUIRE(service.isConnected());
        turnOff(first);
        run(service, 60);
        REQUIRE_FALSE(service.isConnected());

        setConnected(false, true);
        run(service, 3);
        REQUIRE(service.isConnected());
        CHECK(service.selectedAddress() == second);
    }
    SECTION("The chosen headset wins when both are connected") {
        setConnected(true, true);
        service.connect(DeviceAddress(second), "WH-1000XM5");
        transport->simulateDisconnect();
        run(service, 1);
        REQUIRE(service.isConnected());
        CHECK(service.selectedAddress() == second);
    }
    SECTION("A newly connected headset does not wait out the retry delay") {
        setConnected(false, false);
        transport->failAddress = first;
        service.startAutoConnect(first);
        run(service, 40); // the next attempt is due at 61.5 s
        REQUIRE_FALSE(service.isConnected());

        transport->failAddress.clear();
        setConnected(true, false);
        run(service, 3);
        CHECK(service.isConnected());
    }
    SECTION("A connected headset that keeps failing is still retried with a delay") {
        setConnected(true, false);
        transport->failAddress = first;
        service.startAutoConnect(first);
        run(service, 60);
        // Attempts at 0.5, 1.5, 3.5, 7.5, 15.5 and 31.5 s.
        CHECK(transport->attempts.size() == 6);
    }
    SECTION("A failing scan does not lengthen the retry delay") {
        class FailingDiscovery : public FakeDeviceDiscovery {
        public:
            bool fail{true};
            std::vector<sony::transport::DiscoveredDevice> discover() override {
                if (fail) throw std::runtime_error("No Bluetooth adapter");
                return FakeDeviceDiscovery::discover();
            }
        };
        auto failing = std::make_shared<FailingDiscovery>();
        failing->setDevices({{"WH-1000XM6",DeviceAddress(first),true,false}});
        DeviceService other(transport, failing, [&] { return now; });
        other.startAutoConnect();
        run(other, 8); // attempts at 0.5, 1.5, 3.5 and 7.5 s; the next one at 15.5 s
        failing->fail = false;
        run(other, 7);
        CHECK_FALSE(other.isConnected());
        run(other, 1);
        CHECK(other.isConnected());
    }
    SECTION("An address given at startup stays the only candidate") {
        setConnected(false, false);
        transport->failAddress = first;
        service.startAutoConnect(first);
        run(service, 5);
        setConnected(false, true);
        run(service, 40);
        CHECK_FALSE(service.isConnected());
        CHECK(service.selectedAddress() == first);
    }
}
TEST_CASE("Retry delay doubles and is capped at thirty seconds", "[core][recovery]") {
    auto now = DeviceService::Clock::time_point{};
    auto transport = std::make_shared<ReplyTransport>();
    transport->failAddress = "11:22:33:44:55:66";
    DeviceService service(transport, {}, [&] { return now; });
    service.startAutoConnect(transport->failAddress); service.tick();
    size_t count = 1;
    for (int delay : {1,2,4,8,16,30,30}) {
        now += std::chrono::milliseconds(delay * 1000 - 1); service.tick();
        CHECK(transport->attempts.size() == count);
        now += std::chrono::milliseconds(1); service.tick();
        CHECK(transport->attempts.size() == ++count);
    }
}
TEST_CASE("Structured snapshots are escaped versioned and truthful", "[core][json]") {
    auto transport = std::make_shared<ReplyTransport>();
    auto discovery = std::make_shared<FakeDeviceDiscovery>();
    discovery->addDevice({"name\n\"|<img> 日本",DeviceAddress("11:22:33:44:55:66")});
    DeviceService service(transport, discovery);
    auto request = Json{{"version",1},{"id","test"},{"method","devices"}};
    auto response = Json::parse(JsonProtocol::executeLine(request.dump(), service));
    CHECK(response["id"] == "test");
    CHECK(response["data"][0]["name"] == "name\n\"|<img> 日本");
    request["version"] = 9;
    CHECK(JsonProtocol::execute(request,service)["error"]["code"] == "VersionMismatch");
    CHECK(Json::parse(JsonProtocol::executeLine("{broken",service))["ok"] == false);
    const auto deep = std::string(40, '[') + "0" + std::string(40, ']');
    CHECK(Json::parse(JsonProtocol::executeLine(deep,service))["error"]["code"] == "InvalidRequest");
    service.connect(DeviceAddress("11:22:33:44:55:66"),"WH-1000XM5");
    const auto snapshot = JsonProtocol::snapshot(service);
    CHECK(snapshot["connected"] == true);
    CHECK(snapshot["equalizer"]["bands"] == Json::array({1,2,3,4,5}));
    CHECK(snapshot["features"]["noiseControl"]["availability"] == "valid");
    CHECK(snapshot["codec"] == "Unknown");
    CHECK(JsonProtocol::execute({{"version",1},{"id",1},{"method","ambient"},{"params",{{"level",21}}}},service)["error"]["code"] == "InvalidRequest");
    service.disconnect();
    CHECK(JsonProtocol::snapshot(service)["features"]["noiseControl"]["availability"] == "stale");
    auto status = IpcProtocol::execute(IpcProtocol::parseCommand("status"),service);
    CHECK_FALSE(status.success); CHECK(status.message == "Device disconnected");
}
TEST_CASE("Notification callbacks may read state from another thread", "[core][events]") {
    auto transport = std::make_shared<ReplyTransport>();
    SonyDevice device(transport); device.connect(DeviceAddress("11:22:33:44:55:66"),"WH-1000XM5");
    std::promise<bool> completed;
    auto result = completed.get_future();
    auto id = device.events().onStateChanged([&](const auto&) {
        auto read = std::async(std::launch::async, [&] { return device.snapshot()->noiseControl.ambientLevel; });
        completed.set_value(read.get() == 12);
    });
    transport->notify({0x69,0x17,1,1,1,0,12});
    REQUIRE(result.wait_for(std::chrono::seconds(2)) == std::future_status::ready);
    CHECK(result.get()); device.events().removeListener(id);
}
#ifndef _WIN32
namespace {
struct ClientFd {
    int fd{-1};
    explicit ClientFd(const std::string& path) {
        fd = ::socket(AF_UNIX,SOCK_STREAM,0);
        sockaddr_un address{}; address.sun_family=AF_UNIX;
        std::strcpy(address.sun_path,path.c_str());
        REQUIRE(::connect(fd,reinterpret_cast<sockaddr*>(&address),sizeof(address)) == 0);
    }
    ~ClientFd() { if (fd >= 0) ::close(fd); }
};
}
TEST_CASE("IPC isolates idle oversized and disappearing clients", "[core][ipc][security]") {
    PrivateSocket socket;
    auto service = std::make_shared<DeviceService>(std::make_shared<FakeTransport>());
    IpcServer server(service,socket.path); server.start();
    IpcClient client(socket.path);
    SECTION("Idle client does not delay other clients") {
        ClientFd idle(socket.path);
        auto result = client.sendCommand("devices",std::chrono::milliseconds(300));
        CHECK(result.success);
    }
    SECTION("Oversized request is disconnected") {
        ClientFd attacker(socket.path);
        std::string bytes(17*1024,'x');
#ifdef MSG_NOSIGNAL
        ::send(attacker.fd,bytes.data(),bytes.size(),MSG_NOSIGNAL);
#else
        ::write(attacker.fd,bytes.data(),bytes.size());
#endif
        pollfd pfd{attacker.fd,POLLIN,0}; REQUIRE(::poll(&pfd,1,2000) > 0);
        char b; CHECK(::read(attacker.fd,&b,1) <= 0);
        CHECK(client.sendCommand("devices").success);
    }
    SECTION("Client disappears before response") {
        { ClientFd vanished(socket.path); ::write(vanished.fd,"devices\n",8); }
        CHECK(client.sendCommand("devices").success);
    }
    SECTION("JSON and legacy clients coexist") {
        auto response = Json::parse(client.request(R"({"version":1,"id":7,"method":"snapshot"})"));
        CHECK(response["ok"] == true); CHECK(response["id"] == 7);
        CHECK(client.sendCommand("devices").success);
    }
    SECTION("Second daemon cannot evict the first") {
        IpcServer second(service,socket.path); CHECK_THROWS(second.start());
        second.stop(); CHECK(client.sendCommand("devices").success);
    }
    struct stat st{}; REQUIRE(::lstat(socket.path.c_str(),&st) == 0);
    CHECK((st.st_mode & 0777) == 0600);
}
TEST_CASE("IPC refuses insecure paths and recovers an owned stale socket", "[core][ipc][security]") {
    PrivateSocket socket;
    auto service = std::make_shared<DeviceService>(std::make_shared<FakeTransport>());
    SECTION("Private parent required") {
        ::chmod(socket.directory.c_str(),0755);
        IpcServer server(service,socket.path); CHECK_THROWS(server.start());
    }
    SECTION("Never replaces a regular file") {
        std::ofstream(socket.path) << "keep";
        IpcServer server(service,socket.path); CHECK_THROWS(server.start());
        CHECK(std::filesystem::file_size(socket.path) == 4);
    }
    SECTION("Never follows a symlink") {
        std::filesystem::create_symlink(socket.directory / "missing",socket.path);
        IpcServer server(service,socket.path); CHECK_THROWS(server.start());
        CHECK(std::filesystem::is_symlink(socket.path));
    }
    SECTION("Stale socket can be reclaimed") {
        int fd = ::socket(AF_UNIX,SOCK_STREAM,0);
        sockaddr_un address{}; address.sun_family=AF_UNIX; std::strcpy(address.sun_path,socket.path.c_str());
        REQUIRE(::bind(fd,reinterpret_cast<sockaddr*>(&address),sizeof(address)) == 0); ::close(fd);
        IpcServer server(service,socket.path); REQUIRE_NOTHROW(server.start());
        CHECK(IpcClient(socket.path).sendCommand("devices").success);
    }
}
#endif
