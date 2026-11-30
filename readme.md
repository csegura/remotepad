# RemotePad

<p align="center"><img src="assets/remotepad-logo.png" width="128" alt="RemotePad logo"></p>

Use your tablet or phone as a drawing pad for any application window on your Linux or Windows desktop.

![](doc/remotepad.png)

RemotePad is a Linux/X11 (sorry wayland) and Windows tool that lets you draw over an application window from a tablet/phone browser connected on the same network.

![](doc/screenshot.png)

### Features

- App input priority mode: local app remains interactive while overlay is visible
- Tablet drawing via web interface (works on iPads, Android tablets/phones)
- Screen capture with drawing overlay
- Image resizing for optimal tablet viewing
- Single-binary deployment (client files embedded at build time)
- Hotkeys for quick actions (color change, screenshot, clear, undo, quit)

## Usage

### Linux

```bash
remotepad                   # Click to select a window
remotepad current           # Use the focused window
remotepad list              # Print selectable windows
remotepad <window-id>       # Use window by X11 ID (decimal or hex)
remotepad stop              # Stop running instance
remotepad current -p 8080   # Use custom port
```

### Windows

```powershell
remotepad.exe               # Click to select a window
remotepad.exe current       # Use the foreground window
remotepad.exe list          # Print selectable windows
remotepad.exe <hwnd>        # Use window by handle (decimal or hex)
remotepad.exe stop          # Stop running instance
remotepad.exe current -p 8080  # Use custom port
```

The binary selects the window and goes to background automatically on both platforms. The server runs on port `50005` by default. Access the drawing interface from your tablet at `http://<your-ip>:50005`.

### Windows application (GUI)

![RemotePad Windows application](doc/gui-windows.png)

![RemotePad running, showing the QR code for the tablet](doc/gui-qr.png)

`remotepad-gui.exe` is a windowed application with the same engine and no console:

- Pick the target from the list: a whole monitor (**Full screen - Monitor N**) or a single window. Use the monitor buttons above the list to show only the windows on one monitor. **Choose by click** selects the window under the cursor (ESC cancels).
- The preview shows a live thumbnail of the selected window or monitor.
- Set the port, then **Start** / **Stop**. While running, the tablet URL and a QR code are shown; **Copy** copies the URL.
- **Clear drawings** removes the strokes from the overlay and from the tablets. Stopping the session or closing the GUI also clears the overlay.
- Project page: https://github.com/csegura/remotepad (linked in the GUI header).
- Closing the window keeps the session running in the notification area. Use the tray menu to show the window, stop the session or quit.
- The interface is in English and Spanish, following the Windows display language.
- Only one GUI instance runs at a time; starting it again brings the existing window to the front.

The GUI runs the session inside its own process, so it does not use `remotepad.exe stop`. Do not run the GUI and `remotepad.exe` at the same time on the same port.

### Tablet UI

| Button | Action |
|--------|--------|
| Refresh (&#8635;) | Capture/refresh the screen from the target window |
| R / G / B dots | Switch drawing color (red, green, blue) |
| Color picker | Choose a custom drawing color |
| F / M / B | Brush size preset (fine, medium, bold) |
| Pen toggle (&#9998;) | Toggle pen-only / hand-pen mode |
| Undo (&#8617;) | Undo last stroke |
| Clear (&times;) | Clear all drawings (tap twice to confirm) |
| Screenshot (camera) | Save a screenshot to disk |
| Fullscreen (arrows) | Toggle tablet fullscreen mode |
| End (square) | End session and disable overlay |

### Hotkeys

- `CTRL+SHIFT+Q` to quit remotepad on desktop and tablet
- `CTRL+SHIFT+,` to clear screen on desktop and tablet

### Configuration

Port priority (highest to lowest):
1. `-p` command-line flag
2. `SERVER_PORT` environment variable or `.env` file
3. Default: `50005`

Optional `.env` file or environment variables:

- `SERVER_PORT=50005`
- `RELAY_URL=wss://<your-relay>` enables the optional Internet relay (see below). Not set by default.

### Internet relay (optional)

By default RemotePad works only on your local network: the tablet opens `http://<PC-IP>:50005`.

When the tablet and the PC are on different networks, set `RELAY_URL` to a relay built from the `remotepad-relay` project (Cloudflare Workers). The LAN server keeps working, and RemotePad also connects out to the relay. Each session uses a new random room and secret. The console version prints an `Internet:` URL, and the Windows application shows it in the QR code instead of the LAN address. Open that URL on the tablet.

The traffic goes through the relay over TLS, so the relay operator can see it. Use your own relay for private screens.


## Building

### Linux

```bash
make
```

Or with CMake:

```bash
mkdir -p build && cd build
cmake ..
make -j"$(nproc)"
```

Dependencies: X11, Xfixes, Xext, libjpeg, zlib, pthreads.

To build without embedded client files (serve from `client/` directory at runtime):

```bash
make EMBED_CLIENT=0
```

### Windows (Visual Studio 2022)

Requirements:
- Visual Studio 2022 with Desktop development with C++
- CMake (bundled with VS is fine)

```powershell
cmake --preset vs2022-x64
cmake --build --preset vs2022-x64-release
```

This produces `remotepad.exe` (console) and `remotepad-gui.exe` (windowed application) in `build\vs2022-x64\Release`.

Installer (optional): install [Inno Setup 6](https://jrsoftware.org/isinfo.php), then run

```powershell
tools\release.ps1 -Installer
```

The installer is written to `release\RemotePad-Setup-<version>.exe`. The installed shortcuts use `Documents\RemotePad` as working directory, where screenshots are saved.

## VS Code Integration

Add a keyboard shortcut (e.g. CTRL+Shift+9) via Preferences > Open Keyboard Shortcuts (JSON):

![](doc/vs_command.png)

```json
[{
    "key": "ctrl+shift+9",
    "command": "workbench.action.terminal.sendSequence",
    "args": { "text": "remotepad current\u000D" }
}]
```

## License

MIT License - (c) 2023-2026 Carlos Segura Sanz (@romheat) - https://blog.romheat.net

The author condemns war and armed aggression, and does not support the use of this software for military aggression, war crimes, or attacks on civilians.

