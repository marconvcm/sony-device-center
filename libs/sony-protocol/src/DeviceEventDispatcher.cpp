#include "sony/protocol/DeviceEventDispatcher.h"
#include <algorithm>
#include "NoiseControlCodec.h"
#include "ListeningModeCodec.h"

namespace sony::protocol {

DeviceEventDispatcher::SubscriptionId DeviceEventDispatcher::onBatteryChanged(BatteryHandler handler) {
    std::lock_guard lock(_mutex);
    auto id = _nextId++;
    _batteryHandlers[id] = std::move(handler);
    return id;
}

DeviceEventDispatcher::SubscriptionId DeviceEventDispatcher::onNoiseControlChanged(NoiseControlHandler handler) {
    std::lock_guard lock(_mutex);
    auto id = _nextId++;
    _noiseControlHandlers[id] = std::move(handler);
    return id;
}

DeviceEventDispatcher::SubscriptionId DeviceEventDispatcher::onEqualizerChanged(EqualizerHandler handler) {
    std::lock_guard lock(_mutex);
    auto id = _nextId++;
    _equalizerHandlers[id] = std::move(handler);
    return id;
}

DeviceEventDispatcher::SubscriptionId DeviceEventDispatcher::onListeningModeChanged(ListeningModeHandler handler) {
    std::lock_guard lock(_mutex);
    auto id = _nextId++;
    _listeningModeHandlers[id] = std::move(handler);
    return id;
}

DeviceEventDispatcher::SubscriptionId DeviceEventDispatcher::onConnectionChanged(ConnectionHandler handler) {
    std::lock_guard lock(_mutex);
    auto id = _nextId++;
    _connectionHandlers[id] = std::move(handler);
    return id;
}

DeviceEventDispatcher::SubscriptionId DeviceEventDispatcher::onStateChanged(DeviceStateHandler handler) {
    std::lock_guard lock(_mutex);
    auto id = _nextId++;
    _stateHandlers[id] = std::move(handler);
    return id;
}

void DeviceEventDispatcher::removeListener(SubscriptionId id) {
    std::lock_guard lock(_mutex);
    _batteryHandlers.erase(id);
    _noiseControlHandlers.erase(id);
    _equalizerHandlers.erase(id);
    _listeningModeHandlers.erase(id);
    _connectionHandlers.erase(id);
    _stateHandlers.erase(id);
}

void DeviceEventDispatcher::clear() {
    std::lock_guard lock(_mutex);
    _batteryHandlers.clear();
    _noiseControlHandlers.clear();
    _equalizerHandlers.clear();
    _listeningModeHandlers.clear();
    _connectionHandlers.clear();
    _stateHandlers.clear();
}

void DeviceEventDispatcher::dispatch(const BatteryChanged& evt) {
    std::vector<BatteryHandler> handlers;
    {
        std::lock_guard lock(_mutex);
        handlers.reserve(_batteryHandlers.size());
        for (const auto& [id, h] : _batteryHandlers) {
            handlers.push_back(h);
        }
    }
    for (const auto& h : handlers) {
        if (h) h(evt);
    }
}

void DeviceEventDispatcher::dispatch(const NoiseControlChanged& evt) {
    std::vector<NoiseControlHandler> handlers;
    {
        std::lock_guard lock(_mutex);
        handlers.reserve(_noiseControlHandlers.size());
        for (const auto& [id, h] : _noiseControlHandlers) {
            handlers.push_back(h);
        }
    }
    for (const auto& h : handlers) {
        if (h) h(evt);
    }
}

void DeviceEventDispatcher::dispatch(const EqualizerChanged& evt) {
    std::vector<EqualizerHandler> handlers;
    {
        std::lock_guard lock(_mutex);
        handlers.reserve(_equalizerHandlers.size());
        for (const auto& [id, h] : _equalizerHandlers) {
            handlers.push_back(h);
        }
    }
    for (const auto& h : handlers) {
        if (h) h(evt);
    }
}

void DeviceEventDispatcher::dispatch(const ListeningModeChanged& evt) {
    std::vector<ListeningModeHandler> handlers;
    {
        std::lock_guard lock(_mutex);
        handlers.reserve(_listeningModeHandlers.size());
        for (const auto& [id, h] : _listeningModeHandlers) {
            handlers.push_back(h);
        }
    }
    for (const auto& h : handlers) {
        if (h) h(evt);
    }
}

void DeviceEventDispatcher::dispatch(const ConnectionChanged& evt) {
    std::vector<ConnectionHandler> handlers;
    {
        std::lock_guard lock(_mutex);
        handlers.reserve(_connectionHandlers.size());
        for (const auto& [id, h] : _connectionHandlers) {
            handlers.push_back(h);
        }
    }
    for (const auto& h : handlers) {
        if (h) h(evt);
    }
}

void DeviceEventDispatcher::dispatch(const DeviceStateChanged& evt) {
    std::vector<DeviceStateHandler> handlers;
    {
        std::lock_guard lock(_mutex);
        handlers.reserve(_stateHandlers.size());
        for (const auto& [id, h] : _stateHandlers) {
            handlers.push_back(h);
        }
    }
    for (const auto& h : handlers) {
        if (h) h(evt);
    }
}

bool DeviceEventDispatcher::parseNotification(const SonyFrame& frame, DeviceState& inOutState) {
    return parseNotificationPayload(frame.payload, inOutState);
}

bool DeviceEventDispatcher::parseNotificationPayload(const std::vector<uint8_t>& payload, DeviceState& inOutState, bool notify) {
    if (payload.empty()) {
        return false;
    }

    uint8_t opcode = payload[0];

    // Battery notification: 0x25 or 0x23
    if (opcode == 0x25 || opcode == 0x23) {
        if (payload.size() >= 4 && payload[1] == 0x00) {
            inOutState.battery.main = static_cast<int>(payload[2]);
            inOutState.battery.charging = (payload[3] == 1);
            if (notify) dispatch(BatteryChanged{inOutState.battery});
            if (notify) dispatch(DeviceStateChanged{std::make_shared<const DeviceState>(inOutState)});
            return true;
        }
        if (payload.size() >= 6 && payload[1] == 0x09) {
            inOutState.battery.left = static_cast<int>(payload[2]);
            inOutState.battery.right = static_cast<int>(payload[4]);
            inOutState.battery.main = std::min(static_cast<int>(payload[2]), static_cast<int>(payload[4]));
            inOutState.battery.charging = (payload[3] == 1 || payload[5] == 1);
            if (notify) dispatch(BatteryChanged{inOutState.battery});
            if (notify) dispatch(DeviceStateChanged{std::make_shared<const DeviceState>(inOutState)});
            return true;
        }
        if (payload.size() >= 4 && payload[1] == 0x0a) {
            inOutState.battery.caseBattery = static_cast<int>(payload[2]);
            if (notify) dispatch(BatteryChanged{inOutState.battery});
            if (notify) dispatch(DeviceStateChanged{std::make_shared<const DeviceState>(inOutState)});
            return true;
        }
    }

    // NC / ASM notification: 0x67 or 0x69
    if (opcode == 0x67 || opcode == 0x69) {
        if (const auto state = detail::decodeNoiseControl(payload)) {
            inOutState.noiseControl = *state;

            if (notify) dispatch(NoiseControlChanged{inOutState.noiseControl});
            if (notify) dispatch(DeviceStateChanged{std::make_shared<const DeviceState>(inOutState)});
            return true;
        }
    }

    // Equalizer notification: 0x57 or 0x59. payload[1] is the inquired type:
    // 0x00/0x01 is the legacy 5-band + Clear Bass layout, 0x04 is the newer
    // 10-band layout (e.g. WH-1000XM6) with no separate Clear Bass slot and
    // raw, unbiased band values -- see issue #10. Blindly assuming the
    // legacy shape here previously misparsed 10-band notifications (reading
    // a raw band value as "clearBass = value - 10", etc).
    if (opcode == 0x57 || opcode == 0x59) {
        if (payload.size() >= 4) {
            inOutState.equalizer.preset = static_cast<int>(payload[2]);
            const size_t count = payload[3];
            if (payload.size() >= 4 + count) {
                if (payload[1] == 0x04) {
                    inOutState.equalizer.clearBass = 0;
                    inOutState.equalizer.bands.assign(count, 0);
                    for (size_t i = 0; i < count; ++i) {
                        inOutState.equalizer.bands[i] = static_cast<int>(payload[4 + i]);
                    }
                } else if (count >= 1) {
                    inOutState.equalizer.clearBass = static_cast<int>(payload[4]) - 10;
                    inOutState.equalizer.bands.assign(count - 1, 0);
                    for (size_t i = 0; i + 1 < count; ++i) {
                        inOutState.equalizer.bands[i] = static_cast<int>(payload[5 + i]) - 10;
                    }
                }
            }
            if (notify) dispatch(EqualizerChanged{inOutState.equalizer});
            if (notify) dispatch(DeviceStateChanged{std::make_shared<const DeviceState>(inOutState)});
            return true;
        }
    }

    // Listening Mode param notifications: 0xE7 (RET_PARAM) or 0xE9 (NTFY_PARAM)
    if ((opcode == 0xE7 || opcode == 0xE9) && payload.size() >= 2) {
        const uint8_t type = payload[1];
        if (detail::isBgmInquiredType(type) && payload.size() >= 4) {
            const bool on = (payload[2] == detail::kAudioValueOn);
            inOutState.listeningMode.roomSize = detail::decodeRoomSize(payload[3]);
            if (on) {
                inOutState.listeningMode.mode = ListeningMode::BackgroundMusic;
            } else if (inOutState.listeningMode.mode == ListeningMode::BackgroundMusic) {
                inOutState.listeningMode.mode = ListeningMode::Standard;
            }
            if (notify) dispatch(ListeningModeChanged{inOutState.listeningMode});
            if (notify) dispatch(DeviceStateChanged{std::make_shared<const DeviceState>(inOutState)});
            return true;
        }
        if (type == detail::kAudioInquiredCinema && payload.size() >= 3) {
            const bool on = (payload[2] == detail::kAudioValueOn);
            if (on) {
                inOutState.listeningMode.mode = ListeningMode::Cinema;
            } else if (inOutState.listeningMode.mode == ListeningMode::Cinema) {
                inOutState.listeningMode.mode = ListeningMode::Standard;
            }
            if (notify) dispatch(ListeningModeChanged{inOutState.listeningMode});
            if (notify) dispatch(DeviceStateChanged{std::make_shared<const DeviceState>(inOutState)});
            return true;
        }
    }

    // Listening Mode availability status notifications: 0xE3 (RET_STATUS) or 0xE5 (NTFY_STATUS)
    if ((opcode == 0xE3 || opcode == 0xE5) && payload.size() >= 2) {
        const uint8_t type = payload[1];
        if (detail::isBgmInquiredType(type) && payload.size() >= 3) {
            const bool avail = (payload[2] == detail::kAudioStatusEnable);
            inOutState.listeningMode.bgmAvailable = avail;
            inOutState.listeningMode.bgmUnavailableReason = avail
                ? std::string{}
                : detail::decodeStatusErrorReason(payload);
            if (notify) dispatch(ListeningModeChanged{inOutState.listeningMode});
            if (notify) dispatch(DeviceStateChanged{std::make_shared<const DeviceState>(inOutState)});
            return true;
        }
        if (type == detail::kAudioInquiredCinema && payload.size() >= 3) {
            const bool avail = (payload[2] == detail::kAudioStatusEnable);
            inOutState.listeningMode.cinemaAvailable = avail;
            inOutState.listeningMode.cinemaUnavailableReason.clear();
            if (notify) dispatch(ListeningModeChanged{inOutState.listeningMode});
            if (notify) dispatch(DeviceStateChanged{std::make_shared<const DeviceState>(inOutState)});
            return true;
        }
    }

    return false;
}

} // namespace sony::protocol
