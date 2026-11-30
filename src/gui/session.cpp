#include "gui/session.h"

#include "app_config.h"
#include "platform/windows/win_helpers.h"
#include "platform/windows/win_overlay.h"
#include "platform/windows/win_screen_capture.h"
#include "remote_pad.h"
#include "web_server.h"

#include <chrono>

using namespace std::chrono_literals;

Session::Session() = default;

Session::~Session() {
    stop();
}

bool Session::start(const winhelpers::Target& target, int port, bool internet, HWND notifyWindow,
                    UINT endedMessage, StartError& error) {
    if (running_.load()) {
        error = StartError::AlreadyRunning;
        return false;
    }
    if (!target.isMonitor && !IsWindow(target.hwnd)) {
        error = StartError::WindowGone;
        return false;
    }

    stop();

    AppConfig config = loadConfig();
    config.port = port;
    // The LAN choice ignores any relay settings; the Internet choice uses RELAY_URL or the default relay.
    config.relayUrl = internet ? internetRelayUrl(config) : std::string();

    std::unique_ptr<WinOverlay> overlay;
    std::unique_ptr<platform::IScreenCapture> capture;
    if (target.isMonitor) {
        overlay = std::make_unique<WinOverlay>(target.rect, target.name);
        capture = std::make_unique<WinScreenCapture>(target.rect);
    } else {
        overlay = std::make_unique<WinOverlay>(target.hwnd);
        capture = std::make_unique<WinScreenCapture>(target.hwnd);
    }
    overlay_ = overlay.get();
    pad_ = std::make_unique<RemotePad>(std::move(overlay), std::move(capture), config);
    if (!pad_->init()) {
        overlay_ = nullptr;
        pad_.reset();
        error = StartError::OverlayFailed;
        return false;
    }

    const std::string staticDir = winhelpers::resolveStaticDir().string();
    server_ = std::make_unique<WebServer>(port, staticDir, *pad_);
    ensureRelayIdentity(config);
    if (config.relayEnabled()) {
        server_->enableRelay({config.relayUrl, config.relayRoom, config.relaySecret});
    }
    port_ = port;
    finished_ = false;
    running_ = true;

    WebServer* server = server_.get();
    RemotePad* pad = pad_.get();
    worker_ = std::thread([this, server, pad, notifyWindow, endedMessage]() {
        server->run();
        pad->drawClear();
        pad->deactivateOverlay();
        finished_ = true;
        running_ = false;
        PostMessageW(notifyWindow, endedMessage, 0, 0);
    });

    // WebServer::stop() only works once the loop exists, so wait for readiness
    // (or for an early failure such as a port already in use).
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!server->isReady() && !finished_.load() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(10ms);
    }

    if (!server->isReady()) {
        error = finished_.load() ? StartError::PortBusy : StartError::Timeout;
        stop();
        return false;
    }

    return true;
}

void Session::stop() {
    if (server_ && server_->isReady()) {
        server_->stop();
    }
    if (worker_.joinable()) {
        worker_.join();
    }
    server_.reset();
    overlay_ = nullptr;
    pad_.reset();
    running_ = false;
}

std::string Session::relayUrl() const {
    return server_ ? server_->relayTabletUrl() : "";
}

void Session::clearDrawings() {
    // Queued, not applied here: the server loop clears the overlay and notifies the tablets.
    if (running_.load() && overlay_) {
        overlay_->requestAction(platform::OverlayAction::Clear);
    }
}
