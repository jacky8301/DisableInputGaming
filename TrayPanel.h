#pragma once

#include <windows.h>
#include <array>
#include <ctime>
#include <optional>
#include <string>
#include "Resource.h"

namespace Panel {
    inline constexpr std::array<unsigned, 4> minutes{ 0, 30, 60, 120 };
    inline constexpr std::array<const wchar_t*, 4> durations{ L"手动", L"30 分钟", L"1 小时", L"2 小时" };
    inline constexpr int width = 368, height = 492;
    inline constexpr UINT dismiss = WM_APP + 3;

    enum class Mode { Free, English, Blocked, Pending };

    // 界面只消费状态副本，绘制和刷新倒计时都不触碰恢复记录。
    struct State {
        Mode mode = Mode::Free;
        unsigned duration = 0;
        std::time_t deadline = 0;
        bool hotkey = false;
        bool notify = true;
        std::optional<bool> startup;
        std::wstring notice;
        bool dark = false;
    };

    struct Item {
        UINT id;
        int x, y, w, h;
    };

    inline constexpr Item items[] = {
        { IDM_TOGGLE_IME, 36, 144, 144, 38 },
        { IDM_DURATION,      20, 244, 79, 36 },
        { IDM_DURATION + 1, 103, 244, 79, 36 },
        { IDM_DURATION + 2, 186, 244, 79, 36 },
        { IDM_DURATION + 3, 269, 244, 79, 36 },
        { IDM_HOTKEY, 10, 306, 348, 44 },
        { IDM_NOTIFY, 10, 350, 348, 44 },
        { IDM_AUTO_START, 10, 394, 348, 44 },
        { IDM_EXIT, 276, 450, 80, 36 },
        { IDM_CLOSE_PANEL, 314, 9, 38, 36 }
    };

    const wchar_t* Action(Mode mode);
    std::wstring Label(UINT id, const State& state);
    std::wstring Countdown(const State& state, std::time_t now);
    RECT Bounds(const Item& item, int dpi);
    RECT Placement(POINT anchor, RECT work, int& dpi);

    void Paint(HDC dc, int dpi, const State& state, const std::wstring& countdown, HICON icon);
    void PaintItem(HDC dc, int dpi, const State& state, const Item& item,
                   bool hot, bool pressed, bool focused, bool disabled);
}

class TrayPanel
{
public:
    bool Show(HWND owner, POINT anchor, const Panel::State& state);
    void Hide();
    bool Visible() const { return IsWindowVisible(m_window) != FALSE; }
    void Update(const Panel::State& state);
    void Tick(std::time_t now);

private:
    bool Create(HWND owner, POINT anchor);
    void Position(int dpi);
    static LRESULT CALLBACK WindowProc(HWND window, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK ButtonProc(HWND button, UINT msg, WPARAM wParam, LPARAM lParam,
                                       UINT_PTR id, DWORD_PTR data);
    LRESULT Handle(UINT msg, WPARAM wParam, LPARAM lParam);

    HWND m_window = nullptr;
    HWND m_hover = nullptr;
    POINT m_anchor{};
    int m_dpi = 96;
    Panel::State m_state;
    std::wstring m_countdown;
    HICON m_icon = nullptr;
    bool m_keyboard = false;
};
