#pragma once

#include <string>

// UI strings in English and Spanish. The language follows the Windows display language:
// Spanish when it is Spanish, English otherwise.
namespace ui {

enum class Str {
    Destination,
    Preview,
    Session,
    Port,
    AccessTablet,
    TabletUrl,
    QrCaption,
    Hint,
    Refresh,
    PickByClick,
    Start,
    Stop,
    Copy,
    ModeLan,
    ModeInternet,
    ClearDrawings,
    All,
    FullScreen,
    Primary,
    Subtitle,
    SelectTarget,
    PortInvalid,
    PickPrompt,
    PickCancelled,
    PickDone,
    Stopped,
    Running,      // contains {0}: port
    SessionEnded,
    PreviewHint,
    WindowMinimized,
    QrPlaceholder,
    TrayRunning,
    TrayStopped,
    TrayShow,
    TrayStop,
    TrayExit,
    CreateFailed,
    ErrAlreadyRunning,
    ErrWindowGone,
    ErrOverlay,
    ErrPort,      // contains {0}: port
    ErrTimeout,
};

// Call once at startup, before any text is shown.
void initLanguage();
bool isSpanish();

const wchar_t* text(Str id);

// Replaces {0} in the text with the value.
std::wstring format(Str id, int value);

} // namespace ui
