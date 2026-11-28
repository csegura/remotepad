#include "platform/windows/win_helpers.h"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <cstdint>
#include <sstream>

namespace fs = std::filesystem;

namespace winhelpers {

std::string wideToUtf8(const std::wstring& value) {
    if (value.empty()) {
        return "";
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) {
        return "";
    }
    std::string utf8(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, utf8.data(), size, nullptr, nullptr);
    utf8.pop_back();
    return utf8;
}

std::wstring wideFromUtf8(const std::string& value) {
    if (value.empty()) {
        return L"";
    }
    const int size = MultiByteToWideChar(CP_UTF8, 0, value.c_str(), -1, nullptr, 0);
    if (size <= 1) {
        return L"";
    }
    std::wstring wide(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.c_str(), -1, wide.data(), size);
    wide.pop_back();
    return wide;
}

std::wstring getExecutablePathW() {
    std::wstring path(MAX_PATH, L'\0');
    DWORD len = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    while (len >= path.size() - 1) {
        path.resize(path.size() * 2);
        len = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    }
    path.resize(len);
    return path;
}

fs::path resolveStaticDir() {
    const fs::path exePath(getExecutablePathW());
    const fs::path exeDir = exePath.parent_path();

    const std::vector<fs::path> candidates = {
        fs::current_path() / "client",
        exeDir / "client",
        exeDir / ".." / "client",
        exeDir / ".." / ".." / "client",
        exeDir / ".." / ".." / ".." / "client",
    };

    for (const auto& candidate : candidates) {
        std::error_code ec;
        if (fs::exists(candidate / "index.html", ec) && !ec) {
            const fs::path canonical = fs::weakly_canonical(candidate, ec);
            if (!ec && !canonical.empty()) {
                return canonical;
            }
            return candidate;
        }
    }

    return fs::current_path() / "client";
}

std::string formatHwnd(HWND hwnd) {
    std::ostringstream ss;
    ss << "0x" << std::hex << std::uppercase << reinterpret_cast<std::uintptr_t>(hwnd);
    return ss.str();
}

std::vector<WindowEntry> collectSelectableWindows() {
    std::vector<WindowEntry> windows;
    EnumWindows([](HWND hwnd, LPARAM lparam) -> BOOL {
        if (!IsWindowVisible(hwnd)) {
            return TRUE;
        }
        if (GetWindow(hwnd, GW_OWNER) != nullptr) {
            return TRUE;
        }

        const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if ((exStyle & WS_EX_TOOLWINDOW) != 0) {
            return TRUE;
        }

        wchar_t titleW[512]{};
        GetWindowTextW(hwnd, titleW, 512);
        std::wstring title(titleW);
        if (title.empty()) {
            return TRUE;
        }

        wchar_t classW[256]{};
        GetClassNameW(hwnd, classW, 256);

        auto* out = reinterpret_cast<std::vector<WindowEntry>*>(lparam);
        out->push_back(WindowEntry{
            .hwnd = hwnd,
            .title = wideToUtf8(title),
            .className = wideToUtf8(classW),
        });
        return TRUE;
    }, reinterpret_cast<LPARAM>(&windows));
    return windows;
}

std::vector<MonitorEntry> enumerateMonitors() {
    std::vector<MonitorEntry> monitors;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, LPRECT, LPARAM lparam) -> BOOL {
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (GetMonitorInfoW(monitor, &info)) {
            auto* out = reinterpret_cast<std::vector<MonitorEntry>*>(lparam);
            out->push_back(MonitorEntry{
                .handle = monitor,
                .rect = info.rcMonitor,
                .primary = (info.dwFlags & MONITORINFOF_PRIMARY) != 0,
                .name = "",
            });
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&monitors));

    std::sort(monitors.begin(), monitors.end(), [](const MonitorEntry& a, const MonitorEntry& b) {
        if (a.rect.left != b.rect.left) return a.rect.left < b.rect.left;
        return a.rect.top < b.rect.top;
    });
    for (size_t i = 0; i < monitors.size(); ++i) {
        monitors[i].name = "Monitor " + std::to_string(i + 1);
    }
    return monitors;
}

std::string getLanIp() {
    std::string ip = "localhost";
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        return ip;
    }

    char hostname[256]{};
    if (gethostname(hostname, sizeof(hostname)) == 0) {
        struct addrinfo hints{}, *result = nullptr;
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        if (getaddrinfo(hostname, nullptr, &hints, &result) == 0 && result) {
            std::string fallback;
            for (auto* rp = result; rp; rp = rp->ai_next) {
                auto* sin = reinterpret_cast<struct sockaddr_in*>(rp->ai_addr);
                char buf[64]{};
                inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf));
                uint32_t addr = ntohl(sin->sin_addr.s_addr);
                if (addr == 0x7F000001) continue; // loopback
                bool isLan = (addr >> 24 == 192 && (addr >> 16 & 0xFF) == 168)
                          || (addr >> 24 == 10)
                          || (addr >> 24 == 172 && (addr >> 16 & 0xF0) == 16);
                if (isLan) {
                    ip = buf;
                    break;
                }
                if (fallback.empty()) fallback = buf;
            }
            if (ip == "localhost" && !fallback.empty()) ip = fallback;
            freeaddrinfo(result);
        }
    }
    WSACleanup();
    return ip;
}

} // namespace winhelpers
