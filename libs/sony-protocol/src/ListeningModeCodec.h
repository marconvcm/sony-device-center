#pragma once

#include "sony/protocol/SemanticTypes.h"
#include <cstdint>
#include <span>
#include <string>

namespace sony::protocol::detail {

inline constexpr uint8_t kAudioInquiredBgm = 0x03;
inline constexpr uint8_t kAudioInquiredCinema = 0x04;
inline constexpr uint8_t kAudioInquiredBgmErrorCode = 0x09;

inline constexpr uint8_t kAudioValueOn = 0x00;
inline constexpr uint8_t kAudioValueOff = 0x01;

inline constexpr uint8_t kAudioStatusEnable = 0x00;
inline constexpr uint8_t kAudioStatusDisable = 0x01;

[[nodiscard]] inline uint8_t encodeRoomSize(BackgroundMusicRoomSize roomSize) noexcept {
    switch (roomSize) {
        case BackgroundMusicRoomSize::Medium: return 0x01;
        case BackgroundMusicRoomSize::Large:  return 0x02;
        case BackgroundMusicRoomSize::Small:
        default:                              return 0x00;
    }
}

[[nodiscard]] inline BackgroundMusicRoomSize decodeRoomSize(uint8_t byte) noexcept {
    switch (byte) {
        case 0x01: return BackgroundMusicRoomSize::Medium;
        case 0x02: return BackgroundMusicRoomSize::Large;
        case 0x00:
        default:   return BackgroundMusicRoomSize::Small;
    }
}

[[nodiscard]] inline bool isBgmInquiredType(uint8_t type) noexcept {
    return type == kAudioInquiredBgm || type == kAudioInquiredBgmErrorCode;
}

[[nodiscard]] inline std::string decodeStatusErrorReason(std::span<const uint8_t> payload) {
    if (payload.size() < 4 || payload[1] != kAudioInquiredBgmErrorCode) {
        return {};
    }
    const size_t count = payload[3];
    const size_t limit = (payload.size() >= 4 + count) ? (4 + count) : payload.size();
    std::string fallback;
    for (size_t i = 4; i < limit; ++i) {
        switch (payload[i]) {
            case 0x00:
                return "call";
            case 0x02:
            case 0x03:
            case 0x04:
                if (fallback.empty()) fallback = "le_audio";
                break;
            case 0x05:
            case 0x06:
            case 0x07:
                if (fallback.empty()) fallback = "voice_assistant";
                break;
            default:
                if (fallback.empty()) fallback = "other";
                break;
        }
    }
    return fallback;
}

[[nodiscard]] inline std::string listeningModeUnavailableMessage(ListeningMode mode, const std::string& reason) {
    if (mode == ListeningMode::Cinema) {
        return "Cinema mode is currently unavailable on the headset";
    }
    if (reason == "call") {
        return "Background Music is unavailable while in a call";
    }
    if (reason == "le_audio") {
        return "Background Music is unavailable over LE Audio";
    }
    if (reason == "voice_assistant") {
        return "Background Music is unavailable while Voice Control is active";
    }
    return "Background Music is currently unavailable on the headset";
}

} // namespace sony::protocol::detail
