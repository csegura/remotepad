#include "relay_client.h"
#include "embedded_cacert_data.h"

#include <ixwebsocket/IXNetSystem.h>
#include <ixwebsocket/IXWebSocket.h>
#include <nlohmann/json.hpp>
#include <iostream>

using json = nlohmann::json;

namespace {

constexpr int kCloseUnauthorized = 4401;
constexpr int kPingIntervalSeconds = 30;

std::string withScheme(std::string url, const std::string& from, const std::string& to) {
    if (url.rfind(from, 0) == 0) {
        url.replace(0, from.size(), to);
    }
    return url;
}

}  // namespace

class RelayChannel final : public ClientChannel {
public:
    RelayChannel(RelayClient& relay, std::string clientId)
        : relay_(relay), clientId_(std::move(clientId)) {}

    void sendText(const std::string& text) override { relay_.sendTo(clientId_, text); }
    void sendBinary(std::string_view data) override { relay_.sendBinaryFrame(data); }

private:
    RelayClient& relay_;
    std::string clientId_;
};

RelayClient::RelayClient(RelayConfig config, std::string instanceId, MessageHandler onMessage, Post post)
    : config_(std::move(config)),
      instanceId_(std::move(instanceId)),
      onMessage_(std::move(onMessage)),
      post_(std::move(post)),
      alive_(std::make_shared<std::atomic<bool>>(true)) {}

RelayClient::~RelayClient() {
    stop();
}

std::string relayTabletUrl(const RelayConfig& config) {
    const std::string base = withScheme(withScheme(config.baseUrl, "wss://", "https://"), "ws://", "http://");
    return base + "/r/" + config.room + "#" + config.secret;
}

std::string RelayClient::tabletUrl() const {
    return relayTabletUrl(config_);
}

void RelayClient::start() {
    ix::initNetSystem();
    socket_ = std::make_unique<ix::WebSocket>();
    socket_->setUrl(config_.baseUrl + "/ws/" + config_.room + "?role=host");
    socket_->setPingInterval(kPingIntervalSeconds);

    ix::SocketTLSOptions tls;
    tls.caFile.assign(reinterpret_cast<const char*>(cacert_pem_data), cacert_pem_size);
    socket_->setTLSOptions(tls);

    auto alive = alive_;
    socket_->setOnMessageCallback([this, alive](const ix::WebSocketMessagePtr& msg) {
        if (!alive->load()) {
            return;
        }
        switch (msg->type) {
        case ix::WebSocketMessageType::Open:
            onOpen();
            break;
        case ix::WebSocketMessageType::Close:
            onClose(msg->closeInfo.code, msg->closeInfo.reason);
            break;
        case ix::WebSocketMessageType::Message:
            if (!msg->binary) {
                onText(msg->str);
            }
            break;
        case ix::WebSocketMessageType::Error:
            std::cerr << "Relay error: " << msg->errorInfo.reason << std::endl;
            break;
        default:
            break;
        }
    });
    socket_->start();
}

void RelayClient::stop() {
    alive_->store(false);
    if (socket_) {
        socket_->stop();
        socket_.reset();
    }
}

void RelayClient::onOpen() {
    json auth = {{"event", "auth"}, {"data", {{"secret", config_.secret}}}};
    socket_->send(auth.dump());
    std::cout << "Relay connected" << std::endl;
}

void RelayClient::onClose(int code, const std::string& reason) {
    std::cout << "Relay disconnected (" << code << " " << reason << ")" << std::endl;
    if (code == kCloseUnauthorized) {
        std::cerr << "Relay rejected the room secret; not retrying" << std::endl;
        socket_->disableAutomaticReconnection();
    }
    auto alive = alive_;
    post_([this, alive]() {
        if (alive->load()) {
            channels_.clear();
        }
    });
}

void RelayClient::onText(const std::string& text) {
    auto alive = alive_;
    post_([this, alive, text]() {
        if (alive->load()) {
            processOnLoop(text);
        }
    });
}

void RelayClient::processOnLoop(const std::string& text) {
    json msg = json::parse(text, nullptr, false);
    if (!msg.is_object()) {
        return;
    }
    const std::string event = msg.value("event", "");
    const std::string clientId = msg.value("client", "");

    if (event == "client_joined") {
        channelFor(clientId);
        json hello = {{"event", "hello"}, {"data", {{"instanceId", instanceId_}}}};
        sendTo(clientId, hello.dump());
    } else if (event == "client_left") {
        channels_.erase(clientId);
    } else if (!clientId.empty()) {
        onMessage_(channelFor(clientId), text);
    }
}

ClientChannel& RelayClient::channelFor(const std::string& clientId) {
    auto& slot = channels_[clientId];
    if (!slot) {
        slot = std::make_unique<RelayChannel>(*this, clientId);
    }
    return *slot;
}

void RelayClient::sendTo(const std::string& clientId, const std::string& text) {
    json payload = json::parse(text, nullptr, false);
    if (!payload.is_object()) {
        return;
    }
    payload["to"] = clientId;
    socket_->send(payload.dump());
}

void RelayClient::sendBinaryFrame(std::string_view data) {
    socket_->sendBinary(ix::IXWebSocketSendData(data.data(), data.size()));
}

void RelayClient::broadcast(const std::string& text) {
    if (socket_) {
        socket_->send(text);
    }
}
