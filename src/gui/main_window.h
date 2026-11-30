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
#include <shellapi.h>

#include "gui/session.h"
#include "platform/windows/win_helpers.h"

#include <optional>
#include <string>
#include <vector>

#include "qrcodegen.hpp"

class MainWindow {
public:
    static constexpr const wchar_t* kClassName = L"RemotePadMainWindow";

    explicit MainWindow(HINSTANCE instance);
    ~MainWindow();

    MainWindow(const MainWindow&) = delete;
    MainWindow& operator=(const MainWindow&) = delete;

    bool create(int nCmdShow);

private:
    // Colours follow the Windows 11 light/dark palette and the system accent.
    struct Palette {
        COLORREF background;
        COLORREF card;
        COLORREF cardBorder;
        COLORREF input;
        COLORREF text;
        COLORREF textSecondary;
        COLORREF button;
        COLORREF buttonBorder;
        COLORREF buttonDisabledText;
        COLORREF previewBackground;
        COLORREF accentTint;
    };

    // One row of the target list: a whole monitor, or a window.
    struct ListEntry {
        bool isMonitor = false;
        HWND hwnd = nullptr;
        int monitor = -1; // index into monitors_, -1 when unknown
        std::wstring title;
    };

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT handleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void onCreate();
    void onCommand(int id, int notification);
    void onDpiChanged(UINT newDpi, const RECT* suggested);
    void onTimer();

    int scale(int value) const;
    void applyTheme();
    void applyFonts();
    void layoutControls();
    void layoutSegments();
    void createSegments();

    void refreshAll();
    void rebuildEntries();
    void populateList(int preferredEntry);
    bool isVisible(const ListEntry& entry) const;
    int selectedEntry() const;
    winhelpers::Target targetFor(const ListEntry& entry) const;
    void setFilter(int monitorIndex);
    void setConnection(bool internet);
    void selectWindowByHandle(HWND target);
    void startPicking();
    void stopPicking(const wchar_t* message);
    void startSession();
    void stopSession();
    void copyUrl();
    void onSessionEnded();
    void updateUi(const wchar_t* statusOverride = nullptr);
    void updatePreview();

    void paintSurface(HDC hdc);
    void paintCard(HDC hdc, const RECT& rect);
    void paintHeader(HDC hdc);
    void paintPreview(HDC hdc);
    void paintQr(HDC hdc);
    RECT githubRect() const;
    void openProjectPage() const;
    void drawButton(DRAWITEMSTRUCT* item);
    void drawListItem(DRAWITEMSTRUCT* item);
    RECT previewRect() const;
    RECT qrRect() const;
    RECT cardRect(int index) const;

    void addTrayIcon();
    void removeTrayIcon();
    void showTrayMenu();
    void restoreFromTray();
    void exitApplication();

    std::optional<int> readPort(std::wstring& error) const;
    std::string urlUtf8() const;

    HINSTANCE instance_;
    HWND hwnd_ = nullptr;
    HWND targetList_ = nullptr;
    HWND targetLabel_ = nullptr;
    HWND previewLabel_ = nullptr;
    HWND sessionLabel_ = nullptr;
    HWND accessLabel_ = nullptr;
    HWND refreshButton_ = nullptr;
    HWND pickButton_ = nullptr;
    HWND portLabel_ = nullptr;
    HWND portEdit_ = nullptr;
    HWND startButton_ = nullptr;
    HWND modeLanButton_ = nullptr;      // LAN: tablets on the same network
    HWND modeInternetButton_ = nullptr; // Internet: through the relay
    HWND statusLabel_ = nullptr;
    HWND urlLabel_ = nullptr;
    HWND urlEdit_ = nullptr;
    HWND copyButton_ = nullptr;
    HWND clearButton_ = nullptr;
    HWND qrCaption_ = nullptr;
    HWND hintLabel_ = nullptr;
    std::vector<HWND> segmentButtons_; // "All" first, then one per monitor

    HFONT bodyFont_ = nullptr;
    HFONT semiboldFont_ = nullptr;
    HFONT titleFont_ = nullptr;
    HFONT captionFont_ = nullptr;
    HBRUSH backgroundBrush_ = nullptr;
    HBRUSH cardBrush_ = nullptr;
    HBRUSH inputBrush_ = nullptr;
    HICON logo_ = nullptr;
    COLORREF accent_ = RGB(0, 95, 184);
    bool dark_ = false;
    Palette palette_{};
    UINT dpi_ = 96;

    std::vector<winhelpers::MonitorEntry> monitors_;
    std::vector<ListEntry> entries_;
    int filter_ = -1;
    bool internet_ = false; // connection choice: false = LAN, true = Internet relay

    HBITMAP previewBitmap_ = nullptr;
    int previewWidth_ = 0;
    int previewHeight_ = 0;

    Session session_;
    std::string lanIp_;
    std::optional<qrcodegen::QrCode> qr_;

    bool picking_ = false;
    bool pickWasDown_ = false;
    bool exiting_ = false;
    bool trayAdded_ = false;
    NOTIFYICONDATAW trayData_{};
};
