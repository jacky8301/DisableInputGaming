#include "pch.h"
#include "TrayIcon.h"
#include "Resource.h"

namespace {
    constexpr auto className = L"DisableInputGaming_TrayWnd";
    constexpr auto appName = L"DisableInputGaming";
    constexpr auto runKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    constexpr UINT trayCallback = WM_APP + 1;
    constexpr UINT_PTR retryTimer = 1;
    constexpr UINT_PTR layoutTimer = 2;

    std::optional<bool> AutoStartState(const std::wstring& command)
    {
        wchar_t value[1024]{};
        DWORD size = sizeof(value);
        const LSTATUS status = RegGetValueW(HKEY_CURRENT_USER, runKey, appName,
            RRF_RT_REG_SZ, nullptr, value, &size);
        if (status == ERROR_FILE_NOT_FOUND) return false;
        if (status != ERROR_SUCCESS) return std::nullopt;
        return _wcsicmp(value, command.c_str()) == 0;
    }
}

TrayIcon::TrayIcon(HINSTANCE instance, const std::wstring& file)
    : m_instance(instance), m_ime(file), m_file(file)
{
}

TrayIcon::~TrayIcon()
{
    if (!m_exiting && m_ime.IsDisabled()) m_ime.Restore();
    RemoveTrayIcon();
    if (m_hWnd) DestroyWindow(m_hWnd);
    if (m_normal) DestroyIcon(m_normal);
    if (m_disabled) DestroyIcon(m_disabled);
}

BOOL TrayIcon::Initialize()
{
    m_restartMsg = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = m_instance;
    wc.lpszClassName = className;
    if (!m_restartMsg || !RegisterClassW(&wc)) return FALSE;

    m_hWnd = CreateWindowExW(0, className, L"", WS_POPUP, 0, 0, 0, 0,
                            nullptr, nullptr, m_instance, this);
    if (!m_hWnd) return FALSE;

    wchar_t path[MAX_PATH]{};
    const DWORD count = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (count && count + 2 < MAX_PATH) m_runCommand = L"\"" + std::wstring(path) + L"\"";

    m_normal = CreateTrayIcon(Gdiplus::Color(76, 175, 80), L"中");
    m_disabled = CreateTrayIcon(Gdiplus::Color(244, 67, 54), L"EN");
    if (!m_normal || !m_disabled) return FALSE;
    m_nid.cbSize = sizeof(m_nid);
    m_nid.hWnd = m_hWnd;
    m_nid.uID = 1;
    m_nid.uCallbackMessage = trayCallback;

    const bool resumed = m_ime.Resume(Layout::Foreground());
    UpdateTrayIcon();
    SyncTimer();
    if (!resumed)
        ShowBalloon(L"加载输入法状态失败", L"请检查原键盘布局是否仍已安装，再尝试恢复。", NIIF_ERROR);
    return TRUE;
}

LRESULT CALLBACK TrayIcon::WndProc(HWND window, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_CREATE)
    {
        auto self = static_cast<TrayIcon*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->m_hWnd = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return 0;
    }
    auto self = reinterpret_cast<TrayIcon*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (self) return self->HandleMessage(msg, wParam, lParam);
    return DefWindowProcW(window, msg, wParam, lParam);
}

LRESULT TrayIcon::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == m_restartMsg)
    {
        m_added = false;
        UpdateTrayIcon();
        return 0;
    }
    switch (msg)
    {
    case trayCallback:
        if (lParam == WM_LBUTTONUP) ToggleIme(Layout::Foreground());
        if (lParam == WM_RBUTTONUP) ShowContextMenu();
        return 0;
    case WM_TIMER:
        if (wParam == retryTimer) UpdateTrayIcon();
        if (wParam == layoutTimer && m_ime.IsDisabled() && !m_ime.Restoring())
        {
            const bool success = m_ime.Enforce(Layout::Foreground());
            if (!success && !m_warned)
                ShowBalloon(L"前台切换失败", L"当前应用未接受英文布局。请检查权限或手动切换。", NIIF_WARNING);
            m_warned = !success;
        }
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDM_TOGGLE_IME: ToggleIme(Layout::Foreground()); break;
        case IDM_AUTO_START: OnAutoStart(); break;
        case IDM_EXIT: OnExit(); break;
        }
        return 0;
    case WM_CLOSE:
        OnExit();
        return 0;
    case WM_ENDSESSION:
        if (wParam) OnExit(true);
        return 0;
    }
    return DefWindowProcW(m_hWnd, msg, wParam, lParam);
}

void TrayIcon::UpdateTrayIcon()
{
    if (m_exiting) return;
    m_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    m_nid.hIcon = m_ime.IsDisabled() ? m_disabled : m_normal;
    wcscpy_s(m_nid.szTip, m_ime.Restoring() ? L"恢复未完成（点击重试）" :
             m_ime.IsDisabled() ? L"英文模式（点击恢复）" : L"输入法正常（点击切换到英文）");
    // Explorer 重启或图标丢失时重新添加。重复添加失败时尝试更新现有图标。
    m_added = (m_added && Shell_NotifyIconW(NIM_MODIFY, &m_nid)) ||
              Shell_NotifyIconW(NIM_ADD, &m_nid) || Shell_NotifyIconW(NIM_MODIFY, &m_nid);
    if (m_added) KillTimer(m_hWnd, retryTimer);
    else SetTimer(m_hWnd, retryTimer, 2000, nullptr);
}

void TrayIcon::RemoveTrayIcon()
{
    if (m_added) Shell_NotifyIconW(NIM_DELETE, &m_nid);
    m_added = false;
}

void TrayIcon::ShowBalloon(const wchar_t* title, const wchar_t* message, DWORD type)
{
    auto data = m_nid;
    data.uFlags = NIF_INFO;
    data.dwInfoFlags = type;
    wcscpy_s(data.szInfoTitle, title);
    wcscpy_s(data.szInfo, message);
    if (!Shell_NotifyIconW(NIM_MODIFY, &data)) UpdateTrayIcon();
}

void TrayIcon::SyncTimer()
{
    m_warned = false;
    if (m_ime.IsDisabled() && !m_ime.Restoring())
    {
        if (!SetTimer(m_hWnd, layoutTimer, 400, nullptr))
            ShowBalloon(L"无法持续检查输入法", L"请手动检查前台应用的布局。", NIIF_WARNING);
    }
    else KillTimer(m_hWnd, layoutTimer);
}

void TrayIcon::ToggleIme(HWND target)
{
    const bool restoring = m_ime.IsDisabled();
    const bool success = restoring ? m_ime.Restore() : m_ime.Disable(target);
    UpdateTrayIcon();
    SyncTimer();
    if (!success)
        ShowBalloon(restoring ? L"恢复输入法失败" : L"切换到英文失败",
            m_ime.Restoring() ? L"恢复未完成，请点击托盘图标重试。" :
            L"请检查英文键盘、窗口权限和配置目录写入权限。", NIIF_ERROR);
    else if (restoring)
        ShowBalloon(L"输入法已恢复", L"已退出英文模式。");
    else
        ShowBalloon(L"英文模式已开启", L"将定期检查前台应用的键盘布局，点击托盘图标恢复。");
}

void TrayIcon::ShowContextMenu()
{
    // 在菜单获取焦点前记录应用，避免向托盘窗口发送切换请求。
    HWND target = Layout::Foreground();
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, IDM_TOGGLE_IME,
                m_ime.Restoring() ? L"重试恢复" : m_ime.IsDisabled() ? L"恢复输入法" : L"禁用输入法");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    const auto enabled = AutoStartState(m_runCommand);
    AppendMenuW(menu, MF_STRING | (enabled.value_or(false) ? MF_CHECKED : MF_UNCHECKED),
                IDM_AUTO_START, L"开机自启");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"退出");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(m_hWnd);
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                        pt.x, pt.y, 0, m_hWnd, nullptr);
    PostMessageW(m_hWnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (command == IDM_TOGGLE_IME) ToggleIme(target);
    else if (command) SendMessageW(m_hWnd, WM_COMMAND, command, 0);
}

void TrayIcon::OnAutoStart()
{
    const auto enabled = AutoStartState(m_runCommand);
    if (!enabled || m_runCommand.empty())
    {
        ShowBalloon(L"无法设置开机自启", L"请检查程序路径长度和注册表读取权限。", NIIF_ERROR);
        return;
    }
    const bool enable = !*enabled;
    const LSTATUS status = enable
        ? RegSetKeyValueW(HKEY_CURRENT_USER, runKey, appName, REG_SZ, m_runCommand.c_str(),
                          static_cast<DWORD>((m_runCommand.size() + 1) * sizeof(wchar_t)))
        : RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, appName);
    if (status != ERROR_SUCCESS || AutoStartState(m_runCommand) != enable)
        ShowBalloon(L"开机自启设置失败", L"请检查注册表写入权限。", NIIF_ERROR);
    else if (!WritePrivateProfileStringW(L"Settings", L"AutoStart", enable ? L"1" : L"0", m_file.c_str()))
        ShowBalloon(L"配置保存失败", L"开机自启已更新，但无法同步本地配置。", NIIF_WARNING);
}

void TrayIcon::OnExit(bool endingSession)
{
    if (m_exiting) return;
    m_exiting = true;
    KillTimer(m_hWnd, layoutTimer);
    KillTimer(m_hWnd, retryTimer);
    if (!m_ime.Restore() && !endingSession)
    {
        if (MessageBoxW(m_hWnd, L"输入法未完全恢复。仍要退出并在下次启动时重试吗？",
                        appName, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
        {
            m_exiting = false;
            UpdateTrayIcon();
            return;
        }
    }
    RemoveTrayIcon();
    PostQuitMessage(0);
}

HICON TrayIcon::CreateTrayIcon(Gdiplus::Color color, const wchar_t* text)
{
    Gdiplus::Bitmap bitmap(32, 32, PixelFormat32bppARGB);
    Gdiplus::Graphics graphics(&bitmap);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    Gdiplus::SolidBrush background(color);
    graphics.FillEllipse(&background, 2, 2, 28, 28);
    Gdiplus::Font font(L"Microsoft YaHei", text[1] ? 9.0f : 11.0f, Gdiplus::FontStyleBold);
    Gdiplus::SolidBrush foreground(Gdiplus::Color::White);
    Gdiplus::StringFormat format;
    format.SetAlignment(Gdiplus::StringAlignmentCenter);
    format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    graphics.DrawString(text, -1, &font, Gdiplus::RectF(0, 0, 32, 32), &format, &foreground);
    HICON icon = nullptr;
    bitmap.GetHICON(&icon);
    return icon;
}
