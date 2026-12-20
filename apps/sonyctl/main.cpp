#include "sony/core/DeviceService.h"
#include "sony/core/IpcClient.h"
#include "sony/core/IpcProtocol.h"
#include "sony/protocol/FrameCodec.h"
#include "sony/transport/FakeTransport.h"
#include "sony/transport/PlatformTransport.h"
#include "sony/transport/Logger.h"


#include <chrono>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace sony;
using namespace sony::core;
using namespace sony::protocol;
using namespace sony::transport;

namespace {

void printHelp() {
    std::cout << "sonyctl — CLI diagnostic and control tool for Sony audio devices\n\n"
              << "Usage: sonyctl [options] <command> [args...]\n\n"
              << "Commands:\n"
              << "  devices                    List discovered paired Sony devices\n"
              << "  info                       Display connected device information & capabilities\n"
              << "  battery                    Display battery percentage and charging state\n"
              << "  anc on|off                 Enable or disable Active Noise Cancelling\n"
              << "  ambient <1-20>|off         Set Ambient Sound level or turn ambient off\n"
              << "  eq [get]                   Display active Equalizer preset and band levels\n"
              << "  eq preset <name>           Set Equalizer preset (bright, bass-boost, vocal, etc.;\n"
              << "                             WH-1000XM6: heavy, clear, hard, soft, game,\n"
              << "                             manual, custom-1, custom-2)\n"
              << "  eq custom <cb> <b1..b5>    Apply custom Clear Bass (-10..10) and 5 EQ bands\n"
              << "  eq <preset>                Shorthand for eq preset <preset>\n"
              << "  dsee on|off|auto           Toggle DSEE sound enhancement\n"
              << "  apo <0-5>                  Set Auto-Power-Off duration preset index\n"
              << "  status                     Display connection status\n\n"
              << "Options:\n"
              << "  -s, --socket <path>        Custom Unix domain socket path for sonyd\n"
              << "  --direct                   Direct execution bypassing daemon\n"
              << "  -v, --verbose              Enable verbose diagnostic logging\n"
              << "  -h, --help                 Display this help menu\n\n"
              << "Examples:\n"
              << "  sonyctl anc on\n"
              << "  sonyctl ambient 10\n"
              << "  sonyctl eq bass-boost\n"
              << "  sonyctl dsee on\n";
}

} // namespace

int main(int argc, char* argv[]) {
    std::string socketPath = defaultSocketPath();
    bool direct = false;
    bool verbose = false;
    std::vector<std::string> commandTokens;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            printHelp();
            return 0;
        } else if ((arg == "-s" || arg == "--socket") && i + 1 < argc) {
            socketPath = argv[++i];
        } else if (arg == "--direct") {
            direct = true;
        } else if (arg == "-v" || arg == "--verbose") {
            verbose = true;
        } else {
            commandTokens.push_back(std::move(arg));
        }
    }

    if (commandTokens.empty()) {
        printHelp();
        return 0;
    }

    if (verbose) {
        Logger::setLogLevel(LogLevel::Debug);
        Logger::setDeveloperMode(true);
    }

    // Build command line string
    std::ostringstream oss;
    for (size_t i = 0; i < commandTokens.size(); ++i) {
        oss << commandTokens[i];
        if (i + 1 < commandTokens.size()) oss << " ";
    }
    std::string commandLine = oss.str();

    IpcClient daemon(socketPath);
    if (direct && daemon.isDaemonRunning()) {
        std::cerr << "Error: sonyd is running and may own the Bluetooth session. Stop sonyd before using --direct.\n";
        return 1;
    }
    // If direct execution requested or daemon not running, connect via local DeviceService
    if (!direct) {
        IpcClient client(socketPath);
        if (client.isDaemonRunning()) {
            auto resp = client.sendCommand(commandLine);
            if (resp.success) {
                if (!resp.data.empty()) {
                    std::cout << resp.data << "\n";
                } else if (!resp.message.empty()) {
                    std::cout << resp.message << "\n";
                }
                return 0;
            } else {
                std::cerr << "Error: " << resp.message << "\n";
                return 1;
            }
        }
    }

    // Fallback or Direct mode
    if (direct) std::cerr << "Using a direct Bluetooth session (--direct).\n";
    else std::cerr << "Notice: sonyd daemon is not running at " << socketPath << "\n"
              << "Starting direct session...\n";

    std::shared_ptr<ITransport> transport = transport::createPlatformTransport();
    std::shared_ptr<IDeviceDiscovery> discovery = transport::createPlatformDiscovery();
    DeviceService service(transport, discovery);

    auto cmd = IpcProtocol::parseCommand(commandLine);
    if (cmd.type != IpcCommandType::Devices) {
        auto devs = service.discoverDevices();
        if (!devs.empty()) {
            // Retry once: a device busy with another multipoint host can leave
            // the init handshake of the first link unanswered, and a fresh
            // link a moment later is answered (#11). sonyd retries on its own;
            // a one-shot direct session has to do it here.
            for (int attempt = 1; attempt <= 2; ++attempt) {
                try {
                    service.connect(DeviceAddress(devs.front().address), devs.front().name);
                    break;
                } catch (const std::exception& ex) {
                    if (attempt == 2) {
                        std::cerr << "Notice: initial connection to " << devs.front().name << " deferred: " << ex.what() << "\n";
                        break;
                    }
                    std::cerr << "Notice: connection to " << devs.front().name << " failed (" << ex.what() << "); retrying in 1s\n";
                    std::this_thread::sleep_for(std::chrono::seconds(1));
                }
            }
        }
    }

    // Connecting doesn't read codec, firmware or color. sonyd fills them in from
    // its polling loop; a one-shot direct session has to ask before printing.
    if (cmd.type == IpcCommandType::Info) {
        if (auto* device = service.activeDevice(); device && device->isConnected()) {
            device->refreshCodec();
            device->refreshFirmware();
            device->refreshColor();
        }
    }

    auto resp = IpcProtocol::execute(cmd, service);

    if (resp.success) {
        if (!resp.data.empty()) {
            std::cout << resp.data << "\n";
        } else if (!resp.message.empty()) {
            std::cout << resp.message << "\n";
        }
        return 0;
    } else {
        std::cerr << "Error: " << resp.message << "\n";
        return 1;
    }
}
