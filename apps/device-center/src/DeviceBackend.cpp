#include "DeviceBackend.h"
#include "sony/core/DeviceService.h"
#include "sony/transport/PlatformTransport.h"
#include <QMetaObject>
#include <optional>

#ifdef _WIN32
#include <windows.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <cfgmgr32.h>
#include <vector>
#include <cwchar>
#include <functiondiscoverykeys_devpkey.h>
#include <QRegularExpression>
#endif

namespace sony::devicecenter {
namespace {

#ifdef _WIN32
bool isWhCh520(const nlohmann::json& snapshot) {
    if (!snapshot.value("connected", false)) return false;
    const auto name = QString::fromStdString(snapshot.value("name", std::string{}));
    return name.compare("WH-CH520", Qt::CaseInsensitive) == 0 ||
           name.compare("Sony WH-CH520", Qt::CaseInsensitive) == 0;
}

template<class T>
struct ReleaseCom {
    void operator()(T* value) const noexcept { if (value) value->Release(); }
};
template<class T>
using ComPtr = std::unique_ptr<T, ReleaseCom<T>>;

struct ComScope {
    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~ComScope() { if (SUCCEEDED(result)) CoUninitialize(); }
};

// DEVPKEY_Device_ContainerId identifies the physical device shared by
// the Bluetooth devnode and its Windows audio endpoint.
constexpr DEVPROPKEY containerKey{{0x8c7ed206, 0x3f8a, 0x4827,
                                   {0xb3, 0xab, 0xae, 0x9e, 0x1f, 0xae, 0xfc, 0x6c}}, 2};

std::optional<GUID> deviceContainer(std::wstring instanceId) {
    DEVINST node{};
    if (CM_Locate_DevNodeW(&node, instanceId.data(), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS)
        return std::nullopt;
    GUID container{};
    DEVPROPTYPE type{};
    ULONG size = sizeof(container);
    if (CM_Get_DevNode_PropertyW(node, &containerKey, &type, reinterpret_cast<PBYTE>(&container),
                                 &size, 0) != CR_SUCCESS ||
        type != DEVPROP_TYPE_GUID || size != sizeof(container) || IsEqualGUID(container, GUID_NULL)) {
        return std::nullopt;
    }
    return container;
}

std::optional<GUID> bluetoothContainer(QString address) {
    address.remove(':').remove('-');
    static const QRegularExpression mac("^[0-9a-fA-F]{12}$");
    if (!mac.match(address).hasMatch()) return std::nullopt;
    const QString prefix = QStringLiteral("BTHENUM\\DEV_") + address + '\\';
    constexpr ULONG flags = CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT;
    ULONG length = 0;
    if (CM_Get_Device_ID_List_SizeW(&length, L"BTHENUM", flags) != CR_SUCCESS || length == 0)
        return std::nullopt;
    std::vector<wchar_t> instances(length);
    if (CM_Get_Device_ID_ListW(L"BTHENUM", instances.data(), length, flags) != CR_SUCCESS)
        return std::nullopt;
    std::optional<GUID> matched;
    for (const wchar_t* instance = instances.data(); *instance; instance += std::wcslen(instance) + 1) {
        if (!QString::fromWCharArray(instance).startsWith(prefix, Qt::CaseInsensitive)) continue;
        const auto container = deviceContainer(instance);
        if (!container || (matched && !IsEqualGUID(*matched, *container))) return std::nullopt;
        matched = container;
    }
    return matched;
}

struct MicrophoneState {
    QString endpointId;
    bool muted;
};

std::optional<MicrophoneState> microphoneState(const QString& address, const QString& expectedId = {},
                                              std::optional<bool> requestedMute = std::nullopt) {
    const auto container = bluetoothContainer(address);
    if (!container) return std::nullopt;
    const ComScope com;
    if (FAILED(com.result) && com.result != RPC_E_CHANGED_MODE) return std::nullopt;

    IMMDeviceEnumerator* rawEnumerator = nullptr;
    const auto result = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                         IID_PPV_ARGS(&rawEnumerator));
    const ComPtr<IMMDeviceEnumerator> enumerator(rawEnumerator);
    if (FAILED(result) || !enumerator) return std::nullopt;

    IMMDeviceCollection* rawDevices = nullptr;
    const auto enumeration = enumerator->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &rawDevices);
    const ComPtr<IMMDeviceCollection> devices(rawDevices);
    if (FAILED(enumeration) || !devices) return std::nullopt;

    // Only active capture endpoints with the exact model token are candidates.
    // Refuse ambiguous results, even if one is the Windows default microphone.
    static const QRegularExpression model(R"((?<![A-Z0-9])WH-CH520(?![A-Z0-9]))",
                                          QRegularExpression::CaseInsensitiveOption);
    UINT count = 0;
    if (FAILED(devices->GetCount(&count))) return std::nullopt;
    ComPtr<IMMDevice> headset;
    QString headsetId;
    for (UINT i = 0; i < count; ++i) {
        IMMDevice* rawDevice = nullptr;
        if (FAILED(devices->Item(i, &rawDevice))) return std::nullopt;
        ComPtr<IMMDevice> device(rawDevice);
        IPropertyStore* rawProperties = nullptr;
        const auto opened = device->OpenPropertyStore(STGM_READ, &rawProperties);
        const ComPtr<IPropertyStore> properties(rawProperties);
        if (FAILED(opened) || !properties) return std::nullopt;
        PROPVARIANT name{};
        const auto read = properties->GetValue(PKEY_Device_FriendlyName, &name);
        const bool matches = SUCCEEDED(read) && name.vt == VT_LPWSTR && name.pwszVal &&
                             model.match(QString::fromWCharArray(name.pwszVal)).hasMatch();
        PropVariantClear(&name);
        if (FAILED(read)) return std::nullopt;
        if (!matches) continue;
        LPWSTR rawId = nullptr;
        const auto identified = device->GetId(&rawId);
        const QString id = rawId ? QString::fromWCharArray(rawId) : QString{};
        CoTaskMemFree(rawId);
        if (FAILED(identified) || id.isEmpty()) return std::nullopt;
        const auto endpointContainer = deviceContainer((QStringLiteral("SWD\\MMDEVAPI\\") + id).toStdWString());
        if (!endpointContainer || !IsEqualGUID(*container, *endpointContainer)) continue;
        if (headset) return std::nullopt;
        headsetId = id;
        headset = std::move(device);
    }
    if (!headset || (requestedMute && headsetId != expectedId)) return std::nullopt;

    IAudioEndpointVolume* rawVolume = nullptr;
    const auto activated = headset->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER,
                                             nullptr, reinterpret_cast<void**>(&rawVolume));
    const ComPtr<IAudioEndpointVolume> volume(rawVolume);
    if (FAILED(activated) || !volume) return std::nullopt;
    if (requestedMute && FAILED(volume->SetMute(*requestedMute, nullptr))) return std::nullopt;
    BOOL muted = FALSE;
    if (FAILED(volume->GetMute(&muted))) return std::nullopt;
    return MicrophoneState{headsetId, muted != FALSE};
}
#endif

} // namespace

DeviceBackend::DeviceBackend(std::shared_ptr<core::IDeviceService> service) : _service(std::move(service)) {}
DeviceBackend::~DeviceBackend() { shutdown(); }
void DeviceBackend::cancelPending() noexcept {
    std::shared_ptr<core::IDeviceService> service;
    { std::lock_guard lock(_serviceMutex); service = _service; }
    if (service) service->cancelPending();
}
void DeviceBackend::requestStop() noexcept {
    _stopRequested = true;
    cancelPending();
}
void DeviceBackend::shutdown() {
    _stopped = true;
    if (_timer) _timer->stop();
    if (_subscribed) { _subscribed->events().removeListener(_subscription); _subscribed = nullptr; }
    // Join the reader before QObject destruction; any callback already in flight
    // can still safely post to this context and will then be discarded by Qt.
    if (_service) _service->disconnect();
}
void DeviceBackend::start() {
    try {
        if (!_service) {
            _usingIpc = _ipc.isDaemonRunning();
            if (!_usingIpc) {
                {
                    std::lock_guard lock(_serviceMutex);
                    _service = std::make_shared<core::DeviceService>(transport::createPlatformTransport(), transport::createPlatformDiscovery());
                }
                _service->startAutoConnect();
            }
        }
        publish();
        discover();
        _timer = new QTimer(this);
        _timer->setInterval(_usingIpc ? 1000 : 500);
        connect(_timer, &QTimer::timeout, this, &DeviceBackend::poll);
        _timer->start();
        // Publish startup before timer-driven connection attempts begin.
    } catch (const std::exception& ex) { emit error(QString::fromUtf8(ex.what()), _generation); }
    emit completed(_generation);
}
DeviceBackend::Json DeviceBackend::request(const std::string& method, const Json& params) {
    if (_incompatible) throw std::runtime_error("Update sonyd and Sony Device Center to matching versions");
    Json req{{"version",core::JsonProtocol::Version},{"id",++_requestId},{"method",method},{"params",params}};
    Json response;
    if (_usingIpc) {
        try { response = Json::parse(_ipc.request(req.dump())); }
        catch (const Json::exception&) { _incompatible = true; throw std::runtime_error("Daemon does not support structured IPC; update sonyd"); }
    } else response = core::JsonProtocol::execute(req, *_service);
    if (response.value("version",0) != core::JsonProtocol::Version || response.value("id",Json{}) != req["id"])
        throw std::runtime_error("Incompatible or mismatched daemon response; update sonyd");
    if (!response.value("ok",false)) {
        const auto e = response.value("error",Json::object());
        if (e.value("code",std::string{}) == "VersionMismatch") _incompatible = true;
        throw std::runtime_error(e.value("message",std::string("Device command failed")));
    }
    return response.at("data");
}
void DeviceBackend::publish() { publishSnapshot(request("snapshot")); }

void DeviceBackend::publishSnapshot(Json data) {
#ifdef _WIN32
    if (isWhCh520(data)) {
        const auto address = QString::fromStdString(data.value("address", std::string{}));
        if (const auto state = microphoneState(address)) {
            data["microphoneEndpoint"] = state->endpointId.toStdString();
            data["microphoneMuted"] = state->muted;
        }
    }
#endif
    emit snapshotReady(QByteArray::fromStdString(data.dump()), _generation);
}
void DeviceBackend::subscribe() {
    if (!_service) return;
    auto* device = _service->activeDevice();
    if (device == _subscribed) return;
    if (_subscribed) _subscribed->events().removeListener(_subscription);
    _subscribed = device;
    if (device) _subscription = device->events().onStateChanged([this](const auto&) {
        if (_notificationPending.exchange(true)) return;
        QMetaObject::invokeMethod(this, [this] {
            _notificationPending = false;
            if (!_stopped) { try { publish(); } catch (...) {} }
        }, Qt::QueuedConnection);
    });
}
void DeviceBackend::poll() {
    if (_stopped || _incompatible || _stopRequested) return;
    try {
        if (_service) { _service->tick(); subscribe(); }
        publish();
    } catch (const std::exception& ex) {
        emit error(QString::fromUtf8(ex.what()), _generation);
        // In IPC mode a dead daemon must not leave the GUI displaying live data.
        emit snapshotReady(QByteArray("{\"connected\":false,\"connectionState\":\"disconnected\"}"), _generation);
    }
}
void DeviceBackend::command(QByteArray bytes, quint64 generation) {
    _generation = generation;
    if (_stopped || _stopRequested) return;
    try {
        const auto cmd = Json::parse(bytes.toStdString());
        const auto method = cmd.at("method").get<std::string>();
        const auto params = cmd.value("params", Json::object());
#ifdef _WIN32
        if (method == "microphoneMute") {
            const auto data = request("snapshot");
            const bool mute = params.at("muted").get<bool>();
            const auto address = QString::fromStdString(data.value("address", std::string{}));
            const auto expectedId = QString::fromStdString(params.value("endpoint", std::string{}));
            if (!isWhCh520(data) || expectedId.isEmpty() ||
                address.toStdString() != params.value("address", std::string{}))
                throw std::runtime_error("WH-CH520 microphone is unavailable");
            const auto state = microphoneState(address, expectedId, mute);
            publish();
            if (!state || state->muted != mute)
                throw std::runtime_error("Windows did not confirm the WH-CH520 microphone mute change");
        } else
#endif
        {
            auto data = request(method, params);
            subscribe();
            publishSnapshot(std::move(data));
        }
    } catch (const std::exception& ex) { emit error(QString::fromUtf8(ex.what()), _generation); }
    emit completed(_generation);
}
void DeviceBackend::discover() {
    try { emit devicesReady(QByteArray::fromStdString(request("devices").dump())); }
    catch (const std::exception& ex) { emit error(QString::fromUtf8(ex.what()), _generation); }
}
}
