#pragma once

#include "Settings.h"
#include <gdiplus.h>

// Custom message sent to the hidden window on tray icon events
#define WM_TRAY_CALLBACK  (WM_APP + 1)

/// System tray application — manages NotifyIcon, context menu,
/// config persistence, and auto-start registry key.
/// Pure Win32 API — no MFC dependency.
class TrayIcon
{
public:
    explicit TrayIcon(HINSTANCE hInstance);
    ~TrayIcon();

    /// Create the hidden window and add the tray icon.
    /// Returns TRUE on success.
    BOOL Initialize();

    HWND GetHwnd() const { return m_hWnd; }

private:
    // ── Window procedure (static → dispatches to instance) ──
    static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg,
                                    WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    // ── IME toggle ─────────────────────────────────────────
    void ToggleIme();

    // ── Tray icon management ───────────────────────────────
    void AddTrayIcon();
    void UpdateTrayIcon();
    void RemoveTrayIcon();
    void ShowContextMenu();
    void ShowBalloon(bool imeDisabled);

    // ── Icon drawing ───────────────────────────────────────
    HICON CreateTrayIcon(Gdiplus::Color color, const wchar_t* text);

    // ── Config persistence (INI file) ──────────────────────
    void LoadSettings();
    void SaveSettings();

    // ── Auto-start ─────────────────────────────────────────
    void SetAutoStart(bool enable);
    void UpdateAutoStartState();
    void OnAutoStart();

    // ── Exit ───────────────────────────────────────────────
    void OnExit();

    // ── Data ───────────────────────────────────────────────
    HINSTANCE        m_hInstance;
    HWND             m_hWnd;
    NOTIFYICONDATAW  m_nid;
    AppSettings      m_settings;
    HICON            m_hIconNormal;
    HICON            m_hIconDisabled;
    UINT             m_uTaskbarRestartMsg;
    bool             m_initialized;

    wchar_t m_configDir[MAX_PATH];
    wchar_t m_configFile[MAX_PATH];

    // Window class atom (registered once per process)
    static ATOM s_wndClassAtom;
};
