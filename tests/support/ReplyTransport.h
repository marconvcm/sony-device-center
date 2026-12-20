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
    // Number of upcoming connections on which the device ACKs every request but
    // never sends a data reply. Seen on a WH-1000XM6 that was busy with another
    // multipoint host: the link is up but the device stays silent.
    std::atomic<int> silentConnections{0};
    // Replies to firmware (04 02), codec (12 02) and color (04 03). Empty means
    // the request is ACKed but not answered.
    std::vector<uint8_t> firmwareReply;
    std::vector<uint8_t> codecReply;
    std::vector<uint8_t> colorReply;
    void connect(const sony::transport::DeviceAddress& address) override {
        attempts.push_back(address.str());
        if (address.str() == failAddress) throw sony::SonyException(sony::SonyErrorCode::TransportFailure, "Device is off");
        silent = silentConnections > 0;
        if (silent) --silentConnections;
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
        if (p.empty() || silent) return count;
        std::vector<uint8_t> reply;
        if (p[0] == 0) reply = {1,0};
        if (p[0] == 0x10) reply = {0x11, p[1], 85, 0};
        if (p[0] == 0x04) reply = {5, 2, 5, '2', '.', '0', '.', '0'};
        if (p[0] == 0x18) reply = {0x19, 0, 0x10};
        if (p[0] == 0xf6 && p[1] == 4) reply = {0xf7, 4, 1, 0, 0};
        if (p[0] == 0x22) {
            if (p[1] == 9) reply = {0x23,9,81,0,79,0};
            else reply = {0x23,p[1],85,0};
        }
        if (p[0] == 0x66) reply = {0x67,p[1],1,1,0,0,0};
        if (p[0] == 0x66 && p[1] == 2) reply = {0x67,2,1,2,0,1,0,10};
        if (p[0] == 0x66 && p[1] == 0x15) reply = {0x67,0x15,1,1,0,2,0,1};
        if (p[0] == 0x56) reply = {0x57,0,0,6,10,11,12,13,14,15};
        if (p[0] == 0xe6) reply = p[1] == 2 ? std::vector<uint8_t>{0xe7,2,0,1} : std::vector<uint8_t>{0xe7,1,0};
        if (p == std::vector<uint8_t>{0x04, 0x02}) reply = firmwareReply;
        if (p == std::vector<uint8_t>{0x12, 0x02}) reply = codecReply;
        if (p == std::vector<uint8_t>{0x04, 0x03}) reply = colorReply;
        if (!reply.empty()) notify(reply);
        return count;
    }
    void notify(std::vector<uint8_t> payload) {
        queueIncoming(sony::protocol::FrameCodec::encode({sony::protocol::DataType::DataMdr,
            static_cast<uint8_t>(seq++ & 1), std::move(payload)}));
    }
private:
    std::atomic<unsigned> seq{0};
    std::atomic<bool> silent{false};
};
