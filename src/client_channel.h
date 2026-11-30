#pragma once

#include <cstdint>
#include <string>
#include <string_view>

// Reply path to one connected tablet. The LAN WebSocket server and the
// Internet relay both implement it, so message handling is transport-independent.
class ClientChannel {
public:
    virtual ~ClientChannel() = default;

    virtual void sendText(const std::string& text) = 0;
    virtual void sendBinary(std::string_view data) = 0;

    uint64_t nextCaptureSeq() { return ++captureSeq_; }

private:
    uint64_t captureSeq_ = 0;
};
