#pragma once

#include "ImeSwitcher.h"
#include "TrayPanel.h"
#include <shellapi.h>

class TrayIcon
{
public:
    using Clock = std::time_t (*)();
    TrayIcon(HINSTANCE instance, const std::wstring& file, Clock clock = [] { return std::time(nullptr); });
    ~TrayIcon();
    BOOL Initialize(bool showPanel = false);
    HWND GetHwnd() const { return m_hWnd; }
    static bool ShowExisting();

private:
    static LRESULT CALLBACK WndProc(HWND window, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);
    void Command(UINT id, HWND target);
    void CheckLayout();
    void ToggleIme(HWND target, bool automatic = false);
    void UpdateTrayIcon();
    void RemoveTrayIcon();
    void ShowPanel();
    void ShowContextMenu(POINT anchor, const Panel::State& state);
    Panel::Mode Mode() const;
    Panel::State State() const;
    void RefreshPanel();
    void ShowBalloon(const wchar_t* title, const wchar_t* message, DWORD type = NIIF_INFO);
    void Error(const wchar_t* title, const wchar_t* message);
    void OnAutoStart();
    bool SetHotkey(bool enable);
    void SetDuration(unsigned minutes);
    bool SavePreference(const wchar_t* name, unsigned value) const;
    void OnExit(bool endingSession = false);
    bool SyncTimer();

    HINSTANCE m_instance;
    ImeSwitcher m_ime;
    Clock m_clock;
    TrayPanel m_panel;
    HWND m_hWnd = nullptr;
    HWND m_panelTarget = nullptr;
    DWORD m_panelThread = 0;
    NOTIFYICONDATAW m_nid{};
    HICON m_normal = nullptr;
    HICON m_disabled = nullptr;
    HICON m_attention = nullptr;
    UINT m_restartMsg = 0;
    bool m_added = false;
    bool m_version4 = false;
    bool m_warned = false;
    bool m_exiting = false;
    bool m_notify = true;
    bool m_hotkey = false;
    unsigned m_minutes = 0;
    std::wstring m_notice;
    std::wstring m_runCommand;
    std::wstring m_file;
};
