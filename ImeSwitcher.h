#pragma once

#include <windows.h>
#include <string>

/// Core IME switching logic using Win32 API.
/// Disables IME by switching the system to pure English keyboard layout,
/// and restores the original layout when re-enabled.
class ImeSwitcher
{
public:
    static bool IsDisabled()
    {
        // 读取前台窗口的实际布局，避免系统快捷键切换后状态失真。
        return GetCurrentLayoutHex() == ENGLISH_LAYOUT;
    }
    static std::wstring SavedLayoutHex() { return s_savedLayoutHex; }
    static void SetSavedLayoutHex(const std::wstring& layout) { s_savedLayoutHex = layout; }

    /// Human-readable name for the saved layout
    static std::wstring SavedLayoutName();

    /// Get the current keyboard layout as an 8-digit hex string
    static std::wstring GetCurrentLayoutHex();

    /// Toggle IME state. Returns true if IME is now disabled.
    static bool Toggle();

    /// Disable IME by switching system to English keyboard layout.
    static bool DisableIme();

    /// Restore the previously saved IME keyboard layout.
    static bool RestoreIme();

private:
    static bool s_isDisabled;
    static std::wstring s_savedLayoutHex;

    static const wchar_t* ENGLISH_LAYOUT;
};
