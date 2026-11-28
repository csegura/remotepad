#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <filesystem>
#include <string>
#include <vector>

namespace winhelpers {

struct WindowEntry {
    HWND hwnd = nullptr;
    std::string title;
    std::string className;
};

// What the overlay draws on and the capture reads from: a window or a whole monitor.
struct Target {
    bool isMonitor = false;
    HWND hwnd = nullptr;   // valid when !isMonitor
    RECT rect{};           // screen rectangle (window bounds or monitor bounds)
    std::string name;
};

struct MonitorEntry {
    HMONITOR handle = nullptr;
    RECT rect{};
    bool primary = false;
    std::string name; // "Monitor 1", "Monitor 2", ... ordered left to right
};

std::string wideToUtf8(const std::wstring& value);
std::wstring wideFromUtf8(const std::string& value);
std::wstring getExecutablePathW();
std::filesystem::path resolveStaticDir();
std::string formatHwnd(HWND hwnd);

// Top-level, visible, titled windows that can be used as overlay target.
std::vector<WindowEntry> collectSelectableWindows();

// Monitors ordered left to right, then top to bottom.
std::vector<MonitorEntry> enumerateMonitors();

// Local LAN IPv4 (prefers 192.168/10/172.16-31, skips loopback). Falls back to "localhost".
std::string getLanIp();

} // namespace winhelpers
