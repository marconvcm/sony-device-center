#pragma once
#include "sony/transport/FakeTransport.h"
#include "sony/protocol/FrameCodec.h"
#include <atomic>
// Alternating sequence numbers and subtype-specific replies exercise real
// request matching rather than bypassing the session machinery.
class ReplyTransport : public sony::transport::FakeTransport {
public:
    std::vector<std::string> attempts;
    std::string failAddress;
    bool bgmOn{false};
    bool cinemaOn{false};
    uint8_t bgmRoomSize{0x00};
    bool bgmAvailable{true};
    bool cinemaAvailable{true};
    void connect(const sony::transport::DeviceAddress& address) override {
        attempts.push_back(address.str());
        if (address.str() == failAddress) throw sony::SonyException(sony::SonyErrorCode::TransportFailure, "Device is off");
        seq = 0; clearIncoming(); FakeTransport::connect(address);
    }
    size_t send(std::span<const std::byte> data) override {
        const auto count = FakeTransport::send(data);
        std::vector<uint8_t> bytes;
        for (auto b : data) bytes.push_back(static_cast<uint8_t>(b));
        auto frame = sony::protocol::FrameCodec::decode(bytes);
        using namespace sony::protocol;
        if (frame.type != DataType::DataMdr) return count;
        queueIncoming(FrameCodec::encode({DataType::Ack, static_cast<uint8_t>(1 - (frame.sequence & 1)), {}}));
        const auto& p = frame.payload;
        if (p.empty()) return count;
        std::vector<uint8_t> reply;
        if (p[0] == 0) reply = {1,0};
        if (p[0] == 0x22) {
            if (p[1] == 9) reply = {0x23,9,81,0,79,0};
            else reply = {0x23,p[1],85,0};
        }
        if (p[0] == 0x66) reply = {0x67,p[1],1,1,0,0,0};
        if (p[0] == 0x66 && p[1] == 0x15) reply = {0x67,0x15,1,1,0,2,0,1};
        if (p[0] == 0x56) reply = {0x57,0,0,6,10,11,12,13,14,15};
        if (p[0] == 0xe6 && p.size() >= 2) {
            if (p[1] == 0x01) reply = {0xe7,0x01,0x00};
            else if (p[1] == 0x03 || p[1] == 0x09) reply = {0xe7,p[1],static_cast<uint8_t>(bgmOn ? 0x00 : 0x01),bgmRoomSize};
            else if (p[1] == 0x04) reply = {0xe7,0x04,static_cast<uint8_t>(cinemaOn ? 0x00 : 0x01)};
        }
        if (p[0] == 0xe2 && p.size() >= 2) {
            if (p[1] == 0x03) reply = {0xe3,0x03,static_cast<uint8_t>(bgmAvailable ? 0x00 : 0x01)};
            else if (p[1] == 0x09) {
                if (bgmAvailable) reply = {0xe3,0x09,0x00,0x00};
                else reply = {0xe3,0x09,0x01,0x01,0x06};
            }
            else if (p[1] == 0x04) reply = {0xe3,0x04,static_cast<uint8_t>(cinemaAvailable ? 0x00 : 0x01)};
        }
        if (p[0] == 0xe8 && p.size() >= 3) {
            if ((p[1] == 0x03 || p[1] == 0x09) && p.size() >= 4) {
                bgmOn = (p[2] == 0x00);
                bgmRoomSize = p[3];
            } else if (p[1] == 0x04) {
                cinemaOn = (p[2] == 0x00);
            }
        }
        if (!reply.empty()) notify(reply);
        return count;
    }
    void notify(std::vector<uint8_t> payload) {
        queueIncoming(sony::protocol::FrameCodec::encode({sony::protocol::DataType::DataMdr,
            static_cast<uint8_t>(seq++ & 1), std::move(payload)}));
    }
private:
    std::atomic<unsigned> seq{0};
};
