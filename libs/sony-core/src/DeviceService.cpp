#include "sony/core/DeviceService.h"
#include "sony/protocol/DeviceProfileRegistry.h"
#include "sony/transport/Logger.h"
#include <algorithm>

namespace sony::core {

DeviceService::DeviceService(
    std::shared_ptr<transport::ITransport> transport,
    std::shared_ptr<transport::IDeviceDiscovery> discovery, Now now)
    : _transport(std::move(transport)), _discovery(std::move(discovery)), _now(std::move(now)) {}

DeviceService::~DeviceService() {
    disconnect();
}

std::vector<DiscoveredDevice> DeviceService::discoverDevices() {
    if (!_discovery) {
        return {};
    }
    auto rawDevices = _discovery->discover();
    std::vector<DiscoveredDevice> result;
    result.reserve(rawDevices.size());
    for (const auto& dev : rawDevices) {
        auto profile = protocol::DeviceProfileRegistry::getProfileForDevice(dev.name);
        result.push_back(DiscoveredDevice{
            .address = dev.address.str(),
            .name = dev.name,
            .version = profile.protocol,
            .paired = dev.paired, .connected = dev.connected
        });
    }
    std::stable_sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        if (a.connected.value_or(false) != b.connected.value_or(false)) return a.connected.value_or(false);
        return a.address < b.address;
    });
    return result;
}

void DeviceService::connect(const transport::DeviceAddress& address, std::string_view name) {
    std::lock_guard lock(_mutex);
    _target = address.str(); _automatic = true; _retrySeconds = 1;
    try { _connect(address, name); }
    catch (const std::exception& ex) {
        _wasConnected = false;
        if (_device) _device->disconnect();
        _lastError = ex.what(); _connectionState = "retrying";
        _nextAttempt = _now() + std::chrono::seconds(1); throw;
    }
}

void DeviceService::_connect(const transport::DeviceAddress& address, std::string_view name) {
    _selected = address.str(); _connectionState = "connecting";
    if (!_device) {
        // The version passed here is provisional; SonyDevice::connect() resolves
        // it from the device profile. Start from V1 so that a failure to resolve
        // can never leave a legacy device on the V2 command set.
        _device = std::make_unique<SonyDevice>(_transport, SonyProtocolVersion::V1);
    }
    _device->connect(address, name);
    if (!_device->isConnected()) throw SonyException(SonyErrorCode::Disconnected, "Bluetooth link closed during initialization");
    _wasConnected = true; _connectionState = "connected"; _lastError.clear(); _retrySeconds = 1;
    const auto snap = _device->snapshot();
    auto settled = [&snap](const char* name) {
        auto it = snap->features.find(name);
        return it == snap->features.end() || it->second.availability == "valid" || it->second.availability == "unsupported";
    };
    _nextSettings = _now() + (_device->hasUnsettledFeatures()
                                  ? std::chrono::milliseconds(500)
                                  : std::chrono::seconds(15));
    _nextBattery = _now() + std::chrono::seconds(settled("battery") ? 30 : 5);
    Logger::info(LogCategory::Device, "Connected to " + std::string(name));
}

void DeviceService::disconnect() noexcept {
    std::lock_guard lock(_mutex);
    _automatic = false; _wasConnected = false; _connectionState = "manually_disconnected";
    if (_device) {
        _device->disconnect();
    }
}

void DeviceService::cancelPending() noexcept {
    // Do not acquire the service mutex: tick/connect may hold it while waiting
    // for exactly the native operation being cancelled. Transport is immutable.
    if (_transport) _transport->cancelPending();
}

void DeviceService::deferMaintenance() noexcept {
    try {
        std::lock_guard lock(_mutex);
        if (!isConnected() || !_device || _device->isUnresponsive()) {
            return;
        }
        const auto deferUntil = _now() + std::chrono::seconds(5);
        _nextSettings = std::max(_nextSettings, deferUntil);
        _nextBattery = std::max(_nextBattery, deferUntil);
    } catch (...) {}
}

bool DeviceService::isConnected() const noexcept {
    std::lock_guard lock(_mutex);
    return _device && _device->isConnected();
}

SonyDevice* DeviceService::activeDevice() noexcept {
    std::lock_guard lock(_mutex);
    return _device.get();
}

protocol::DeviceStateSnapshot DeviceService::snapshot() const {
    std::lock_guard lock(_mutex);
    if (_device) {
        return _device->snapshot();
    }
    return std::make_shared<const protocol::DeviceState>();
}

void DeviceService::startAutoConnect(std::string address) {
    std::lock_guard lock(_mutex);
    _target = std::move(address); _automatic = true; _retrySeconds = 1;
    _nextAttempt = _now(); _connectionState = "searching";
}
std::string DeviceService::connectionState() const {
    std::lock_guard lock(_mutex);
    return _connectionState == "connected" && !isConnected() ? "retrying" : _connectionState;
}
std::string DeviceService::selectedAddress() const { std::lock_guard lock(_mutex); return _selected; }
std::string DeviceService::lastError() const { std::lock_guard lock(_mutex); return _lastError; }
bool DeviceService::_recoverIfUnresponsive() {
    if (!_device || !_device->isUnresponsive() || !_automatic) {
        return false;
    }
    bool hadResponse = false;
    const auto snap = _device->snapshot();
    for (const auto& [name, status] : snap->features) {
        if (status.lastSuccessMs > 0) {
            hadResponse = true;
            break;
        }
    }
    _wasConnected = false;
    _device->disconnect();
    _lastError = "Bluetooth connection lost; reconnecting";
    _connectionState = "retrying";
    Logger::warn(LogCategory::Device, "Bluetooth link unresponsive (no ACK); reconnecting");
    if (hadResponse) {
        _retrySeconds = 1;
        _nextAttempt = _now();
    } else {
        _nextAttempt = _now() + std::chrono::seconds(_retrySeconds);
        _retrySeconds = std::min(30u, _retrySeconds * 2);
    }
    return true;
}

void DeviceService::tick() {
    std::lock_guard lock(_mutex);
    if (isConnected()) {
        if (_recoverIfUnresponsive()) {
            return;
        }
        const auto now = _now();
        if (_device->consecutiveNoAckTimeouts() > 0) {
            _nextSettings = std::min(_nextSettings, now + std::chrono::seconds(2));
        }
        if (now >= _nextSettings) {
            // One inquiry per tick keeps maintenance from monopolizing requests.
            _device->refreshSettingsStep();
            if (_recoverIfUnresponsive()) {
                return;
            }
            const auto after = _now();
            const auto interval = (_device->consecutiveNoAckTimeouts() > 0)
                ? std::chrono::milliseconds(2000)
                : (_device->hasUnsettledFeatures()
                       ? std::chrono::milliseconds(500)
                       : std::chrono::milliseconds(15000));
            _nextSettings = after + interval;
        }
        if (_now() >= _nextBattery) {
            _device->refreshBattery();
            if (_recoverIfUnresponsive()) {
                return;
            }
            const auto snap = _device->snapshot();
            auto it = snap->features.find("battery");
            const bool batterySettled = (it == snap->features.end() || it->second.availability == "valid" || it->second.availability == "unsupported");
            _nextBattery = _now() + std::chrono::seconds(batterySettled ? 30 : 5);
        }
        return;
    }
    if (!_automatic) return;
    if (_wasConnected) {
        _wasConnected = false;
        _device->disconnect();
        _lastError = "Bluetooth connection lost; reconnecting";
        _nextAttempt = _now(); _connectionState = "retrying";
        Logger::warn(LogCategory::Device, _lastError);
    }
    if (_now() < _nextAttempt) return;
    try {
        auto candidates = discoverDevices();
        if (!_target.empty()) {
            auto found = std::find_if(candidates.begin(), candidates.end(), [this](const auto& d) { return d.address == _target; });
            DiscoveredDevice selected{.address = _target};
            if (found != candidates.end()) selected = *found;
            candidates = {selected};
        }
        _connectionState = "searching";
        for (const auto& candidate : candidates) {
            try {
                _connect(transport::DeviceAddress(candidate.address), candidate.name);
                if (_device->isUnresponsive()) {
                    throw SonyException(SonyErrorCode::Timeout, "Device did not respond during initialization");
                }
                return;
            } catch (const std::exception& ex) {
                _wasConnected = false;
                _lastError = ex.what();
                if (_device) _device->disconnect();
            }
        }
        if (candidates.empty()) _lastError = "No paired Sony device found";
    } catch (const std::exception& ex) { _lastError = ex.what(); }
    _connectionState = "retrying";
    Logger::warn(LogCategory::Device, _lastError + "; retry in " + std::to_string(_retrySeconds) + "s");
    _nextAttempt = _now() + std::chrono::seconds(_retrySeconds);
    _retrySeconds = std::min(30u, _retrySeconds * 2);
}
} // namespace sony::core
