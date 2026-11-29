#pragma once

#include "DeviceAddress.h"
#include <cstddef>
#include <span>
#include <optional>

namespace sony::transport {

class ITransport {
public:
    virtual ~ITransport() = default;

    virtual void connect(const DeviceAddress& address) = 0;
    virtual void disconnect() noexcept = 0;
    // Thread-safe cancellation request; resource cleanup stays with the owner.
    virtual void cancelPending() noexcept {}
    [[nodiscard]] virtual bool isConnected() const noexcept = 0;
    // Native connectors can report the generation of the RFCOMM service opened.
    [[nodiscard]] virtual std::optional<bool> connectedToV2Service() const noexcept {
        return std::nullopt;
    }
    virtual size_t send(std::span<const std::byte> data) = 0;
    virtual size_t receive(std::span<std::byte> buffer) = 0;
};

} // namespace sony::transport
