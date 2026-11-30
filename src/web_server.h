#pragma once

#include "relay_client.h"
#include "remote_pad.h"
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>

// Forward declarations - avoid including uWS headers here
struct us_listen_socket_t;
namespace uWS {
class Loop;
}

class WebServer {
public:
    WebServer(int port, const std::string& staticDir, RemotePad& pad);

    // Also accept tablets through the Internet relay. Call before run().
    void enableRelay(const RelayConfig& config);

    // URL for the tablet when the relay is enabled, empty otherwise
    std::string relayTabletUrl() const;

    // Start the server (runs the uWS event loop)
    void run();

    // Graceful shutdown: clear overlay draws, then stop the server
    void shutdown();

    // Stop the server (close all sockets)
    void stop();

    // True once the socket is listening and the loop is ready to accept stop()
    bool isReady() const { return ready_.load(); }

private:
    void watchPlatform();
    void processPlatformEvents();
    static std::string getMimeType(const std::string& path);
    static std::string readFile(const std::string& path);

    int port_;
    std::string staticDir_;
    RemotePad& pad_;
    struct us_listen_socket_t* listenSocket_ = nullptr;
    uWS::Loop* loop_ = nullptr;
    std::string instanceId_;
    std::function<void(std::string_view)> broadcast_;
    std::atomic<bool> running_{false};
    std::atomic<bool> ready_{false};
    std::unique_ptr<RelayClient> relay_;
    std::thread platformWatcher_;
    std::function<void()> closeApp_;
};
