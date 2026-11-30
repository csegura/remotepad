# History

## 2.0.0-beta — 2026-11-30
- Internet relay: the host connects out to `wss://remotepad-relay.romheat.workers.dev`, so tablets reach the PC without port forwarding. Settings: `RELAY_URL`, `RELAY_ROOM`, `RELAY_SECRET` (`.env` or environment)
- GUI: LAN / Internet toggle next to the port. Internet uses `RELAY_URL` when set, otherwise the built-in default relay. LAN is the default selection
- Tablet client sends drawing moves in 50 ms batches in relay mode, and works under `/r/<room>`
- Windows and Linux builds go through CMake (the Linux `Makefile` wraps it). The relay client uses IXWebSocket and mbedTLS, with an embedded CA bundle (`third_party/cacert/cacert.pem`)
- Version 2.0.0-beta (executables, manifest, version resources, installer). The installer keeps the same AppId, so it upgrades 1.1.0 in place

## 2026-11-30 — GUI: LAN or Internet connection choice (branch v2)
- The Windows GUI has a LAN / Internet toggle next to the port; LAN is the default, and the choice is locked while a session runs
- Internet uses `RELAY_URL` from `.env` or the environment when set, otherwise the built-in default `wss://remotepad-relay.romheat.workers.dev` (`kDefaultRelayUrl`)
- LAN ignores the relay settings; the console `remotepad.exe` keeps its previous behaviour (relay only when `RELAY_URL` is set)
- Files modified: `src/app_config.h`, `src/app_config.cpp`, `src/gui/session.h`, `src/gui/session.cpp`, `src/gui/main_window.h`, `src/gui/main_window.cpp`, `src/gui/strings.h`, `src/gui/strings.cpp`

## 1.1.0 — 2026-11-28
- GUI: "Borrar dibujos" button clears the overlay and the drawings on the connected tablets (same path as CTRL+SHIFT+,). The button is enabled only while a session runs.
- Closing the GUI or stopping the session clears the drawings and removes the overlay (the session worker does this before it ends).
- GUI header shows the version and a link to https://github.com/csegura/remotepad.
- Version bumped to 1.1.0 (executables, manifest, installer).
- `WinOverlay::requestAction` queues actions from other threads.
- GUI in English and Spanish. The language follows the Windows display language (Spanish when it is Spanish, English otherwise). Strings live in `src/gui/strings.*`. `Session::start` reports error codes instead of text.

## 2026-11-28 — Windows GUI application and installer
- Added `remotepad-gui.exe`, a windowed Win32 application (subsystem WIN32) with target window list, click picking, port, Start/Stop, tablet URL with copy, QR code and tray icon. Single instance.
- The session runs in-process (`src/gui/session.*`) instead of spawning `--run`. `WebServer::isReady()` was added so the GUI can wait for the listening socket before stopping.
- Engine moved into the static library `remotepad_core` shared by `remotepad.exe` and `remotepad-gui.exe`. Console behaviour is unchanged.
- Shared Windows helpers moved from `main.cpp` to `src/platform/windows/win_helpers.*` (window enumeration, LAN IP, UTF-8 conversion, static dir).
- GUI: full monitor as drawing target (overlay and capture over a screen rectangle) and a monitor filter for the window list. `winhelpers::Target` replaces the bare HWND in `Session::start`.
- GUI restyled to Windows 11: rounded cards, owner-drawn buttons and list, accent colour from the system, light/dark theme following the system, Segoe UI Variable, rounded corners and dark title bar.
- Author credit (c) Carlos Segura Sanz (@romheat) https://blog.romheat.net in the LICENSE, readme, executable version info and GUI header.
- Larger preview in the GUI (384x300 DIP) and a 760x604 window.
- GUI redesign: header with logo, live thumbnail of the selected window (PrintWindow, screen fallback), colored session status, QR on the right.
- New application logo (`assets/remotepad.ico`, `assets/remotepad-logo.png`), drawn as vector art for 16 to 256 px.
- Icon, version information and DPI/ComCtl manifest for both executables (`src/platform/windows/remotepad.rc`, `remotepad.manifest`, `assets/remotepad.ico`). The icon is provisional.
- QR generation with Nayuki's QR Code generator (MIT), vendored in `third_party/qrcodegen`.
- `tools/release.ps1` packages both executables and accepts `-Installer` (Inno Setup 6). Installer script in `installer/remotepad.iss`.

## 2026-04-02 — Embed client files in executable
- Added build-time embedding of `client/` files (index.html, client.js, draw.css) into the binary
- `EMBED_CLIENT=1` (default) generates a C header with byte arrays via `tools/embed_client.sh`
- Web server serves embedded data first, falls back to filesystem when file not found or flag disabled
- Files created: `tools/embed_client.sh`, `src/embedded_client.h`
- Files modified: `src/web_server.cpp`, `Makefile`, `CMakeLists.txt`

## 2026-04-02 — Remove legacy Node.js server, prepare for publish
- Removed `server/` directory (old Node.js implementation)
- Removed `package.json`, `package-lock.json`, `node_modules/`, `.prettierrc.json`
- Removed `remotepad_cpp.sh` (deprecated redirect script)
- Updated `.gitignore` — removed Node entries, added `.env`, `*.o`
- Rewrote `readme.md` — C++ only, covers both Linux and Windows builds/usage

## 2026-04-02 — Fix Windows build and Makefile
- Added `tools/embed_client.ps1` for Windows (CMake uses PowerShell instead of bash)
- CMakeLists.txt now selects bash or PowerShell based on platform
- Makefile: added `-Isrc` include, platform linux sources, `draw_color.cpp`, `-ljpeg`

## 2026-04-02 — Add release scripts
- `tools/release.sh` — packages Linux build into `release/remotepad-<version>-linux-x64.zip`
- `tools/release.ps1` — packages Windows build into `release/remotepad-<version>-win-x64.zip`
- Both include binary, launcher (Linux only), LICENSE, and readme
- Added `release/` to `.gitignore`

## 2026-04-04 — Fix "remotepad stop" not terminating process
- `stop()` only closed the listen socket; active WebSocket connections kept the uWS event loop alive
- Now uses `app.close()` (via deferred call) to close all sockets including WebSocket clients
- Uses `loop_->defer()` so it's safe to call from signal handlers
- Clear overlay draws on shutdown (both platforms): `pad.drawClear()` + `pad.deactivateOverlay()` after `server.run()` returns
- Windows: replaced `TerminateProcess()` with named event (`remotepad_stop_event`) for graceful shutdown matching Linux SIGTERM behavior
- Added `WebServer::shutdown()` method (clear draws + stop)
- Files modified: `src/web_server.h`, `src/web_server.cpp`, `src/main.cpp`

## 2026-04-04 — CTRL+SHIFT+, hotkey to clear overlay + broadcast to clients
- New hotkey CTRL+SHIFT+, clears overlay drawings on server and notifies all connected clients
- Linux: registered via XGrabKey for comma keycode, Windows: RegisterHotKey with VK_OEM_COMMA
- Uses uWebSockets pub/sub to broadcast `clear` event to all subscribed clients
- Client handles `clear` event by clearing local strokes and redrawing
- Added `clearPending_` flag in RemotePad to detect hotkey-triggered clears (not client-triggered)
- Files modified: `src/x_tools.h`, `src/platform/linux/linux_overlay.cpp`, `src/platform/windows/win_overlay.cpp`, `src/remote_pad.h`, `src/remote_pad.cpp`, `src/web_server.h`, `src/web_server.cpp`, `client/client.js`

## 2026-04-04 — Pen-only mode toggle
- Added toolbar button to restrict drawing to stylus input only (rejects touch/mouse)
- Toggle via pen icon button, highlights with `is-active` when enabled
- Filters on `event.pointerType === 'pen'` in `beginStroke`
- Files modified: `client/index.html`, `client/client.js`

## 2026-04-04 — Safari/iOS compatibility fixes
- Fullscreen: added webkit-prefixed API fallback for iPad Safari, hide button on iPhone (no API support)
- Added `webkitfullscreenchange` event listener for resize handling
- Viewport meta: added `viewport-fit=cover` for iOS safe area
- WebSocket `onerror`: now logs to console for Safari debugging
- Pointer capture: guarded `setPointerCapture` with optional chaining for older iOS
- Files modified: `client/client.js`, `client/index.html`

## 2026-04-04 — Disconnect handling: blur effect + server instance detection
- Visual feedback on disconnect: canvas container blurs and dims via CSS filter
- Server generates a unique instance ID on startup, sends `hello` message to clients on connect
- Client compares instance IDs on reconnect to distinguish server restart vs network hiccup
- Server restart: clears local drawings (server lost draw history), requests fresh capture
- Network hiccup: preserves local drawings, requests fresh capture for background
- Files modified: `src/web_server.h`, `src/web_server.cpp`, `client/client.js`, `client/draw.css`

## 2026-04-04 — Add OBS-capturable preview window (Linux, --preview flag)
- `--preview` CLI flag creates a WM-managed window "RemotePad - <app name>" with merged target+overlay view
- Disabled by default; user can hide with i3 scratchpad: `for_window [title="RemotePad -"] move scratchpad`
- Preview updates on poll cycle (throttled via `previewDirty_` flag) to avoid slowing drawing
- Flag forwarded through spawnBackground → --run, and through remotepad.sh
- Files modified: `src/platform/linux/linux_overlay.h`, `src/platform/linux/linux_overlay.cpp`, `src/main.cpp`, `remotepad.sh`

## 2026-11-30 — Internet relay groundwork (branch v2)
- Relay on Cloudflare Workers Free + SQLite Durable Objects lives in a separate repo (`remotepad-relay`); the host and the tablet both connect out to it, so no port forwarding
- Split message handling from the transport (`ClientChannel`, `message_handler`) so LAN WebSocket and relay share one code path
- Client sends `drawmovebatch` (50 ms batches) in relay mode to stay inside the Free plan quota (incoming WS messages count 20:1)
- Host relay client uses IXWebSocket + mbedTLS from CMake FetchContent; mbedTLS has no system CA store, so `third_party/cacert/cacert.pem` (curl, 2026-11-05) is embedded and must be refreshed from time to time
- Linux build moved to CMake (the Makefile now wraps it) because the relay client needs fetched dependencies
- Client assets use absolute paths so the page works under `/r/<room>`
