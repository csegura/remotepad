#pragma once

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <memory>
#include <string>
#include <thread>

#include "platform/windows/win_helpers.h"

class RemotePad;
class WebServer;
class WinOverlay;

// Runs the overlay and the HTTP/WebSocket server in this process, on a worker
// thread. Replaces the detached "--run" child process used by remotepad.exe.
class Session {
public:
    Session();
    ~Session();

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    enum class StartError { None, AlreadyRunning, WindowGone, OverlayFailed, PortBusy, Timeout };

    // Starts the session. internet=false serves the LAN only; internet=true also connects
    // to the Internet relay (internetRelayUrl). Blocks until the port is listening or startup fails.
    // On exit (including a hotkey quit) the worker posts endedMessage to notifyWindow.
    bool start(const winhelpers::Target& target, int port, bool internet, HWND notifyWindow,
               UINT endedMessage, StartError& error);

    // Stops the session and joins the worker. Safe to call repeatedly.
    // The worker clears the drawings and removes the overlay before it ends.
    void stop();

    // Clears the drawings on the overlay and on the connected tablets.
    void clearDrawings();

    bool isRunning() const { return running_.load(); }
    int port() const { return port_; }

    // Tablet URL through the Internet relay; empty when the relay is not configured.
    std::string relayUrl() const;

private:
    WinOverlay* overlay_ = nullptr; // owned by pad_
    std::unique_ptr<RemotePad> pad_;
    std::unique_ptr<WebServer> server_;
    std::thread worker_;
    std::atomic<bool> running_{false};
    std::atomic<bool> finished_{false};
    int port_ = 0;
};
