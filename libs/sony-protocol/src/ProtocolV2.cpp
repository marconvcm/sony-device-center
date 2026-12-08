#include "sony/protocol/ProtocolV2.h"
#include "ProtocolHelpers.h"
#include "NoiseControlCodec.h"
#include "ListeningModeCodec.h"
#include <algorithm>

namespace sony::protocol {

using detail::clampEqValue;
using detail::clampEqValueRaw;
using detail::codecName;

namespace {

// Auto-power-off codes: 0=Off, 1=5min, 2=30min, 3=1h, 4=3h, 5=when-taken-off
const std::pair<uint8_t, uint8_t> APO_CODES[] = {
    { 0x11, 0x00 }, { 0x00, 0x00 }, { 0x01, 0x01 }, { 0x02, 0x02 }, { 0x03, 0x03 }, { 0x10, 0x00 }
};

int apoIndexFromCode(uint8_t c0, uint8_t c1) {
    for (int i = 0; i < 6; i++) {
        if (APO_CODES[i].first == c0 && APO_CODES[i].second == c1) {
            return i;
        }
    }
    return 0;
}

void queryListeningAvailability(
    SonyProtocolSession& session,
    uint8_t inquiredType,
    bool& available,
    std::string& reason,
    bool decodeErrorReason) {
    try {
        auto statusResp = session.sendAndAwaitResponse(
            SonyFrame{ .type = DataType::DataMdr, .payload = {0xe2, inquiredType} },
            0xe3,
            inquiredType,
            std::chrono::milliseconds(2000)
        );
        if (statusResp.payload.size() >= 3 && statusResp.payload[1] == inquiredType) {
            available = (statusResp.payload[2] == detail::kAudioStatusEnable);
            reason = (available || !decodeErrorReason)
                ? std::string{}
                : detail::decodeStatusErrorReason(statusResp.payload);
        }
    } catch (const SonyException& ex) {
        if (ex.code() == SonyErrorCode::Disconnected) {
            throw;
        }
    }
}

} // namespace

ProtocolV2::ProtocolV2(SonyProtocolSession& session, bool tenBandEqualizer, NoiseControlLayout noiseControlLayout, bool detailedBattery)
    : _session(session), _tenBandEqualizer(tenBandEqualizer),
      _noiseControlLayout(noiseControlLayout), _detailedBattery(detailedBattery),
      _bgmInquiredType(_noiseControlLayout == NoiseControlLayout::Wh1000Xm6
                           ? detail::kAudioInquiredBgmErrorCode
                           : detail::kAudioInquiredBgm) {}

void ProtocolV2::initDevice() {
    // V2 handshake init: 0x00 0x00 -> RET 0x01
    try {
        _session.sendAndAwaitResponse(
            SonyFrame{ .type = DataType::DataMdr, .payload = {0x00, 0x00} },
            0x01,
            -1,
            std::chrono::milliseconds(1000)
        );
    } catch (const SonyException&) {}
}

BatteryState ProtocolV2::getBattery() {
    // V2 battery request uses opcode 0x22
    BatteryState state;

    // 1. Single battery (over-ear / main): GET 22 00 -> RET 23 00 <level> <charging>
    try {
        auto resp = _session.sendAndAwaitResponse(
            SonyFrame{ .type = DataType::DataMdr, .payload = {0x22, 0x00} },
            0x23,
            0x00,
            std::chrono::milliseconds(1000)
        );
        if (resp.payload.size() >= 4) {
            state.main = static_cast<int>(resp.payload[2]);
            state.charging = (resp.payload[3] == 1);
            if (!_detailedBattery) return state;
        }
    } catch (const SonyException&) {}

    // 2. Dual L/R battery for TWS earbuds: GET 22 09 -> RET 23 09 <Llvl> <Lchg> <Rlvl> <Rchg>
    try {
        auto resp = _session.sendAndAwaitResponse(
            SonyFrame{ .type = DataType::DataMdr, .payload = {0x22, 0x09} },
            0x23,
            0x09,
            std::chrono::milliseconds(1000)
        );
        if (resp.payload.size() >= 6) {
            state.left = static_cast<int>(resp.payload[2]);
            state.right = static_cast<int>(resp.payload[4]);
            state.main = std::min(*state.left, *state.right);
            state.charging = (resp.payload[3] == 1 || resp.payload[5] == 1);
        }
    } catch (const SonyException&) {}

    // 3. Case battery for TWS earbuds: GET 22 0a -> RET 23 0a <level> <chg>
    try {
        auto resp = _session.sendAndAwaitResponse(
            SonyFrame{ .type = DataType::DataMdr, .payload = {0x22, 0x0a} },
            0x23,
            0x0a,
            std::chrono::milliseconds(1000)
        );
        if (resp.payload.size() >= 4) {
            state.caseBattery = static_cast<int>(resp.payload[2]);
        }
    } catch (const SonyException&) {}

    return state;
}

SonyFrame ProtocolV2::_queryNoiseControl() {
    const auto inquired = static_cast<uint8_t>(_noiseControlLayout);
    auto resp = _session.sendAndAwaitResponse(
        SonyFrame{ .type = DataType::DataMdr, .payload = {0x66, inquired} },
        0x67, inquired, std::chrono::milliseconds(1000));
    if (!detail::decodeNoiseControl(resp.payload))
        throw SonyException(SonyErrorCode::InvalidResponse, "Malformed noise-control response");
    return resp;
}

NoiseControlState ProtocolV2::getNoiseControl() {
    return *detail::decodeNoiseControl(_queryNoiseControl().payload);
}

void ProtocolV2::setNoiseControl(const NoiseControlState& state) {
    uint8_t effect = (state.mode == NoiseControlMode::Off) ? 0 : 1;
    uint8_t settingType = (state.mode == NoiseControlMode::Ambient) ? 1 : 0;
    uint8_t voice = state.focusOnVoice ? 1 : 0;
    uint8_t level = static_cast<uint8_t>(state.ambientLevel > 0 ? state.ambientLevel : 1);

    std::vector<uint8_t> payload = {
        0x68,
        0x17,
        0x01,
        effect,
        settingType,
        voice,
        level
    };

    if (_noiseControlLayout == NoiseControlLayout::Wf1000Xm4) {
        // Read before writing: byte 5 is the headset's wind setting. Preserve
        // it exactly, including non-default values; never invent one on failure.
        const auto current = _queryNoiseControl();
        payload[1] = 0x15;
        payload.insert(payload.begin() + 5, current.payload[5]);
    }
    _session.send(SonyFrame{ .type = DataType::DataMdr, .payload = std::move(payload) });
}

EqualizerState ProtocolV2::getEqualizer() {
    // Legacy: GET 56 00 -> RET 57 00 <preset> 06 <bass+10> <b1..b5 +10>
    // 10-band (e.g. WH-1000XM6): GET 56 04 -> RET 57 04 <preset> 0a <b1..b10>,
    // no separate Clear Bass slot. Reverse-engineered from a Sound Connect
    // btsnoop capture -- see issue #10.
    const uint8_t inquired = _tenBandEqualizer ? 0x04 : 0x00;
    auto resp = _session.sendAndAwaitResponse(
        SonyFrame{ .type = DataType::DataMdr, .payload = {0x56, inquired} },
        0x57,
        -1,
        std::chrono::milliseconds(1000)
    );

    if (resp.payload.size() < 4 || resp.payload[1] != inquired)
        throw SonyException(SonyErrorCode::InvalidResponse, "Incomplete equalizer response");
    EqualizerState state;
    state.preset = static_cast<int>(resp.payload[2]);
    const size_t count = resp.payload[3];
    if (resp.payload.size() < 4 + count)
        throw SonyException(SonyErrorCode::InvalidResponse, "Truncated equalizer response");
    if (_tenBandEqualizer) {
        // <preset> 0a <b1..b10>, raw units, no bias.
        state.clearBass = 0;
        state.bands.assign(count, 0);
        for (size_t i = 0; i < count; ++i) {
            state.bands[i] = static_cast<int>(resp.payload[4 + i]);
        }
    } else if (count >= 1) {
        // <preset> 06 <bass+10> <b1..b5 +10>
        state.clearBass = static_cast<int>(resp.payload[4]) - 10;
        state.bands.assign(count - 1, 0);
        for (size_t i = 0; i + 1 < count; ++i) {
            state.bands[i] = static_cast<int>(resp.payload[5 + i]) - 10;
        }
    }
    return state;
}

void ProtocolV2::setEqualizerPreset(int preset) {
    // SET preset: 58 <inquired> <preset> 00 -- same shape on both layouts,
    // only the inquired-type byte differs.
    std::vector<uint8_t> payload = {
        0x58,
        static_cast<uint8_t>(_tenBandEqualizer ? 0x04 : 0x00),
        static_cast<uint8_t>(preset),
        0x00
    };
    _session.send(SonyFrame{ .type = DataType::DataMdr, .payload = std::move(payload) });
}

void ProtocolV2::setEqualizerCustom(int clearBass, const std::vector<int>& bands) {
    if (_tenBandEqualizer) {
        // SET custom: 58 04 A0 <bands.size()> <b1..bN>, raw units, no bias,
        // no separate Clear Bass slot (clearBass is ignored).
        std::vector<uint8_t> payload = {
            0x58,
            0x04,
            0xa0,
            static_cast<uint8_t>(bands.size())
        };
        for (int b : bands) {
            payload.push_back(clampEqValueRaw(b));
        }
        _session.send(SonyFrame{ .type = DataType::DataMdr, .payload = std::move(payload) });
        return;
    }
    // SET custom: 58 00 A0 <1+bands.size()> <clearBass+10> <b1..bN +10>
    std::vector<uint8_t> payload = {
        0x58,
        0x00,
        0xa0,
        static_cast<uint8_t>(1 + bands.size()),
        clampEqValue(clearBass)
    };
    for (int b : bands) {
        payload.push_back(clampEqValue(b));
    }
    _session.send(SonyFrame{ .type = DataType::DataMdr, .payload = std::move(payload) });
}

bool ProtocolV2::getDsee() {
    // GET: e6 01 -> RET: e7 01 <enabled 0/1>
    auto resp = _session.sendAndAwaitResponse(
        SonyFrame{ .type = DataType::DataMdr, .payload = {0xe6, 0x01} },
        0xe7,
        0x01,
        std::chrono::milliseconds(1000)
    );
    if (resp.payload.size() >= 3) {
        return resp.payload[2] != 0;
    }
    throw SonyException(SonyErrorCode::InvalidResponse, "Incomplete Dsee response");
}

void ProtocolV2::setDsee(bool enabled) {
    // SET: e8 01 <enabled 0/1>
    std::vector<uint8_t> payload = {
        0xe8,
        0x01,
        static_cast<uint8_t>(enabled ? 0x01 : 0x00)
    };
    _session.send(SonyFrame{ .type = DataType::DataMdr, .payload = std::move(payload) });
}

std::string ProtocolV2::getFirmwareVersion() {
    // GET: 04 02 -> RET: 05 02 <ascii version...>
    auto resp = _session.sendAndAwaitResponse(
        SonyFrame{ .type = DataType::DataMdr, .payload = {0x04, 0x02} },
        0x05,
        -1,
        std::chrono::milliseconds(1000)
    );
    if (resp.payload.size() > 3) {
        return std::string(resp.payload.begin() + 3, resp.payload.end());
    }
    return "";
}

std::string ProtocolV2::getCodec() {
    // GET: 12 02 -> RET: 13 02 <codec>
    auto resp = _session.sendAndAwaitResponse(
        SonyFrame{ .type = DataType::DataMdr, .payload = {0x12, 0x02} },
        0x13,
        -1,
        std::chrono::milliseconds(1000)
    );
    if (resp.payload.size() >= 3) {
        return codecName(resp.payload[2]);
    }
    return "";
}

int ProtocolV2::getAutoPowerOff() {
    // GET: 26 05 -> RET: 27 05 <c0> <c1>
    auto resp = _session.sendAndAwaitResponse(
        SonyFrame{ .type = DataType::DataMdr, .payload = {0x26, 0x05} },
        0x27,
        -1,
        std::chrono::milliseconds(1000)
    );
    if (resp.payload.size() >= 4) {
        return apoIndexFromCode(resp.payload[2], resp.payload[3]);
    }
    throw SonyException(SonyErrorCode::InvalidResponse, "Incomplete AutoPowerOff response");
}

void ProtocolV2::setAutoPowerOff(int index) {
    if (index < 0 || index >= 6) {
        return;
    }
    // SET: 28 05 <c0> <c1>
    std::vector<uint8_t> payload = {
        0x28,
        0x05,
        APO_CODES[index].first,
        APO_CODES[index].second
    };
    _session.send(SonyFrame{ .type = DataType::DataMdr, .payload = std::move(payload) });
}

bool ProtocolV2::getSpeakToChat() {
    // GET: f6 0c -> RET: f7 0c <inverted_enabled>
    auto resp = _session.sendAndAwaitResponse(
        SonyFrame{ .type = DataType::DataMdr, .payload = {0xf6, 0x0c} },
        0xf7,
        0x0c,
        std::chrono::milliseconds(1000)
    );
    if (resp.payload.size() >= 3) {
        return resp.payload[2] == 0;
    }
    throw SonyException(SonyErrorCode::InvalidResponse, "Incomplete SpeakToChat response");
}

void ProtocolV2::setSpeakToChat(bool enabled) {
    // SET: f8 0c <inverted_enabled> 01
    std::vector<uint8_t> payload = {
        0xf8,
        0x0c,
        static_cast<uint8_t>(enabled ? 0x00 : 0x01),
        0x01
    };
    _session.send(SonyFrame{ .type = DataType::DataMdr, .payload = std::move(payload) });
}

bool ProtocolV2::getAdaptiveVolume() {
    // GET: f6 0a -> RET: f7 0a <inverted_enabled>
    auto resp = _session.sendAndAwaitResponse(
        SonyFrame{ .type = DataType::DataMdr, .payload = {0xf6, 0x0a} },
        0xf7,
        0x0a,
        std::chrono::milliseconds(1000)
    );
    if (resp.payload.size() >= 3) {
        return resp.payload[2] == 0;
    }
    throw SonyException(SonyErrorCode::InvalidResponse, "Incomplete AdaptiveVolume response");
}

void ProtocolV2::setAdaptiveVolume(bool enabled) {
    // SET: f8 0a <inverted_enabled>
    std::vector<uint8_t> payload = {
        0xf8,
        0x0a,
        static_cast<uint8_t>(enabled ? 0x00 : 0x01)
    };
    _session.send(SonyFrame{ .type = DataType::DataMdr, .payload = std::move(payload) });
}

ListeningModeState ProtocolV2::getListeningMode() {
    // Query BGM param: E6 <03|09> -> RET E7 <03|09> <onOff (0=ON,1=OFF)> <roomSize>
    SonyFrame bgmResp;
    try {
        bgmResp = _session.sendAndAwaitResponse(
            SonyFrame{ .type = DataType::DataMdr, .payload = {0xe6, _bgmInquiredType} },
            0xe7,
            _bgmInquiredType,
            std::chrono::milliseconds(2000)
        );
    } catch (const SonyException& ex) {
        if (!_bgmInquiredTypeLocked && ex.code() == SonyErrorCode::Timeout) {
            const uint8_t altType = (_bgmInquiredType == detail::kAudioInquiredBgm)
                ? detail::kAudioInquiredBgmErrorCode
                : detail::kAudioInquiredBgm;
            bgmResp = _session.sendAndAwaitResponse(
                SonyFrame{ .type = DataType::DataMdr, .payload = {0xe6, altType} },
                0xe7,
                altType,
                std::chrono::milliseconds(2000)
            );
            _bgmInquiredType = altType;
        } else {
            throw;
        }
    }
    _bgmInquiredTypeLocked = true;

    if (bgmResp.payload.size() < 4 || bgmResp.payload[1] != _bgmInquiredType) {
        throw SonyException(SonyErrorCode::InvalidResponse, "Incomplete listening mode response");
    }
    const bool bgmOn = (bgmResp.payload[2] == detail::kAudioValueOn);
    const auto roomSize = detail::decodeRoomSize(bgmResp.payload[3]);

    // Query Cinema param: E6 04 -> RET E7 04 <onOff (0=ON,1=OFF)>
    auto cinemaResp = _session.sendAndAwaitResponse(
        SonyFrame{ .type = DataType::DataMdr, .payload = {0xe6, detail::kAudioInquiredCinema} },
        0xe7,
        detail::kAudioInquiredCinema,
        std::chrono::milliseconds(2000)
    );
    if (cinemaResp.payload.size() < 3 || cinemaResp.payload[1] != detail::kAudioInquiredCinema) {
        throw SonyException(SonyErrorCode::InvalidResponse, "Incomplete cinema listening mode response");
    }
    const bool cinemaOn = (cinemaResp.payload[2] == detail::kAudioValueOn);

    // Best-effort availability queries: E2 <type> -> RET E3 <type> <0=ENABLE,1=DISABLE> [errCount err...]
    bool bgmAvailable = _lastBgmAvailable;
    std::string bgmReason = _lastBgmUnavailableReason;
    queryListeningAvailability(_session, _bgmInquiredType, bgmAvailable, bgmReason, true);

    bool cinemaAvailable = _lastCinemaAvailable;
    std::string cinemaReason = _lastCinemaUnavailableReason;
    queryListeningAvailability(_session, detail::kAudioInquiredCinema, cinemaAvailable, cinemaReason, false);

    ListeningModeState state;
    state.mode = cinemaOn ? ListeningMode::Cinema
               : bgmOn    ? ListeningMode::BackgroundMusic
                          : ListeningMode::Standard;
    state.roomSize = roomSize;
    state.bgmAvailable = bgmAvailable;
    state.cinemaAvailable = cinemaAvailable;
    state.bgmUnavailableReason = bgmReason;
    state.cinemaUnavailableReason = cinemaReason;

    _listeningStateKnown = true;
    _lastBgmOn = bgmOn;
    _lastCinemaOn = cinemaOn;
    _lastRoomSize = roomSize;
    _lastBgmAvailable = bgmAvailable;
    _lastCinemaAvailable = cinemaAvailable;
    _lastBgmUnavailableReason = std::move(bgmReason);
    _lastCinemaUnavailableReason = std::move(cinemaReason);
    return state;
}

void ProtocolV2::setListeningMode(const ListeningModeState& target) {
    if (!_listeningStateKnown) {
        (void)getListeningMode();
    }

    if (target.mode == ListeningMode::BackgroundMusic) {
        if (_lastBgmOn) {
            if (_lastRoomSize == target.roomSize) {
                return;
            }
        } else {
            // Re-check device availability before enabling BGM: WH-1000XM6 firmware
            // crashes and reboots if forced on while blocked (SonyHeadphonesClient #76).
            queryListeningAvailability(_session, _bgmInquiredType, _lastBgmAvailable, _lastBgmUnavailableReason, true);
            if (!_lastBgmAvailable) {
                throw SonyException(
                    SonyErrorCode::Unsupported,
                    detail::listeningModeUnavailableMessage(ListeningMode::BackgroundMusic, _lastBgmUnavailableReason));
            }
        }
    } else if (target.mode == ListeningMode::Cinema) {
        if (_lastCinemaOn) {
            return;
        }
        queryListeningAvailability(_session, detail::kAudioInquiredCinema, _lastCinemaAvailable, _lastCinemaUnavailableReason, false);
        if (!_lastCinemaAvailable) {
            throw SonyException(
                SonyErrorCode::Unsupported,
                detail::listeningModeUnavailableMessage(ListeningMode::Cinema, _lastCinemaUnavailableReason));
        }
    }

    // Only turn OFF the non-standard mode that is currently active.
    if (target.mode != ListeningMode::BackgroundMusic && _lastBgmOn) {
        _session.send(SonyFrame{
            .type = DataType::DataMdr,
            .payload = {0xe8, _bgmInquiredType, detail::kAudioValueOff, detail::encodeRoomSize(_lastRoomSize)}
        });
        _lastBgmOn = false;
    }
    if (target.mode != ListeningMode::Cinema && _lastCinemaOn) {
        _session.send(SonyFrame{
            .type = DataType::DataMdr,
            .payload = {0xe8, detail::kAudioInquiredCinema, detail::kAudioValueOff}
        });
        _lastCinemaOn = false;
    }

    if (target.mode == ListeningMode::BackgroundMusic) {
        if (!_lastBgmOn || _lastRoomSize != target.roomSize) {
            _session.send(SonyFrame{
                .type = DataType::DataMdr,
                .payload = {0xe8, _bgmInquiredType, detail::kAudioValueOn, detail::encodeRoomSize(target.roomSize)}
            });
            _lastBgmOn = true;
            _lastRoomSize = target.roomSize;
        }
    } else if (target.mode == ListeningMode::Cinema) {
        if (!_lastCinemaOn) {
            _session.send(SonyFrame{
                .type = DataType::DataMdr,
                .payload = {0xe8, detail::kAudioInquiredCinema, detail::kAudioValueOn}
            });
            _lastCinemaOn = true;
        }
    }
}

void ProtocolV2::syncListeningModeState(const ListeningModeState& state) {
    _listeningStateKnown = true;
    _lastBgmOn = (state.mode == ListeningMode::BackgroundMusic);
    _lastCinemaOn = (state.mode == ListeningMode::Cinema);
    _lastRoomSize = state.roomSize;
    _lastBgmAvailable = state.bgmAvailable;
    _lastCinemaAvailable = state.cinemaAvailable;
    _lastBgmUnavailableReason = state.bgmUnavailableReason;
    _lastCinemaUnavailableReason = state.cinemaUnavailableReason;
}

} // namespace sony::protocol
