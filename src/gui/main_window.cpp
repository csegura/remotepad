#include "gui/main_window.h"

#include "app_config.h"
#include "gui/strings.h"
#include "platform/windows/win_helpers.h"

#include <dwmapi.h>

#include <algorithm>
#include <cstring>
#include <exception>
#include <vector>
#include <wchar.h>

#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002
#endif
#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif

namespace {

// Layout in DIP (96 dpi), scaled at runtime.
constexpr int kClientWidth = 760;
constexpr int kClientHeight = 600;
constexpr int kCardRadius = 12;
constexpr int kButtonRadius = 6;
constexpr int kListRowHeight = 36;
constexpr int kMaxSegments = 5; // "All" + up to four monitors

constexpr WORD kAppIconId = 1; // IDI_REMOTEPAD in remotepad.rc
constexpr UINT kMsgTray = WM_APP + 2;
constexpr UINT kMsgSessionEnded = WM_APP + 1;
constexpr UINT_PTR kPickTimerId = 1;
constexpr UINT kTrayUid = 1;

constexpr int kIdTargetList = 101;
constexpr int kIdRefresh = 102;
constexpr int kIdPick = 103;
constexpr int kIdStart = 105;
constexpr int kIdCopy = 107;
constexpr int kIdClear = 108;
constexpr int kIdModeLan = 110;
constexpr int kIdModeInternet = 111;
constexpr const wchar_t kProjectUrl[] = L"https://github.com/csegura/remotepad";
constexpr int kIdSegBase = 300;
constexpr int kIdMenuShow = 201;
constexpr int kIdMenuStop = 202;
constexpr int kIdMenuExit = 203;

const wchar_t kThemeKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";

COLORREF blend(COLORREF a, COLORREF b, double t) {
    auto mix = [t](BYTE x, BYTE y) { return static_cast<BYTE>(x * (1.0 - t) + y * t + 0.5); };
    return RGB(mix(GetRValue(a), GetRValue(b)), mix(GetGValue(a), GetGValue(b)), mix(GetBValue(a), GetBValue(b)));
}

HWND makeChild(HWND parent, HINSTANCE instance, const wchar_t* cls, const wchar_t* text,
               DWORD style, DWORD exStyle, int id) {
    return CreateWindowExW(exStyle, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0,
                           parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
}

void showError(HWND owner, const std::wstring& message) {
    MessageBoxW(owner, message.c_str(), L"RemotePad", MB_OK | MB_ICONWARNING);
}

// Segoe UI Variable is the Windows 11 UI face; fall back to Segoe UI when it is missing.
std::wstring pickFace(const wchar_t* preferred) {
    HFONT font = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH | FF_DONTCARE, preferred);
    HDC dc = GetDC(nullptr);
    HGDIOBJ old = SelectObject(dc, font);
    wchar_t face[LF_FACESIZE]{};
    GetTextFaceW(dc, LF_FACESIZE, face);
    SelectObject(dc, old);
    ReleaseDC(nullptr, dc);
    DeleteObject(font);
    return std::wcscmp(face, preferred) == 0 ? std::wstring(preferred) : std::wstring(L"Segoe UI");
}

HFONT createFont(const std::wstring& face, int dpi, int pointSize, int weight) {
    return CreateFontW(-MulDiv(pointSize, dpi, 72), 0, 0, 0, weight, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, face.c_str());
}

// Thumbnail of a source bitmap, letterboxed into a box (keeps aspect ratio).
HBITMAP makeThumbnail(HDC screen, HDC source, int w, int h, int boxW, int boxH, int& outW, int& outH) {
    const double fit = std::min(static_cast<double>(boxW) / w, static_cast<double>(boxH) / h);
    outW = std::max(1, static_cast<int>(w * fit));
    outH = std::max(1, static_cast<int>(h * fit));

    HDC dst = CreateCompatibleDC(screen);
    HBITMAP thumb = CreateCompatibleBitmap(screen, outW, outH);
    HGDIOBJ old = SelectObject(dst, thumb);
    SetStretchBltMode(dst, HALFTONE);
    SetBrushOrgEx(dst, 0, 0, nullptr);
    StretchBlt(dst, 0, 0, outW, outH, source, 0, 0, w, h, SRCCOPY);
    SelectObject(dst, old);
    DeleteDC(dst);
    return thumb;
}

} // namespace

MainWindow::MainWindow(HINSTANCE instance) : instance_(instance) {}

MainWindow::~MainWindow() {
    if (previewBitmap_) DeleteObject(previewBitmap_);
    if (bodyFont_) DeleteObject(bodyFont_);
    if (semiboldFont_) DeleteObject(semiboldFont_);
    if (titleFont_) DeleteObject(titleFont_);
    if (captionFont_) DeleteObject(captionFont_);
    if (backgroundBrush_) DeleteObject(backgroundBrush_);
    if (cardBrush_) DeleteObject(cardBrush_);
    if (inputBrush_) DeleteObject(inputBrush_);
}

bool MainWindow::create(int nCmdShow) {
    logo_ = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(kAppIconId), IMAGE_ICON,
                                          64, 64, LR_SHARED));

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &MainWindow::wndProc;
    wc.hInstance = instance_;
    wc.hIcon = LoadIconW(instance_, MAKEINTRESOURCEW(kAppIconId));
    wc.hIconSm = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(kAppIconId), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                               LR_DEFAULTCOLOR));
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); // IDC_ARROW
    wc.hbrBackground = nullptr; // the whole client is painted in WM_PAINT
    wc.lpszClassName = kClassName;
    if (!RegisterClassExW(&wc)) {
        return false;
    }

    dpi_ = GetDpiForSystem();
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT rc{0, 0, scale(kClientWidth), scale(kClientHeight)};
    AdjustWindowRectExForDpi(&rc, style, FALSE, 0, dpi_);

    hwnd_ = CreateWindowExW(0, kClassName, L"RemotePad", style,
                            CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
                            nullptr, nullptr, instance_, this);
    if (!hwnd_) {
        return false;
    }

    ShowWindow(hwnd_, nCmdShow);
    UpdateWindow(hwnd_);
    return true;
}

LRESULT CALLBACK MainWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    MainWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<MainWindow*>(cs->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self) {
        return self->handleMessage(msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT MainWindow::handleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        onCreate();
        return 0;

    case WM_ERASEBKGND:
        return 1; // WM_PAINT paints everything

    case WM_COMMAND:
        onCommand(LOWORD(wParam), HIWORD(wParam));
        return 0;

    case WM_DPICHANGED:
        onDpiChanged(HIWORD(wParam), reinterpret_cast<const RECT*>(lParam));
        return 0;

    case WM_SETTINGCHANGE:
        if (lParam && std::wcscmp(reinterpret_cast<const wchar_t*>(lParam), L"ImmersiveColorSet") == 0) {
            applyTheme();
            InvalidateRect(hwnd_, nullptr, TRUE);
        }
        return 0;

    case WM_DISPLAYCHANGE:
        refreshAll();
        updateUi();
        return 0;

    case WM_TIMER:
        if (wParam == kPickTimerId) {
            onTimer();
        }
        return 0;

    case WM_MEASUREITEM: {
        auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
        if (mis->CtlType == ODT_LISTBOX) {
            mis->itemHeight = static_cast<UINT>(scale(kListRowHeight));
        }
        return TRUE;
    }

    case WM_DRAWITEM: {
        auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
        if (dis->CtlType == ODT_BUTTON) {
            drawButton(dis);
        } else if (dis->CtlType == ODT_LISTBOX) {
            drawListItem(dis);
        }
        return TRUE;
    }

    case WM_CTLCOLORSTATIC: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        const HWND ctl = reinterpret_cast<HWND>(lParam);
        COLORREF color = palette_.text;
        if (ctl == statusLabel_) {
            color = session_.isRunning() ? (dark_ ? RGB(110, 220, 140) : RGB(22, 130, 66)) : palette_.textSecondary;
        } else if (ctl == portLabel_ || ctl == urlLabel_ || ctl == qrCaption_ || ctl == hintLabel_) {
            color = palette_.textSecondary;
        }
        // Labels sit on cards; WS_CLIPCHILDREN leaves their area unpainted, so fill it with the card colour.
        SetBkColor(hdc, palette_.card);
        SetBkMode(hdc, OPAQUE);
        SetTextColor(hdc, color);
        return reinterpret_cast<LRESULT>(cardBrush_);
    }

    case WM_CTLCOLOREDIT: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetBkColor(hdc, palette_.input);
        SetTextColor(hdc, palette_.text);
        return reinterpret_cast<LRESULT>(inputBrush_);
    }

    case WM_CTLCOLORLISTBOX: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetBkColor(hdc, palette_.card);
        SetTextColor(hdc, palette_.text);
        return reinterpret_cast<LRESULT>(cardBrush_);
    }

    case WM_LBUTTONUP: {
        POINT pt{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
        const RECT link = githubRect();
        if (PtInRect(&link, pt)) {
            openProjectPage();
        }
        return 0;
    }

    case WM_SETCURSOR: {
        POINT pt{};
        GetCursorPos(&pt);
        ScreenToClient(hwnd_, &pt);
        const RECT link = githubRect();
        if (LOWORD(lParam) == HTCLIENT && PtInRect(&link, pt)) {
            SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32649))); // IDC_HAND
            return TRUE;
        }
        break;
    }

    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) {
            ShowWindow(hwnd_, SW_HIDE); // minimize to the notification area
        }
        return 0;

    case WM_CLOSE:
        if (!exiting_) {
            ShowWindow(hwnd_, SW_HIDE);
            return 0;
        }
        break;

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd_, &ps);
        paintSurface(hdc);
        for (int i = 0; i < 4; ++i) {
            paintCard(hdc, cardRect(i));
        }
        paintHeader(hdc);
        paintPreview(hdc);
        paintQr(hdc);
        EndPaint(hwnd_, &ps);
        return 0;
    }

    case kMsgSessionEnded:
        onSessionEnded();
        return 0;

    case kMsgTray:
        if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK) {
            restoreFromTray();
        } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
            showTrayMenu();
        }
        return 0;

    case WM_DESTROY:
        session_.stop();
        removeTrayIcon();
        PostQuitMessage(0);
        return 0;

    case WM_NCDESTROY:
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
        break;

    default:
        break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

void MainWindow::onCreate() {
    dpi_ = GetDpiForWindow(hwnd_);
    applyTheme();

    targetLabel_ = makeChild(hwnd_, instance_, L"STATIC", ui::text(ui::Str::Destination), 0, 0, 0);
    targetList_ = makeChild(hwnd_, instance_, L"LISTBOX", L"",
                            LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_BORDER | WS_TABSTOP,
                            0, kIdTargetList);
    previewLabel_ = makeChild(hwnd_, instance_, L"STATIC", ui::text(ui::Str::Preview), 0, 0, 0);
    refreshButton_ = makeChild(hwnd_, instance_, L"BUTTON", ui::text(ui::Str::Refresh),
                               BS_OWNERDRAW | WS_TABSTOP, 0, kIdRefresh);
    pickButton_ = makeChild(hwnd_, instance_, L"BUTTON", ui::text(ui::Str::PickByClick),
                            BS_OWNERDRAW | WS_TABSTOP, 0, kIdPick);

    sessionLabel_ = makeChild(hwnd_, instance_, L"STATIC", ui::text(ui::Str::Session), 0, 0, 0);
    portLabel_ = makeChild(hwnd_, instance_, L"STATIC", ui::text(ui::Str::Port), 0, 0, 0);
    portEdit_ = makeChild(hwnd_, instance_, L"EDIT", L"",
                          ES_NUMBER | ES_LEFT | WS_BORDER | WS_TABSTOP, 0, 0);
    SetWindowTextW(portEdit_, std::to_wstring(loadConfig().port).c_str());
    modeLanButton_ = makeChild(hwnd_, instance_, L"BUTTON", ui::text(ui::Str::ModeLan),
                               BS_OWNERDRAW | WS_TABSTOP, 0, kIdModeLan);
    modeInternetButton_ = makeChild(hwnd_, instance_, L"BUTTON", ui::text(ui::Str::ModeInternet),
                                    BS_OWNERDRAW | WS_TABSTOP, 0, kIdModeInternet);

    startButton_ = makeChild(hwnd_, instance_, L"BUTTON", ui::text(ui::Str::Start),
                             BS_OWNERDRAW | WS_TABSTOP, 0, kIdStart);

    statusLabel_ = makeChild(hwnd_, instance_, L"STATIC", L"", 0, 0, 0);
    urlLabel_ = makeChild(hwnd_, instance_, L"STATIC", ui::text(ui::Str::TabletUrl), 0, 0, 0);
    urlEdit_ = makeChild(hwnd_, instance_, L"EDIT", L"",
                         ES_READONLY | ES_LEFT | WS_BORDER | WS_TABSTOP, 0, 0);
    copyButton_ = makeChild(hwnd_, instance_, L"BUTTON", ui::text(ui::Str::Copy),
                            BS_OWNERDRAW | WS_TABSTOP, 0, kIdCopy);

    accessLabel_ = makeChild(hwnd_, instance_, L"STATIC", ui::text(ui::Str::AccessTablet), 0, 0, 0);
    qrCaption_ = makeChild(hwnd_, instance_, L"STATIC", ui::text(ui::Str::QrCaption),
                           0, 0, 0);
    clearButton_ = makeChild(hwnd_, instance_, L"BUTTON", ui::text(ui::Str::ClearDrawings),
                             BS_OWNERDRAW | WS_TABSTOP, 0, kIdClear);
    hintLabel_ = makeChild(hwnd_, instance_, L"STATIC",
                           ui::text(ui::Str::Hint),
                           0, 0, 0);

    createSegments();
    applyFonts();
    layoutControls();
    refreshAll();
    updateUi();
    addTrayIcon();
}

void MainWindow::createSegments() {
    for (HWND button : segmentButtons_) {
        DestroyWindow(button);
    }
    segmentButtons_.clear();

    monitors_ = winhelpers::enumerateMonitors();
    const int slots = 1 + static_cast<int>(std::min<size_t>(monitors_.size(), kMaxSegments - 1));
    for (int slot = 0; slot < slots; ++slot) {
        const std::wstring label = slot == 0
            ? std::wstring(ui::text(ui::Str::All))
            : winhelpers::wideFromUtf8(monitors_[slot - 1].name);
        HWND button = makeChild(hwnd_, instance_, L"BUTTON", label.c_str(),
                                BS_OWNERDRAW | WS_TABSTOP, 0, kIdSegBase + slot);
        segmentButtons_.push_back(button);
    }
    applyFonts();
    layoutSegments();
}

void MainWindow::onCommand(int id, int notification) {
    if (id >= kIdSegBase && id < kIdSegBase + kMaxSegments) {
        if (notification == BN_CLICKED) {
            setFilter(id - kIdSegBase - 1);
        }
        return;
    }

    switch (id) {
    case kIdTargetList:
        if (notification == LBN_SELCHANGE) {
            updatePreview();
        }
        break;
    case kIdRefresh:
        refreshAll();
        break;
    case kIdPick:
        startPicking();
        break;
    case kIdStart:
        // One button: starts the session, or stops it while it runs.
        if (session_.isRunning()) {
            stopSession();
        } else {
            startSession();
        }
        break;
    case kIdMenuStop:
        stopSession();
        break;
    case kIdCopy:
        copyUrl();
        break;
    case kIdClear:
        session_.clearDrawings();
        break;
    case kIdModeLan:
        setConnection(false);
        break;
    case kIdModeInternet:
        setConnection(true);
        break;
    case kIdMenuShow:
        restoreFromTray();
        break;
    case kIdMenuExit:
        exitApplication();
        break;
    default:
        break;
    }
}

void MainWindow::onDpiChanged(UINT newDpi, const RECT* suggested) {
    dpi_ = newDpi;
    SetWindowPos(hwnd_, nullptr, suggested->left, suggested->top,
                 suggested->right - suggested->left, suggested->bottom - suggested->top,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    applyFonts();
    layoutControls();
    InvalidateRect(hwnd_, nullptr, TRUE);
}

int MainWindow::scale(int value) const {
    return MulDiv(value, static_cast<int>(dpi_), 96);
}

void MainWindow::applyTheme() {
    // Light or dark app mode from the personalization settings.
    DWORD appsUseLight = 1;
    DWORD size = sizeof(appsUseLight);
    dark_ = false;
    if (RegGetValueW(HKEY_CURRENT_USER, kThemeKey, L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr,
                     &appsUseLight, &size) == ERROR_SUCCESS) {
        dark_ = appsUseLight == 0;
    }

    // System accent colour (ARGB).
    DWORD colorization = 0;
    BOOL opaque = FALSE;
    if (SUCCEEDED(DwmGetColorizationColor(&colorization, &opaque))) {
        accent_ = RGB((colorization >> 16) & 0xFF, (colorization >> 8) & 0xFF, colorization & 0xFF);
    }

    if (dark_) {
        palette_ = Palette{
            /*background*/ RGB(32, 32, 32),
            /*card*/ RGB(43, 43, 43),
            /*cardBorder*/ RGB(58, 58, 58),
            /*input*/ RGB(30, 30, 30),
            /*text*/ RGB(255, 255, 255),
            /*textSecondary*/ RGB(196, 196, 196),
            /*button*/ RGB(55, 55, 55),
            /*buttonBorder*/ RGB(70, 70, 70),
            /*buttonDisabledText*/ RGB(120, 120, 120),
            /*previewBackground*/ RGB(24, 24, 24),
            /*accentTint*/ blend(accent_, RGB(43, 43, 43), 0.62),
        };
    } else {
        palette_ = Palette{
            /*background*/ RGB(243, 243, 243),
            /*card*/ RGB(255, 255, 255),
            /*cardBorder*/ RGB(230, 230, 230),
            /*input*/ RGB(255, 255, 255),
            /*text*/ RGB(27, 27, 27),
            /*textSecondary*/ RGB(96, 96, 96),
            /*button*/ RGB(251, 251, 251),
            /*buttonBorder*/ RGB(218, 218, 218),
            /*buttonDisabledText*/ RGB(160, 160, 160),
            /*previewBackground*/ RGB(240, 240, 240),
            /*accentTint*/ blend(accent_, RGB(255, 255, 255), 0.80),
        };
    }

    if (backgroundBrush_) DeleteObject(backgroundBrush_);
    if (cardBrush_) DeleteObject(cardBrush_);
    if (inputBrush_) DeleteObject(inputBrush_);
    backgroundBrush_ = CreateSolidBrush(palette_.background);
    cardBrush_ = CreateSolidBrush(palette_.card);
    inputBrush_ = CreateSolidBrush(palette_.input);

    if (hwnd_) {
        BOOL darkFlag = dark_ ? TRUE : FALSE;
        DwmSetWindowAttribute(hwnd_, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkFlag, sizeof(darkFlag));
        DWORD corners = 2; // DWMWCP_ROUND
        DwmSetWindowAttribute(hwnd_, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
    }
}

void MainWindow::applyFonts() {
    const int dpi = static_cast<int>(dpi_);
    const std::wstring face = pickFace(L"Segoe UI Variable Text");
    const std::wstring displayFace = pickFace(L"Segoe UI Variable Display");

    HFONT body = createFont(face, dpi, 10, FW_NORMAL);
    HFONT semibold = createFont(face, dpi, 10, FW_SEMIBOLD);
    HFONT title = createFont(displayFace, dpi, 20, FW_SEMIBOLD);
    HFONT caption = createFont(face, dpi, 9, FW_NORMAL);

    EnumChildWindows(hwnd_, [](HWND child, LPARAM font) -> BOOL {
        SendMessageW(child, WM_SETFONT, static_cast<WPARAM>(font), TRUE);
        return TRUE;
    }, reinterpret_cast<LPARAM>(body));
    for (HWND label : {targetLabel_, previewLabel_, sessionLabel_, accessLabel_}) {
        SendMessageW(label, WM_SETFONT, reinterpret_cast<WPARAM>(semibold), TRUE);
    }
    SendMessageW(qrCaption_, WM_SETFONT, reinterpret_cast<WPARAM>(caption), TRUE);
    SendMessageW(hintLabel_, WM_SETFONT, reinterpret_cast<WPARAM>(caption), TRUE);

    if (bodyFont_) DeleteObject(bodyFont_);
    if (semiboldFont_) DeleteObject(semiboldFont_);
    if (titleFont_) DeleteObject(titleFont_);
    if (captionFont_) DeleteObject(captionFont_);
    bodyFont_ = body;
    semiboldFont_ = semibold;
    titleFont_ = title;
    captionFont_ = caption;
}

RECT MainWindow::cardRect(int index) const {
    struct Dip { int x, y, w, h; };
    static constexpr Dip cards[4] = {
        {16, 96, 340, 276},   // Destino
        {372, 96, 372, 276},  // Vista previa
        {16, 384, 340, 200},  // Sesion
        {372, 384, 372, 200}, // Acceso desde la tablet
    };
    const Dip& c = cards[index];
    return RECT{scale(c.x), scale(c.y), scale(c.x + c.w), scale(c.y + c.h)};
}

void MainWindow::layoutControls() {
    struct Item {
        HWND hwnd;
        int x, y, w, h;
    };
    const Item items[] = {
        {targetLabel_,   32, 108, 308,  20},
        {targetList_,    32, 172, 308, 140},
        {refreshButton_, 32, 322, 150,  30},
        {pickButton_,   190, 322, 150,  30},
        {previewLabel_, 388, 108, 340,  20},
        {sessionLabel_,  32, 398, 308,  20},
        {portLabel_,     32, 434,  60,  20},
        {portEdit_,      96, 430,  88,  26},
        {modeLanButton_,    190, 430,  72,  26},
        {modeInternetButton_, 266, 430, 74, 26},
        {startButton_,   32, 466, 308,  34},
        {statusLabel_,   32, 508, 308,  20},
        {urlLabel_,      32, 534, 308,  18},
        {urlEdit_,       32, 556, 236,  26},
        {copyButton_,   276, 556,  64,  26},
        {accessLabel_,  388, 398, 340,  20},
        {qrCaption_,    554, 426, 174,  44},
        {clearButton_,  554, 474, 174,  30},
        {hintLabel_,    554, 514, 174,  60},
    };
    for (const auto& item : items) {
        MoveWindow(item.hwnd, scale(item.x), scale(item.y), scale(item.w), scale(item.h), TRUE);
    }
    layoutSegments();
}

void MainWindow::layoutSegments() {
    const int count = static_cast<int>(segmentButtons_.size());
    if (count == 0) {
        return;
    }
    const int gap = 6;
    const int width = (308 - gap * (count - 1)) / count;
    for (int i = 0; i < count; ++i) {
        const int x = 32 + i * (width + gap);
        MoveWindow(segmentButtons_[i], scale(x), scale(134), scale(width), scale(28), TRUE);
    }
}

RECT MainWindow::previewRect() const {
    return RECT{scale(388), scale(136), scale(388 + 340), scale(136 + 220)};
}

RECT MainWindow::qrRect() const {
    return RECT{scale(388), scale(426), scale(388 + 150), scale(426 + 150)};
}

void MainWindow::refreshAll() {
    // Keep the selection across a refresh when the same monitor or window is still there.
    const int previous = selectedEntry();
    ListEntry key;
    if (previous >= 0) {
        key = entries_[previous];
    }

    monitors_ = winhelpers::enumerateMonitors();
    if (filter_ >= static_cast<int>(monitors_.size())) {
        filter_ = -1;
    }
    rebuildEntries();

    int preferred = -1;
    for (int i = 0; i < static_cast<int>(entries_.size()) && previous >= 0; ++i) {
        const ListEntry& e = entries_[i];
        if (e.isMonitor == key.isMonitor && (e.isMonitor ? e.monitor == key.monitor : e.hwnd == key.hwnd)) {
            preferred = i;
            break;
        }
    }
    populateList(preferred);
    updatePreview();
    for (HWND button : segmentButtons_) {
        InvalidateRect(button, nullptr, TRUE);
    }
}

void MainWindow::rebuildEntries() {
    entries_.clear();

    for (int i = 0; i < static_cast<int>(monitors_.size()); ++i) {
        ListEntry entry;
        entry.isMonitor = true;
        entry.monitor = i;
        entries_.push_back(entry);
    }

    for (const auto& window : winhelpers::collectSelectableWindows()) {
        if (window.hwnd == hwnd_) {
            continue;
        }
        ListEntry entry;
        entry.hwnd = window.hwnd;
        entry.title = winhelpers::wideFromUtf8(window.title);
        HMONITOR handle = MonitorFromWindow(window.hwnd, MONITOR_DEFAULTTONEAREST);
        for (int i = 0; i < static_cast<int>(monitors_.size()); ++i) {
            if (monitors_[i].handle == handle) {
                entry.monitor = i;
                break;
            }
        }
        entries_.push_back(entry);
    }
}

bool MainWindow::isVisible(const ListEntry& entry) const {
    return filter_ < 0 || entry.monitor == filter_;
}

void MainWindow::populateList(int preferredEntry) {
    SendMessageW(targetList_, WM_SETREDRAW, FALSE, 0);
    SendMessageW(targetList_, LB_RESETCONTENT, 0, 0);

    int select = LB_ERR;
    for (int i = 0; i < static_cast<int>(entries_.size()); ++i) {
        if (!isVisible(entries_[i])) {
            continue;
        }
        const LRESULT index = SendMessageW(targetList_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L""));
        if (index == LB_ERR) {
            continue;
        }
        SendMessageW(targetList_, LB_SETITEMDATA, static_cast<WPARAM>(index), static_cast<LPARAM>(i));
        if (i == preferredEntry) {
            select = static_cast<int>(index);
        }
    }

    if (select != LB_ERR) {
        SendMessageW(targetList_, LB_SETCURSEL, static_cast<WPARAM>(select), 0);
    }
    SendMessageW(targetList_, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(targetList_, nullptr, TRUE);
}

int MainWindow::selectedEntry() const {
    const LRESULT index = SendMessageW(targetList_, LB_GETCURSEL, 0, 0);
    if (index == LB_ERR) {
        return -1;
    }
    const LRESULT data = SendMessageW(targetList_, LB_GETITEMDATA, static_cast<WPARAM>(index), 0);
    if (data < 0 || data >= static_cast<LRESULT>(entries_.size())) {
        return -1;
    }
    return static_cast<int>(data);
}

winhelpers::Target MainWindow::targetFor(const ListEntry& entry) const {
    winhelpers::Target target;
    if (entry.isMonitor) {
        const auto& monitor = monitors_[entry.monitor];
        target.isMonitor = true;
        target.rect = monitor.rect;
        target.name = monitor.name;
    } else {
        target.hwnd = entry.hwnd;
        target.name = winhelpers::wideToUtf8(entry.title);
        if (target.name.empty()) {
            target.name = "window";
        }
    }
    return target;
}

void MainWindow::setFilter(int monitorIndex) {
    if (filter_ == monitorIndex) {
        return;
    }
    const int previous = selectedEntry();
    ListEntry key;
    if (previous >= 0) {
        key = entries_[previous];
    }
    filter_ = monitorIndex;

    int preferred = -1;
    for (int i = 0; i < static_cast<int>(entries_.size()) && previous >= 0; ++i) {
        const ListEntry& e = entries_[i];
        if (isVisible(e) && e.isMonitor == key.isMonitor && (e.isMonitor ? e.monitor == key.monitor : e.hwnd == key.hwnd)) {
            preferred = i;
            break;
        }
    }
    populateList(preferred);
    updatePreview();
    for (HWND button : segmentButtons_) {
        InvalidateRect(button, nullptr, TRUE);
    }
}

void MainWindow::selectWindowByHandle(HWND target) {
    int index = -1;
    for (int i = 0; i < static_cast<int>(entries_.size()); ++i) {
        if (!entries_[i].isMonitor && entries_[i].hwnd == target) {
            index = i;
            break;
        }
    }

    if (index < 0) {
        // Not in the list yet (for example, a window that was created after the last refresh).
        ListEntry entry;
        entry.hwnd = target;
        const int len = GetWindowTextLengthW(target);
        std::vector<wchar_t> buffer(static_cast<size_t>(len) + 1, L'\0');
        GetWindowTextW(target, buffer.data(), len + 1);
        entry.title = buffer.data();
        HMONITOR handle = MonitorFromWindow(target, MONITOR_DEFAULTTONEAREST);
        for (int i = 0; i < static_cast<int>(monitors_.size()); ++i) {
            if (monitors_[i].handle == handle) {
                entry.monitor = i;
                break;
            }
        }
        entries_.push_back(entry);
        index = static_cast<int>(entries_.size()) - 1;
    }

    if (!isVisible(entries_[index])) {
        filter_ = -1;
    }
    populateList(index);
    updatePreview();
    for (HWND button : segmentButtons_) {
        InvalidateRect(button, nullptr, TRUE);
    }
}

void MainWindow::startPicking() {
    if (picking_ || session_.isRunning()) {
        return;
    }
    picking_ = true;
    pickWasDown_ = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    SetTimer(hwnd_, kPickTimerId, 30, nullptr);
    updateUi(ui::text(ui::Str::PickPrompt));
}

void MainWindow::stopPicking(const wchar_t* message) {
    if (!picking_) {
        return;
    }
    picking_ = false;
    KillTimer(hwnd_, kPickTimerId);
    updateUi(message);
}

void MainWindow::onTimer() {
    if (!picking_) {
        return;
    }
    if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0) {
        stopPicking(ui::text(ui::Str::PickCancelled));
        return;
    }

    const bool isDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    if (isDown && !pickWasDown_) {
        POINT pt{};
        if (GetCursorPos(&pt)) {
            HWND hit = GetAncestor(WindowFromPoint(pt), GA_ROOT);
            if (hit && hit != hwnd_) {
                selectWindowByHandle(hit);
                stopPicking(ui::text(ui::Str::PickDone));
                return;
            }
        }
    }
    pickWasDown_ = isDown;
}

std::optional<int> MainWindow::readPort(std::wstring& error) const {
    wchar_t buffer[16]{};
    GetWindowTextW(portEdit_, buffer, 16);
    const std::wstring text(buffer);

    if (text.empty() || text.size() > 5 || text.find_first_not_of(L"0123456789") != std::wstring::npos) {
        error = ui::text(ui::Str::PortInvalid);
        return std::nullopt;
    }
    const int value = std::stoi(text);
    if (value < 1 || value > 65535) {
        error = ui::text(ui::Str::PortInvalid);
        return std::nullopt;
    }
    return value;
}

std::string MainWindow::urlUtf8() const {
    const std::string relayUrl = session_.relayUrl();
    if (!relayUrl.empty()) {
        return relayUrl;
    }
    return "http://" + lanIp_ + ":" + std::to_string(session_.port());
}

void MainWindow::startSession() {
    if (session_.isRunning()) {
        return;
    }

    const int index = selectedEntry();
    if (index < 0) {
        showError(hwnd_, ui::text(ui::Str::SelectTarget));
        return;
    }

    std::wstring portError;
    const auto port = readPort(portError);
    if (!port) {
        showError(hwnd_, portError);
        return;
    }

    lanIp_ = winhelpers::getLanIp();

    Session::StartError error = Session::StartError::None;
    if (!session_.start(targetFor(entries_[index]), *port, internet_, hwnd_, kMsgSessionEnded, error)) {
        std::wstring message;
        switch (error) {
        case Session::StartError::AlreadyRunning: message = ui::text(ui::Str::ErrAlreadyRunning); break;
        case Session::StartError::WindowGone: message = ui::text(ui::Str::ErrWindowGone); break;
        case Session::StartError::OverlayFailed: message = ui::text(ui::Str::ErrOverlay); break;
        case Session::StartError::PortBusy: message = ui::format(ui::Str::ErrPort, *port); break;
        case Session::StartError::Timeout: message = ui::text(ui::Str::ErrTimeout); break;
        case Session::StartError::None: break;
        }
        showError(hwnd_, message);
        updateUi();
        return;
    }

    try {
        qr_ = qrcodegen::QrCode::encodeText(urlUtf8().c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
    } catch (const std::exception&) {
        qr_.reset();
    }

    updateUi();
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void MainWindow::stopSession() {
    if (!session_.isRunning()) {
        return;
    }
    session_.stop();
    qr_.reset();
    updateUi();
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void MainWindow::onSessionEnded() {
    // Posted by the worker when the server stops on its own (for example a hotkey quit).
    // Ignore it if a new session has already been started in the meantime.
    if (session_.isRunning()) {
        return;
    }
    session_.stop();
    qr_.reset();
    updateUi(ui::text(ui::Str::SessionEnded));
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void MainWindow::copyUrl() {
    if (!session_.isRunning()) {
        return;
    }

    const std::wstring url = winhelpers::wideFromUtf8(urlUtf8());
    if (!OpenClipboard(hwnd_)) {
        return;
    }
    EmptyClipboard();

    const size_t bytes = (url.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (memory) {
        void* data = GlobalLock(memory);
        if (data) {
            std::memcpy(data, url.c_str(), bytes);
            GlobalUnlock(memory);
            if (!SetClipboardData(CF_UNICODETEXT, memory)) {
                GlobalFree(memory);
            }
        } else {
            GlobalFree(memory);
        }
    }
    CloseClipboard();
}

void MainWindow::updateUi(const wchar_t* statusOverride) {
    const bool running = session_.isRunning();

    SetWindowTextW(startButton_, running ? ui::text(ui::Str::Stop) : ui::text(ui::Str::Start));
    InvalidateRect(startButton_, nullptr, TRUE);
    EnableWindow(targetList_, !running);
    EnableWindow(refreshButton_, !running);
    EnableWindow(pickButton_, !running && !picking_);
    EnableWindow(portEdit_, !running);
    EnableWindow(modeLanButton_, !running);
    EnableWindow(modeInternetButton_, !running);
    EnableWindow(copyButton_, running);
    EnableWindow(clearButton_, running);
    for (HWND button : segmentButtons_) {
        EnableWindow(button, !running);
    }

    std::wstring status;
    if (statusOverride) {
        status = statusOverride;
    } else if (running) {
        status = L"\u25CF " + ui::format(ui::Str::Running, session_.port());
    } else {
        status = L"\u25CF " + std::wstring(ui::text(ui::Str::Stopped));
    }
    SetWindowTextW(statusLabel_, status.c_str());
    InvalidateRect(statusLabel_, nullptr, TRUE);

    const std::wstring url = running ? winhelpers::wideFromUtf8(urlUtf8()) : L"";
    SetWindowTextW(urlEdit_, url.c_str());

    if (trayAdded_) {
        trayData_.uFlags = NIF_TIP;
        wcscpy_s(trayData_.szTip, running ? ui::text(ui::Str::TrayRunning) : ui::text(ui::Str::TrayStopped));
        Shell_NotifyIconW(NIM_MODIFY, &trayData_);
    }
}

void MainWindow::setConnection(bool internet) {
    if (session_.isRunning() || internet_ == internet) {
        return;
    }
    internet_ = internet;
    InvalidateRect(modeLanButton_, nullptr, TRUE);
    InvalidateRect(modeInternetButton_, nullptr, TRUE);
}

void MainWindow::updatePreview() {
    if (previewBitmap_) {
        DeleteObject(previewBitmap_);
        previewBitmap_ = nullptr;
    }
    previewWidth_ = 0;
    previewHeight_ = 0;

    const int index = selectedEntry();
    if (index >= 0) {
        const ListEntry& entry = entries_[index];
        HDC screen = GetDC(nullptr);
        const RECT frame = previewRect();
        const int inner = scale(4);
        const int boxW = (frame.right - frame.left) - 2 * inner;
        const int boxH = (frame.bottom - frame.top) - 2 * inner;

        if (entry.isMonitor) {
            const RECT rect = monitors_[entry.monitor].rect;
            const int w = rect.right - rect.left;
            const int h = rect.bottom - rect.top;
            if (w > 0 && h > 0) {
                HDC source = CreateCompatibleDC(screen);
                HBITMAP sourceBitmap = CreateCompatibleBitmap(screen, w, h);
                HGDIOBJ oldSource = SelectObject(source, sourceBitmap);
                BitBlt(source, 0, 0, w, h, screen, rect.left, rect.top, SRCCOPY | CAPTUREBLT);
                previewBitmap_ = makeThumbnail(screen, source, w, h, boxW, boxH, previewWidth_, previewHeight_);
                SelectObject(source, oldSource);
                DeleteObject(sourceBitmap);
                DeleteDC(source);
            }
        } else if (IsWindow(entry.hwnd) && !IsIconic(entry.hwnd)) {
            RECT wr{};
            if (GetWindowRect(entry.hwnd, &wr)) {
                const int w = wr.right - wr.left;
                const int h = wr.bottom - wr.top;
                if (w > 0 && h > 0) {
                    HDC source = CreateCompatibleDC(screen);
                    HBITMAP sourceBitmap = CreateCompatibleBitmap(screen, w, h);
                    HGDIOBJ oldSource = SelectObject(source, sourceBitmap);
                    // Ask the window to paint itself (works even when covered); fall back to screen pixels.
                    if (!PrintWindow(entry.hwnd, source, PW_RENDERFULLCONTENT)) {
                        BitBlt(source, 0, 0, w, h, screen, wr.left, wr.top, SRCCOPY);
                    }
                    previewBitmap_ = makeThumbnail(screen, source, w, h, boxW, boxH, previewWidth_, previewHeight_);
                    SelectObject(source, oldSource);
                    DeleteObject(sourceBitmap);
                    DeleteDC(source);
                }
            }
        }
        ReleaseDC(nullptr, screen);
    }

    const RECT frame = previewRect();
    InvalidateRect(hwnd_, &frame, TRUE);
}

RECT MainWindow::githubRect() const {
    RECT client{};
    GetClientRect(hwnd_, &client);
    return RECT{scale(440), scale(54), client.right - scale(24), scale(74)};
}

void MainWindow::openProjectPage() const {
    ShellExecuteW(hwnd_, L"open", kProjectUrl, nullptr, nullptr, SW_SHOWNORMAL);
}

void MainWindow::paintSurface(HDC hdc) {
    RECT client{};
    GetClientRect(hwnd_, &client);
    FillRect(hdc, &client, backgroundBrush_);
}

void MainWindow::paintCard(HDC hdc, const RECT& rect) {
    HPEN pen = CreatePen(PS_SOLID, 1, palette_.cardBorder);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    HGDIOBJ oldBrush = SelectObject(hdc, cardBrush_);
    RoundRect(hdc, rect.left, rect.top, rect.right, rect.bottom, scale(kCardRadius), scale(kCardRadius));
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    DeleteObject(pen);
}

void MainWindow::paintHeader(HDC hdc) {
    RECT client{};
    GetClientRect(hwnd_, &client);

    if (logo_) {
        DrawIconEx(hdc, scale(24), scale(18), logo_, scale(48), scale(48), 0, nullptr, DI_NORMAL);
    }

    SetBkMode(hdc, TRANSPARENT);

    HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, titleFont_));
    SetTextColor(hdc, palette_.text);
    RECT measure{};
    DrawTextW(hdc, L"RemotePad", -1, &measure, DT_LEFT | DT_SINGLELINE | DT_CALCRECT);
    RECT titleRect{scale(84), scale(14), scale(84) + measure.right, scale(46)};
    DrawTextW(hdc, L"RemotePad", -1, &titleRect, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    SelectObject(hdc, captionFont_);
    SetTextColor(hdc, palette_.textSecondary);
    const std::wstring version = winhelpers::wideFromUtf8(std::string("v") + REMOTEPAD_VERSION);
    RECT versionRect{titleRect.right + scale(8), scale(22), scale(300), scale(42)};
    DrawTextW(hdc, version.c_str(), -1, &versionRect, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    SelectObject(hdc, bodyFont_);
    RECT subRect{scale(84), scale(46), scale(560), scale(68)};
    DrawTextW(hdc, ui::text(ui::Str::Subtitle), -1, &subRect,
              DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);

    SelectObject(hdc, captionFont_);
    RECT authorRect{scale(440), scale(14), client.right - scale(24), scale(34)};
    DrawTextW(hdc, L"(c) Carlos Segura Sanz (@romheat)", -1, &authorRect,
              DT_RIGHT | DT_SINGLELINE | DT_VCENTER);
    RECT blogRect{scale(440), scale(34), client.right - scale(24), scale(54)};
    DrawTextW(hdc, L"https://blog.romheat.net", -1, &blogRect, DT_RIGHT | DT_SINGLELINE | DT_VCENTER);
    RECT link = githubRect();
    SetTextColor(hdc, accent_);
    DrawTextW(hdc, L"github.com/csegura/remotepad", -1, &link, DT_RIGHT | DT_SINGLELINE | DT_VCENTER);

    SelectObject(hdc, oldFont);
}

void MainWindow::paintPreview(HDC hdc) {
    const RECT frame = previewRect();

    HBRUSH bg = CreateSolidBrush(palette_.previewBackground);
    HGDIOBJ oldBrush = SelectObject(hdc, bg);
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    RoundRect(hdc, frame.left, frame.top, frame.right, frame.bottom, scale(8), scale(8));
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(bg);

    if (previewBitmap_) {
        HDC memory = CreateCompatibleDC(hdc);
        HGDIOBJ old = SelectObject(memory, previewBitmap_);
        const int x = frame.left + ((frame.right - frame.left) - previewWidth_) / 2;
        const int y = frame.top + ((frame.bottom - frame.top) - previewHeight_) / 2;
        BitBlt(hdc, x, y, previewWidth_, previewHeight_, memory, 0, 0, SRCCOPY);
        SelectObject(memory, old);
        DeleteDC(memory);
        return;
    }

    const int index = selectedEntry();
    const bool minimized = index >= 0 && !entries_[index].isMonitor && IsIconic(entries_[index].hwnd);
    const wchar_t* message = minimized
        ? ui::text(ui::Str::WindowMinimized)
        : ui::text(ui::Str::PreviewHint);

    RECT text = frame;
    InflateRect(&text, -scale(16), -scale(16));
    HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, bodyFont_));
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, palette_.textSecondary);
    DrawTextW(hdc, message, -1, &text, DT_CENTER | DT_WORDBREAK | DT_VCENTER);
    SelectObject(hdc, oldFont);
}

void MainWindow::paintQr(HDC hdc) {
    const RECT area = qrRect();

    if (!qr_) {
        HBRUSH bg = CreateSolidBrush(palette_.previewBackground);
        FillRect(hdc, &area, bg);
        DeleteObject(bg);
        RECT text = area;
        InflateRect(&text, -scale(12), -scale(12));
        HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, captionFont_));
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, palette_.textSecondary);
        DrawTextW(hdc, ui::text(ui::Str::QrPlaceholder), -1, &text,
                  DT_CENTER | DT_WORDBREAK | DT_VCENTER);
        SelectObject(hdc, oldFont);
        return;
    }

    // QR codes need a light background to be scannable, in both themes.
    FillRect(hdc, &area, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));

    const int border = 4;
    const int modules = qr_->getSize();
    const int total = modules + 2 * border;
    const int side = std::min(area.right - area.left, area.bottom - area.top);
    const int module = std::max(1, side / total);
    const int drawn = module * total;
    const int originX = area.left + (area.right - area.left - drawn) / 2 + border * module;
    const int originY = area.top + (area.bottom - area.top - drawn) / 2 + border * module;

    HBRUSH black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    for (int y = 0; y < modules; ++y) {
        for (int x = 0; x < modules; ++x) {
            if (!qr_->getModule(x, y)) {
                continue;
            }
            const RECT cell{
                originX + x * module,
                originY + y * module,
                originX + (x + 1) * module,
                originY + (y + 1) * module,
            };
            FillRect(hdc, &cell, black);
        }
    }
}

void MainWindow::drawButton(DRAWITEMSTRUCT* item) {
    const int id = static_cast<int>(item->CtlID);
    const bool isSegment = id >= kIdSegBase && id < kIdSegBase + kMaxSegments;
    const bool primary = id == kIdStart;
    const bool isMode = id == kIdModeLan || id == kIdModeInternet;
    const bool selected = (isSegment && (id - kIdSegBase - 1) == filter_)
                       || (isMode && (id == kIdModeInternet) == internet_);
    const bool disabled = (item->itemState & ODS_DISABLED) != 0;
    const bool pressed = (item->itemState & ODS_SELECTED) != 0;

    FillRect(item->hDC, &item->rcItem, cardBrush_);

    COLORREF fill = palette_.button;
    COLORREF border = palette_.buttonBorder;
    COLORREF text = disabled ? palette_.buttonDisabledText : palette_.text;
    HFONT font = bodyFont_;

    if (primary) {
        // Green to start, red to stop.
        const bool running = session_.isRunning();
        const COLORREF base = running ? RGB(196, 43, 28) : RGB(16, 124, 16);
        fill = pressed ? blend(base, RGB(0, 0, 0), 0.18) : base;
        border = fill;
        text = RGB(255, 255, 255);
        if (disabled) {
            fill = blend(palette_.card, base, 0.45);
            border = fill;
        }
        font = semiboldFont_;
    } else if (selected) {
        fill = palette_.accentTint;
        border = accent_;
        text = dark_ ? RGB(255, 255, 255) : accent_;
    } else if (pressed) {
        fill = blend(palette_.button, palette_.text, 0.08);
    }

    RECT rc = item->rcItem;
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ oldBrush = SelectObject(item->hDC, brush);
    HGDIOBJ oldPen = SelectObject(item->hDC, pen);
    RoundRect(item->hDC, rc.left, rc.top, rc.right, rc.bottom, scale(kButtonRadius * 2), scale(kButtonRadius * 2));
    SelectObject(item->hDC, oldPen);
    SelectObject(item->hDC, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);

    wchar_t label[128]{};
    GetWindowTextW(item->hwndItem, label, 128);
    HFONT oldFont = static_cast<HFONT>(SelectObject(item->hDC, font));
    SetBkMode(item->hDC, TRANSPARENT);
    SetTextColor(item->hDC, text);
    DrawTextW(item->hDC, label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(item->hDC, oldFont);
}

void MainWindow::drawListItem(DRAWITEMSTRUCT* item) {
    if (item->itemID == static_cast<UINT>(-1)) {
        return;
    }
    const LRESULT data = item->itemData;
    if (data < 0 || data >= static_cast<LRESULT>(entries_.size())) {
        return;
    }
    const ListEntry& entry = entries_[static_cast<size_t>(data)];
    const bool selected = (item->itemState & ODS_SELECTED) != 0;
    RECT rc = item->rcItem;

    const COLORREF background = selected ? palette_.accentTint : palette_.card;
    HBRUSH brush = CreateSolidBrush(background);
    FillRect(item->hDC, &rc, brush);
    DeleteObject(brush);

    if (selected) {
        RECT bar{rc.left, rc.top + scale(8), rc.left + scale(3), rc.bottom - scale(8)};
        HBRUSH accentBrush = CreateSolidBrush(accent_);
        FillRect(item->hDC, &bar, accentBrush);
        DeleteObject(accentBrush);
    }

    std::wstring text;
    COLORREF color = palette_.text;
    if (entry.isMonitor) {
        const auto& monitor = monitors_[entry.monitor];
        const int w = monitor.rect.right - monitor.rect.left;
        const int h = monitor.rect.bottom - monitor.rect.top;
        text = std::wstring(ui::text(ui::Str::FullScreen)) + L" · " + winhelpers::wideFromUtf8(monitor.name) + L" · "
             + std::to_wstring(w) + L" × " + std::to_wstring(h);
        if (monitor.primary) {
            text += L" · " + std::wstring(ui::text(ui::Str::Primary));
        }
        color = accent_;
    } else {
        text = entry.title;
        if (filter_ < 0 && entry.monitor >= 0) {
            text += L"  ·  " + winhelpers::wideFromUtf8(monitors_[entry.monitor].name);
        }
    }

    RECT textRect = rc;
    textRect.left += scale(14);
    textRect.right -= scale(10);
    HFONT oldFont = static_cast<HFONT>(SelectObject(item->hDC, bodyFont_));
    SetBkMode(item->hDC, TRANSPARENT);
    SetTextColor(item->hDC, color);
    DrawTextW(item->hDC, text.c_str(), -1, &textRect,
              DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(item->hDC, oldFont);

    if ((item->itemState & ODS_FOCUS) != 0) {
        DrawFocusRect(item->hDC, &rc);
    }
}

void MainWindow::addTrayIcon() {
    trayData_ = {};
    trayData_.cbSize = sizeof(trayData_);
    trayData_.hWnd = hwnd_;
    trayData_.uID = kTrayUid;
    trayData_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    trayData_.uCallbackMessage = kMsgTray;
    trayData_.hIcon = LoadIconW(instance_, MAKEINTRESOURCEW(kAppIconId));
    wcscpy_s(trayData_.szTip, ui::text(ui::Str::TrayStopped));
    trayAdded_ = Shell_NotifyIconW(NIM_ADD, &trayData_) == TRUE;
}

void MainWindow::removeTrayIcon() {
    if (trayAdded_) {
        Shell_NotifyIconW(NIM_DELETE, &trayData_);
        trayAdded_ = false;
    }
}

void MainWindow::showTrayMenu() {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, kIdMenuShow, ui::text(ui::Str::TrayShow));
    AppendMenuW(menu, MF_STRING | (session_.isRunning() ? 0 : MF_GRAYED), kIdMenuStop, ui::text(ui::Str::TrayStop));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kIdMenuExit, ui::text(ui::Str::TrayExit));

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd_);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, hwnd_, nullptr);
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

void MainWindow::restoreFromTray() {
    ShowWindow(hwnd_, SW_SHOW);
    ShowWindow(hwnd_, SW_RESTORE);
    SetForegroundWindow(hwnd_);
}

void MainWindow::exitApplication() {
    exiting_ = true;
    DestroyWindow(hwnd_);
}

