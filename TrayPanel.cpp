#include "pch.h"
#include "TrayPanel.h"
#include <commctrl.h>
#include <dwmapi.h>
#include <algorithm>

namespace {
    constexpr auto panelClass = L"DisableInputGaming_Panel";

    bool DarkTheme()
    {
        DWORD light = 1, size = sizeof(light);
        return RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size) == ERROR_SUCCESS && !light;
    }

    int WindowDpi(HWND window)
    {
        // 兼容尚未提供 GetDpiForWindow 的系统。
        using GetDpi = UINT(WINAPI*)(HWND);
        const auto getDpi = reinterpret_cast<GetDpi>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
        if (getDpi) return static_cast<int>(getDpi(window));
        HDC dc = GetDC(window);
        const int dpi = GetDeviceCaps(dc, LOGPIXELSX);
        ReleaseDC(window, dc);
        return dpi;
    }
}

namespace Panel {
    const wchar_t* Action(Mode mode)
    {
        if (mode == Mode::Pending) return L"重试恢复";
        return mode == Mode::Free ? L"开启英文模式" : L"恢复输入法";
    }

    std::wstring Label(UINT id, const State& state)
    {
        const auto toggle = [](const wchar_t* name, bool on) {
            return std::wstring(name) + (on ? L"，已开启" : L"，已关闭");
        };
        switch (id)
        {
        case IDM_TOGGLE_IME: return Action(state.mode);
        case IDM_HOTKEY: return toggle(L"切换快捷键 Ctrl + Alt + E", state.hotkey);
        case IDM_NOTIFY: return toggle(L"切换通知", state.notify);
        case IDM_AUTO_START: return state.startup ? toggle(L"开机自启", *state.startup) : L"开机自启，不可用";
        case IDM_EXIT: return L"退出程序";
        case IDM_CLOSE_PANEL: return L"关闭面板";
        }
        const size_t index = id - IDM_DURATION;
        if (index >= minutes.size()) return {};
        return std::wstring(L"自动恢复，") + durations[index] + (state.duration == minutes[index] ? L"，已选中" : L"");
    }

    std::wstring Countdown(const State& state, std::time_t now)
    {
        if (state.mode == Mode::Pending) return L"等待重试";
        if (state.mode == Mode::Free) return state.duration ? L"开启英文模式后计时" : L"";
        if (!state.deadline) return L"";
        const auto left = std::max<std::time_t>(0, state.deadline - now);
        wchar_t value[48]{};
        swprintf_s(value, L"剩余 %02lld:%02lld:%02lld", left / 3600, left / 60 % 60, left % 60);
        return value;
    }

    RECT Bounds(const Item& item, int dpi)
    {
        return { MulDiv(item.x, dpi, 96), MulDiv(item.y, dpi, 96),
                 MulDiv(item.x + item.w, dpi, 96), MulDiv(item.y + item.h, dpi, 96) };
    }

    RECT Placement(POINT anchor, RECT work, int& dpi)
    {
        // 先适配可用工作区，再定位，兼顾竖向任务栏、负坐标屏幕和高缩放。
        const int margin = std::min<LONG>({ 8, (work.right - work.left) / 4, (work.bottom - work.top) / 4 });
        const int w = work.right - work.left - margin * 2;
        const int h = work.bottom - work.top - margin * 2;
        if (w < 5 || h < 6) return work;
        dpi = std::max(1, std::min({ dpi, w * 96 / width, h * 96 / height }));
        const int cx = MulDiv(width, dpi, 96), cy = MulDiv(height, dpi, 96);
        const int x = std::clamp<int>(anchor.x - cx / 2, work.left + margin, work.right - margin - cx);
        int y = anchor.y - cy - margin;
        if (y < work.top + margin && anchor.y + cy + margin <= work.bottom) y = anchor.y + margin;
        y = std::clamp<int>(y, work.top + margin, work.bottom - margin - cy);
        return { x, y, x + cx, y + cy };
    }
}

bool TrayPanel::Create(HWND owner, POINT anchor)
{
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpfnWndProc = WindowProc;
    wc.lpszClassName = panelClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.style = CS_DROPSHADOW;
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
    if (!CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, panelClass, L"游戏输入助手",
                         WS_POPUP | WS_CLIPCHILDREN, anchor.x, anchor.y, 1, 1, owner, nullptr, wc.hInstance, this))
        return false;

    // 保持旧版 SDK 可编译。Windows 11 支持 DWMWA_WINDOW_CORNER_PREFERENCE 和 DWMWCP_ROUND。
    constexpr DWORD cornerPreference = 33, rounded = 2;
    DwmSetWindowAttribute(m_window, cornerPreference, &rounded, sizeof(rounded));
    for (const auto& item : Panel::items)
    {
        HWND button = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            0, 0, 1, 1, m_window, reinterpret_cast<HMENU>(static_cast<UINT_PTR>(item.id)), wc.hInstance, nullptr);
        if (!button || !SetWindowSubclass(button, ButtonProc, item.id, reinterpret_cast<DWORD_PTR>(this)))
        {
            DestroyWindow(m_window);
            return false;
        }
    }
    return true;
}

void TrayPanel::Position(int dpi)
{
    MONITORINFO monitor{ sizeof(monitor) };
    if (!GetMonitorInfoW(MonitorFromPoint(m_anchor, MONITOR_DEFAULTTONEAREST), &monitor)) return;
    const RECT bounds = Panel::Placement(m_anchor, monitor.rcWork, dpi);
    m_dpi = dpi;
    SetWindowPos(m_window, HWND_TOPMOST, bounds.left, bounds.top, bounds.right - bounds.left,
                 bounds.bottom - bounds.top, SWP_NOACTIVATE);
    const int size = MulDiv(26, dpi, 96);
    m_icon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APPICON),
                                          IMAGE_ICON, size, size, LR_SHARED));
    for (const auto& item : Panel::items)
    {
        const RECT r = Panel::Bounds(item, dpi);
        MoveWindow(GetDlgItem(m_window, item.id), r.left, r.top, r.right - r.left, r.bottom - r.top, FALSE);
    }
}

bool TrayPanel::Show(HWND owner, POINT anchor, const Panel::State& state)
{
    HIGHCONTRASTW hc{ sizeof(hc) };
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON))
        return false;
    if (!m_window && !Create(owner, anchor)) return false;
    if (!Visible())
        SetWindowPos(m_window, nullptr, anchor.x, anchor.y, 1, 1, SWP_NOACTIVATE | SWP_NOZORDER);
    m_anchor = anchor;
    Position(WindowDpi(m_window));
    m_keyboard = false;
    m_hover = nullptr;
    m_state.dark = DarkTheme();
    Update(state);
    ShowWindow(m_window, SW_SHOW);
    SetForegroundWindow(m_window);
    SetFocus(GetDlgItem(m_window, IDM_TOGGLE_IME));
    return true;
}

void TrayPanel::Hide()
{
    if (Visible()) ShowWindow(m_window, SW_HIDE);
}

void TrayPanel::Update(const Panel::State& state)
{
    if (m_state.mode != state.mode)
    {
        // 按住主按钮时若自动恢复，松开鼠标不能再次开启英文模式。
        const HWND primary = GetDlgItem(m_window, IDM_TOGGLE_IME);
        if (GetCapture() == primary) SendMessageW(primary, WM_CANCELMODE, 0, 0);
    }
    const bool dark = m_state.dark;
    m_state = state;
    m_state.dark = dark;
    m_countdown = Panel::Countdown(m_state, std::time(nullptr));
    for (const auto& item : Panel::items)
    {
        const HWND button = GetDlgItem(m_window, item.id);
        SetWindowTextW(button, Panel::Label(item.id, state).c_str());
        const bool disabled = (item.id >= IDM_DURATION && state.mode == Panel::Mode::Pending) ||
                              (item.id == IDM_AUTO_START && !state.startup);
        // 倒计时到期后，原来获得焦点的时长按钮可能被禁用。
        if (disabled && GetFocus() == button) SetFocus(GetDlgItem(m_window, IDM_TOGGLE_IME));
        EnableWindow(button, !disabled);
    }
    RedrawWindow(m_window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void TrayPanel::Tick(std::time_t now)
{
    if (!Visible() || !m_state.deadline) return;
    const auto countdown = Panel::Countdown(m_state, now);
    if (countdown == m_countdown) return;
    m_countdown = countdown;
    const auto rect = Panel::Bounds({ 0, 165, 205, 185, 36 }, m_dpi);
    InvalidateRect(m_window, &rect, FALSE);
}

LRESULT CALLBACK TrayPanel::WindowProc(HWND window, UINT msg, WPARAM wParam, LPARAM lParam)
{
    auto self = reinterpret_cast<TrayPanel*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (msg == WM_NCCREATE)
    {
        self = static_cast<TrayPanel*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->m_window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (msg == WM_NCDESTROY && self)
    {
        self->m_window = nullptr;
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        return DefWindowProcW(window, msg, wParam, lParam);
    }
    if (self) return self->Handle(msg, wParam, lParam);
    return DefWindowProcW(window, msg, wParam, lParam);
}

LRESULT TrayPanel::Handle(UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_CLOSE:
        Hide();
        SendMessageW(GetWindow(m_window, GW_OWNER), Panel::dismiss, 0, 0);
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE) Hide();
        return 0;
    case WM_SETTINGCHANGE:
        m_state.dark = DarkTheme();
        RedrawWindow(m_window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
        return 0;
    case WM_DPICHANGED:
        if (Visible()) Position(HIWORD(wParam));
        return 0;
    case WM_DISPLAYCHANGE:
        Hide();
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(m_window, &ps);
        Panel::Paint(dc, m_dpi, m_state, m_countdown, m_icon);
        EndPaint(m_window, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        Panel::Paint(reinterpret_cast<HDC>(wParam), m_dpi, m_state, m_countdown, m_icon);
        return 0;
    case WM_DRAWITEM:
    {
        const auto& draw = *reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
        for (const auto& item : Panel::items)
            if (item.id == draw.CtlID)
            {
                Panel::PaintItem(draw.hDC, m_dpi, m_state, item, draw.hwndItem == m_hover,
                    draw.itemState & ODS_SELECTED, m_keyboard && (draw.itemState & ODS_FOCUS),
                    draw.itemState & ODS_DISABLED);
                return TRUE;
            }
        break;
    }
    case WM_COMMAND:
        if (HIWORD(wParam) == BN_CLICKED)
        {
            if (LOWORD(wParam) == IDM_CLOSE_PANEL) SendMessageW(m_window, WM_CLOSE, 0, 0);
            else SendMessageW(GetWindow(m_window, GW_OWNER), WM_COMMAND, LOWORD(wParam), lParam);
        }
        return 0;
    }
    return DefWindowProcW(m_window, msg, wParam, lParam);
}

LRESULT CALLBACK TrayPanel::ButtonProc(HWND button, UINT msg, WPARAM wParam, LPARAM lParam,
                                     UINT_PTR id, DWORD_PTR data)
{
    auto self = reinterpret_cast<TrayPanel*>(data);
    switch (msg)
    {
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return TRUE;
    case WM_MOUSEMOVE:
        if (self->m_hover != button)
        {
            self->m_hover = button;
            TRACKMOUSEEVENT track{ sizeof(track), TME_LEAVE, button };
            TrackMouseEvent(&track);
            InvalidateRect(button, nullptr, FALSE);
        }
        break;
    case WM_MOUSELEAVE:
        if (self->m_hover == button) self->m_hover = nullptr;
        InvalidateRect(button, nullptr, FALSE);
        break;
    case WM_LBUTTONDOWN:
        self->m_keyboard = false;
        break;
    case WM_KEYDOWN:
        self->m_keyboard = true;
        if (wParam == VK_ESCAPE) return SendMessageW(self->m_window, WM_CLOSE, 0, 0);
        if (wParam == VK_RETURN)
        {
            if (!(lParam & (1L << 30))) SendMessageW(button, BM_CLICK, 0, 0);
            return 0;
        }
        if (wParam == VK_TAB || (wParam >= VK_LEFT && wParam <= VK_DOWN))
        {
            const bool back = wParam == VK_LEFT || wParam == VK_UP ||
                              (wParam == VK_TAB && GetKeyState(VK_SHIFT) < 0);
            SetFocus(GetNextDlgTabItem(self->m_window, button, back));
            return 0;
        }
        break;
    case WM_CHAR:
        if (wParam == VK_RETURN || wParam == VK_ESCAPE || wParam == VK_TAB) return 0;
        break;
    case WM_NCDESTROY:
        RemoveWindowSubclass(button, ButtonProc, id);
        break;
    }
    return DefSubclassProc(button, msg, wParam, lParam);
}
