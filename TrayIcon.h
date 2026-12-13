#pragma once

#include "ImeSwitcher.h"
#include <gdiplus.h>
#include <optional>

class TrayIcon
{
public:
    TrayIcon(HINSTANCE instance, const std::wstring& file);
    ~TrayIcon();
    BOOL Initialize();
    HWND GetHwnd() const { return m_hWnd; }

private:
    static LRESULT CALLBACK WndProc(HWND window, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);
    void ToggleIme(HWND target);
    void UpdateTrayIcon();
    void RemoveTrayIcon();
    void ShowContextMenu();
    void ShowBalloon(const wchar_t* title, const wchar_t* message, DWORD type = NIIF_INFO);
    HICON CreateTrayIcon(Gdiplus::Color color, const wchar_t* text);
    void OnAutoStart();
    void OnExit(bool endingSession = false);
    void SyncTimer();

    HINSTANCE m_instance;
    ImeSwitcher m_ime;
    HWND m_hWnd = nullptr;
    NOTIFYICONDATAW m_nid{};
    HICON m_normal = nullptr;
    HICON m_disabled = nullptr;
    UINT m_restartMsg = 0;
    bool m_added = false;
    bool m_warned = false;
    bool m_exiting = false;
    std::wstring m_runCommand;
    std::wstring m_file;
};
