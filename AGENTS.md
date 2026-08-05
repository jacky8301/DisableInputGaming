# AGENTS.md

This file provides guidance to Codex (Codex.ai/code) when working with code in this repository.

## Build & Run (MFC C++)

**Prerequisites:** Visual Studio 2022 with "Desktop development with C++" workload and MFC components.

```bash
# Configure (generate VS solution)
cmake -B build -G "Visual Studio 17 2022" -A x64

# Build Release
cmake --build build --config Release

# Or open build\DisableInputGaming.sln in Visual Studio
```

Output: `build\Release\DisableInputGaming.exe` (~200-500 KB, no runtime needed).

### Legacy C# build (still present in repo)

```bash
dotnet build
dotnet publish -c Release -r win-x64
```

## Architecture

This is a **system tray utility** that toggles the Windows IME (中文输入法) on/off — preventing accidental IME activation while gaming.

### MFC C++ project structure

| File | Role |
|---|---|
| `Main.cpp` | Entry point. `CWinApp` subclass. Single-instance `CreateMutex`, GDI+ init/shutdown. Creates `TrayIcon`. |
| `TrayIcon.h/.cpp` | Hidden `CWnd` for tray messages. `Shell_NotifyIcon` management, context menu (`CMenu`), INI config persistence, registry auto-start, GDI+ icon drawing. |
| `ImeSwitcher.h/.cpp` | Static class. Direct Win32 calls: `LoadKeyboardLayout`, `GetKeyboardLayout`, `SystemParametersInfo(SPI_SETDEFAULTINPUTLANG)`, `SendMessage(WM_INPUTLANGCHANGEREQUEST)`. |
| `Settings.h` | `AppSettings` struct (`ImeDisabled`, `AutoStart`). |
| `pch.h` | Precompiled header — MFC, Shell API, GDI+ includes. |
| `Resource.h` | Menu command IDs (`IDM_TOGGLE_IME`, `IDM_AUTO_START`, `IDM_EXIT`). |
| `DisableInputGaming.rc` | Embeds `app.manifest`. |
| `app.manifest` | DPI awareness (PerMonitorV2) and OS compatibility. |
| `CMakeLists.txt` | Build config: MFC shared DLL, C++17, links `gdiplus`. |

### Data flow

1. User clicks tray icon (left) or menu item → `TrayIcon::ToggleIme()`
2. → `ImeSwitcher::Toggle()` which either disables (saves current layout → switches to English `00000409`) or restores (loads saved layout)
3. → `TrayIcon` updates icon, tooltip, balloon tip, and persists `AppSettings` to `%LocalAppData%\DisableInputGaming\settings.ini`

### Settings

`AppSettings` (INI at `%LocalAppData%\DisableInputGaming\settings.ini`):
- `ImeDisabled` — `0` or `1`, last known state reapplied on startup
- `AutoStart` — `0` or `1`, registry key at `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`

### Key implementation details

- **Single instance** via `CreateMutex("DisableInputGaming_SingleInstance")`. Shows `MessageBox` if already running.
- **Icons drawn programmatically** with GDI+ at startup (32×32 ARGB bitmap, colored circle + text overlay → `GetHICON()`). No embedded icon resources.
- **Context menu** is dynamically created (`CMenu::CreatePopupMenu` + `AppendMenu` + `TrackPopupMenu`). Text and check state updated before display.
- **`TaskbarCreated` message** is registered and handled so the tray icon is re-added after Explorer restart.
- **On exit**: IME restored, tray icon removed via `NIM_DELETE`, `PostQuitMessage(0)` to end message loop.
- **Error handling** is best-effort — registry and file I/O silently catch failures.
- **`ON_REGISTERED_MESSAGE`** requires `m_uTaskbarRestartMsg` to be a `static` member (address is stored in the message map).
