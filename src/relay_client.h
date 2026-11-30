#pragma once

#include "client_channel.h"
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

namespace ix {
class WebSocket;
}

struct RelayConfig {
    std::string baseUrl;  // wss://relay.example.com
    std::string room;
    std::string secret;
};

// URL for the tablet, to show as a QR code: https://<relay>/r/<room>#<secret>
std::string relayTabletUrl(const RelayConfig& config);

// Outbound connection from the host to the Internet relay. Tablets that reach
// the relay are exposed to the message handler as one ClientChannel each.
class RelayClient {
public:
    using MessageHandler = std::function<void(ClientChannel&, std::string_view)>;
    using Post = std::function<void(std::function<void()>)>;

    // post runs a task on the thread that owns the pad (the uWS loop).
    RelayClient(RelayConfig config, std::string instanceId, MessageHandler onMessage, Post post);
    ~RelayClient();

    void start();
    void stop();

    // Sends to every tablet in the room.
    void broadcast(const std::string& text);

    // URL for the tablet, to show as a QR code.
    std::string tabletUrl() const;

private:
    friend class RelayChannel;

    void onOpen();
    void onClose(int code, const std::string& reason);
    void onText(const std::string& text);
    void processOnLoop(const std::string& text);
    ClientChannel& channelFor(const std::string& clientId);
    void sendTo(const std::string& clientId, const std::string& text);
    void sendBinaryFrame(std::string_view data);

    RelayConfig config_;
    std::string instanceId_;
    MessageHandler onMessage_;
    Post post_;
    std::unique_ptr<ix::WebSocket> socket_;
    std::shared_ptr<std::atomic<bool>> alive_;
    std::unordered_map<std::string, std::unique_ptr<ClientChannel>> channels_;  // loop thread only
};
