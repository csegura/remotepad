#include "web_server.h"
#include "embedded_client.h"
#include "message_handler.h"

#include <App.h>
#include <nlohmann/json.hpp>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <random>
#include <string_view>
#include <thread>

#ifndef _WIN32
#include <poll.h>
#endif

using json = nlohmann::json;
namespace fs = std::filesystem;

struct PerSocketData;
using WsType = uWS::WebSocket<false, true, PerSocketData>;

class WsChannel : public ClientChannel {
public:
    void attach(WsType* ws) { ws_ = ws; }
    void sendText(const std::string& text) override { ws_->send(text, uWS::OpCode::TEXT); }
    void sendBinary(std::string_view data) override { ws_->send(data, uWS::OpCode::BINARY); }

private:
    WsType* ws_ = nullptr;
};

struct PerSocketData {
    WsChannel channel;
};

WebServer::WebServer(int port, const std::string& staticDir, RemotePad& pad)
    : port_(port), staticDir_(staticDir), pad_(pad) {
    std::random_device rd;
    std::mt19937_64 gen(rd());
    instanceId_ = std::to_string(gen());
}

void WebServer::enableRelay(const RelayConfig& config) {
    relay_ = std::make_unique<RelayClient>(
        config,
        instanceId_,
        [this](ClientChannel& channel, std::string_view message) {
            handleClientMessage(channel, message, pad_);
        },
        [this](std::function<void()> task) { loop_->defer(std::move(task)); });
}

std::string WebServer::relayTabletUrl() const {
    return relay_ ? relay_->tabletUrl() : "";
}

std::string WebServer::getMimeType(const std::string& path) {
    if (path.ends_with(".html")) return "text/html";
    if (path.ends_with(".css")) return "text/css";
    if (path.ends_with(".js")) return "application/javascript";
    if (path.ends_with(".json")) return "application/json";
    if (path.ends_with(".png")) return "image/png";
    if (path.ends_with(".jpg") || path.ends_with(".jpeg")) return "image/jpeg";
    if (path.ends_with(".svg")) return "image/svg+xml";
    return "application/octet-stream";
}

std::string WebServer::readFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return "";
    std::ostringstream ss;
    ss << file.rdbuf();
    return ss.str();
}

void WebServer::processPlatformEvents() {
    pad_.processEvents();
    if (pad_.shouldTerminate()) {
        shutdown();
        return;
    }
    if (pad_.consumeClearFlag() && broadcast_) {
        json evt = {{"event", "clear"}};
        broadcast_(evt.dump());
        if (relay_) {
            relay_->broadcast(evt.dump());
        }
    }
}

void WebServer::watchPlatform() {
    const int eventFd = pad_.getEventFd();

    while (running_) {
#ifndef _WIN32
        int result = 0;
        short revents = 0;
        if (eventFd >= 0) {
            pollfd fd{
                .fd = eventFd,
                .events = POLLIN,
                .revents = 0,
            };
            result = poll(&fd, 1, 200);
            revents = fd.revents;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
#else
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        constexpr int result = 1;
        constexpr short revents = 0;
#endif

        if (!running_) {
            return;
        }

        const bool shouldProcess = eventFd < 0 || (result > 0 && (revents & POLLIN));
        if (shouldProcess && loop_ != nullptr) {
            loop_->defer([this]() { processPlatformEvents(); });
        }
    }
}

void WebServer::run() {
    uWS::App app;

    RemotePad* padPtr = &pad_;
    const std::string staticDir = staticDir_;
    const std::string& instanceId = instanceId_;
    running_ = true;

    app.ws<PerSocketData>("/*", uWS::App::WebSocketBehavior<PerSocketData>{
        .open = [&instanceId](WsType* ws) {
            ws->getUserData()->channel.attach(ws);
            ws->subscribe("broadcast");
            json hello = {{"event", "hello"}, {"data", {{"instanceId", instanceId}}}};
            ws->send(hello.dump(), uWS::OpCode::TEXT);
            std::cout << "Client connected" << std::endl;
        },
        .message = [padPtr](WsType* ws, std::string_view message, uWS::OpCode /*opCode*/) {
            handleClientMessage(ws->getUserData()->channel, message, *padPtr);
        },
        .close = [](WsType* /*ws*/, int /*code*/, std::string_view /*message*/) {
            std::cout << "Client disconnected" << std::endl;
        }
    }).get("/*", [staticDir](uWS::HttpResponse<false>* res, uWS::HttpRequest* req) {
        std::string url(req->getUrl());
        if (url == "/") url = "/index.html";

#ifdef EMBED_CLIENT
        const auto* embedded = findEmbeddedFile(url);
        if (embedded) {
            res->writeHeader("Content-Type", embedded->mime)
               ->writeHeader("Cache-Control", "no-cache")
               ->end(std::string_view(
                   reinterpret_cast<const char*>(embedded->data),
                   embedded->size));
            return;
        }
#endif

        const std::string filePath = staticDir + url;
        const auto canonical = fs::weakly_canonical(filePath);
        const auto baseCanonical = fs::weakly_canonical(staticDir);
        if (canonical.string().find(baseCanonical.string()) != 0) {
            res->writeStatus("403 Forbidden")->end("Forbidden");
            return;
        }

        if (fs::exists(filePath) && fs::is_regular_file(filePath)) {
            const std::string content = readFile(filePath);
            const std::string mime = getMimeType(filePath);
            res->writeHeader("Content-Type", mime)
               ->writeHeader("Cache-Control", "no-cache")
               ->end(content);
        } else {
            res->writeStatus("404 Not Found")->end("Not Found");
        }
    }).listen(port_, [this](auto* socket) {
        listenSocket_ = socket;
        if (socket) {
            std::cout << "RemotePad v" << REMOTEPAD_VERSION
                      << " - Running on port " << port_ << std::endl;
            std::cout << REMOTEPAD_URL << std::endl;
        } else {
            std::cerr << "Failed to listen on port " << port_ << std::endl;
        }
    });

    loop_ = uWS::Loop::get();
    closeApp_ = [&app]() { app.close(); };
    broadcast_ = [&app](std::string_view msg) {
        app.publish("broadcast", msg, uWS::OpCode::TEXT);
    };
    platformWatcher_ = std::thread([this]() { watchPlatform(); });
    ready_ = (listenSocket_ != nullptr);
    if (relay_) {
        relay_->start();
    }

    app.run();
    closeApp_ = nullptr;
    if (relay_) {
        relay_->stop();
    }

    ready_ = false;
    running_ = false;
    if (platformWatcher_.joinable()) {
        platformWatcher_.join();
    }
}

void WebServer::shutdown() {
    pad_.drawClear();
    pad_.deactivateOverlay();
    stop();
}

void WebServer::stop() {
    if (!running_.exchange(false)) return;
    if (loop_) {
        loop_->defer([this]() {
            if (closeApp_) {
                closeApp_();
            }
            listenSocket_ = nullptr;
        });
    }
}
