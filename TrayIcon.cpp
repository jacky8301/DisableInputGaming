#include "pch.h"
#include "TrayIcon.h"
#include <algorithm>

namespace {
    constexpr auto className = L"DisableInputGaming_TrayWnd";
    constexpr auto appName = L"DisableInputGaming";
    constexpr auto runKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    constexpr auto preferences = L"Preferences";
    constexpr auto background = L" --background";
    constexpr UINT trayCallback = WM_APP + 1;
    constexpr UINT openPanel = WM_APP + 2;
    constexpr UINT_PTR retryTimer = 1;
    constexpr UINT_PTR layoutTimer = 2;
    constexpr int toggleHotkey = 1;

    const wchar_t* Advice(SwitchIssue issue)
    {
        switch (issue)
        {
        case SwitchIssue::Original: return L"请确认原键盘布局仍已安装。";
        case SwitchIssue::English: return L"请先在系统设置中添加美式键盘。";
        case SwitchIssue::DefaultLayout: return L"系统拒绝更改默认布局，请重试。";
        case SwitchIssue::Window: return L"应用未响应或拒绝切换，请检查权限。";
        case SwitchIssue::Settings: return L"配置保存失败，请检查目录写入权限。";
        case SwitchIssue::UnsavedRestore: return L"恢复状态未保存，请修复写入权限后重试。";
        case SwitchIssue::Record: return L"恢复记录损坏，请检查配置文件后重试。";
        case SwitchIssue::Timeout: return L"部分窗口尚未恢复，请重试。";
        default: return L"请检查键盘布局后重试。";
        }
    }

    std::optional<bool> AutoStartState(const std::wstring& command, bool* legacy = nullptr)
    {
        if (command.empty()) return std::nullopt;
        wchar_t value[1024]{};
        DWORD size = sizeof(value);
        const LSTATUS status = RegGetValueW(HKEY_CURRENT_USER, runKey, appName,
            RRF_RT_REG_SZ, nullptr, value, &size);
        if (status == ERROR_FILE_NOT_FOUND) return false;
        if (status != ERROR_SUCCESS) return std::nullopt;
        const bool old = _wcsicmp(value, command.c_str()) == 0;
        if (legacy) *legacy = old;
        return old || _wcsicmp(value, (command + background).c_str()) == 0;
    }

    HICON Badge(bool warning)
    {
        using namespace Gdiplus;
        Bitmap bitmap(32, 32, PixelFormat32bppARGB);
        Graphics g(&bitmap);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        GraphicsPath shape;
        shape.AddArc(0, 0, 14, 14, 180, 90);
        shape.AddArc(17, 0, 14, 14, 270, 90);
        shape.AddArc(17, 17, 14, 14, 0, 90);
        shape.AddArc(0, 17, 14, 14, 90, 90);
        shape.CloseFigure();
        LinearGradientBrush fill(Point(0, 0), Point(24, 32),
            warning ? Color(255, 202, 93) : Color(122, 83, 249),
            warning ? Color(255, 156, 52) : Color(75, 43, 202));
        g.FillPath(&fill, &shape);
        Font font(L"Segoe UI", warning ? 26.f : 19.f, FontStyleBold, UnitPixel);
        SolidBrush foreground(warning ? Color(65, 29, 3) : Color(255, 255, 255));
        StringFormat format(StringFormat::GenericTypographic());
        format.SetAlignment(StringAlignmentCenter);
        format.SetLineAlignment(StringAlignmentCenter);
        format.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoClip);
        g.DrawString(warning ? L"!" : L"EN", -1, &font, RectF(0, -1, 32, 32), &format, &foreground);
        HICON icon = nullptr;
        bitmap.GetHICON(&icon);
        return icon;
    }
}

TrayIcon::TrayIcon(HINSTANCE instance, const std::wstring& file, Clock clock)
    : m_instance(instance), m_ime(file), m_clock(clock), m_file(file)
{
}

TrayIcon::~TrayIcon()
{
    if (m_hotkey) UnregisterHotKey(m_hWnd, toggleHotkey);
    if (!m_exiting && m_ime.IsDisabled()) m_ime.Restore();
    RemoveTrayIcon();
    if (m_hWnd) DestroyWindow(m_hWnd);
    if (m_normal) DestroyIcon(m_normal);
    if (m_disabled) DestroyIcon(m_disabled);
    if (m_attention) DestroyIcon(m_attention);
}

bool TrayIcon::ShowExisting()
{
    const HWND window = FindWindowW(className, nullptr);
    if (!window) return false;
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    AllowSetForegroundWindow(process);
    return PostMessageW(window, openPanel, 0, 0) != FALSE;
}

BOOL TrayIcon::Initialize(bool showPanel)
{
    m_restartMsg = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = m_instance;
    wc.lpszClassName = className;
    if (!m_restartMsg || (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)) return FALSE;

    m_hWnd = CreateWindowExW(0, className, L"", WS_POPUP, 0, 0, 0, 0,
                            nullptr, nullptr, m_instance, this);
    if (!m_hWnd) return FALSE;

    wchar_t path[MAX_PATH]{};
    const DWORD count = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (count && count + 2 < MAX_PATH) m_runCommand = L"\"" + std::wstring(path) + L"\"";

    m_normal = static_cast<HICON>(LoadImageW(m_instance, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, 32, 32, 0));
    m_disabled = Badge(false);
    m_attention = Badge(true);
    if (!m_normal || !m_disabled || !m_attention) return FALSE;
    m_nid.cbSize = sizeof(m_nid);
    m_nid.hWnd = m_hWnd;
    m_nid.uID = 1;
    m_nid.uCallbackMessage = trayCallback;

    m_notify = GetPrivateProfileIntW(preferences, L"Notify", 1, m_file.c_str()) != 0;
    const unsigned duration = GetPrivateProfileIntW(preferences, L"Minutes", 0, m_file.c_str());
    if (std::find(Panel::minutes.begin(), Panel::minutes.end(), duration) != Panel::minutes.end())
        m_minutes = duration;
    const bool resumed = m_ime.Resume(Layout::Foreground(), m_clock());
    UpdateTrayIcon();
    if (GetPrivateProfileIntW(preferences, L"Hotkey", 0, m_file.c_str())) SetHotkey(true);
    if (!resumed) Error(L"加载输入法状态失败", Advice(m_ime.LastIssue()));
    SyncTimer();
    if (showPanel)
    {
        // 旧自启项没有启动参数，保留原有的静默行为，不在启动时擅自修改注册表。
        bool legacy = false;
        AutoStartState(m_runCommand, &legacy);
        if (!legacy) PostMessageW(m_hWnd, openPanel, 0, 0);
    }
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
    if (m_exiting) return msg == WM_CLOSE ? 0 : DefWindowProcW(m_hWnd, msg, wParam, lParam);
    if (msg == m_restartMsg)
    {
        m_added = false;
        UpdateTrayIcon();
        return 0;
    }
    switch (msg)
    {
    case trayCallback:
    {
        // 第四版回调已把鼠标和键盘操作合并。不要再次响应同一次单击的鼠标抬起消息。
        const auto event = LOWORD(lParam);
        if (m_version4 ? event == NIN_SELECT || event == NIN_KEYSELECT : event == WM_LBUTTONUP)
            ToggleIme(Layout::Foreground());
        if (event == NIN_BALLOONUSERCLICK || (m_version4 ? event == WM_CONTEXTMENU : event == WM_RBUTTONUP))
            ShowPanel();
        return 0;
    }
    case openPanel:
        ShowPanel();
        return 0;
    case Panel::dismiss:
        Shell_NotifyIconW(NIM_SETFOCUS, &m_nid);
        return 0;
    case WM_HOTKEY:
        if (wParam == toggleHotkey && m_hotkey) ToggleIme(Layout::Foreground());
        return 0;
    case WM_TIMER:
        if (wParam == retryTimer) UpdateTrayIcon();
        if (wParam == layoutTimer) CheckLayout();
        return 0;
    case WM_TIMECHANGE:
        CheckLayout();
        return 0;
    case WM_COMMAND:
        Command(LOWORD(wParam), lParam ? m_panelTarget : Layout::Foreground());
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

void TrayIcon::Command(UINT id, HWND target)
{
    m_notice.clear();
    switch (id)
    {
    case IDM_TOGGLE_IME:
        if (target == m_panelTarget && Layout::Thread(target) != m_panelThread) target = nullptr;
        ToggleIme(target);
        return;
    case IDM_AUTO_START: OnAutoStart(); break;
    case IDM_HOTKEY:
        if (SetHotkey(!m_hotkey) && !SavePreference(L"Hotkey", m_hotkey))
        {
            SetHotkey(!m_hotkey);
            Error(L"快捷键设置未保存", L"请检查配置目录写入权限。");
        }
        break;
    case IDM_NOTIFY:
        if (SavePreference(L"Notify", !m_notify)) m_notify = !m_notify;
        else Error(L"通知设置未保存", L"请检查配置目录写入权限。");
        break;
    case IDM_EXIT: OnExit(); return;
    default:
        if (id >= IDM_DURATION && id - IDM_DURATION < Panel::minutes.size())
            SetDuration(Panel::minutes[id - IDM_DURATION]);
        break;
    }
    RefreshPanel();
}

Panel::Mode TrayIcon::Mode() const
{
    if (m_ime.Restoring()) return Panel::Mode::Pending;
    if (!m_ime.IsDisabled()) return Panel::Mode::Free;
    return m_warned ? Panel::Mode::Blocked : Panel::Mode::English;
}

Panel::State TrayIcon::State() const
{
    auto notice = m_notice;
    if (notice.empty() && (m_warned || m_ime.Restoring())) notice = Advice(m_ime.LastIssue());
    return { Mode(), m_minutes, m_ime.RestoreAt(), m_hotkey, m_notify, AutoStartState(m_runCommand), notice };
}

void TrayIcon::RefreshPanel()
{
    if (m_panel.Visible()) m_panel.Update(State());
}

void TrayIcon::UpdateTrayIcon()
{
    if (m_exiting) return;
    m_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    const auto mode = Mode();
    m_nid.hIcon = mode == Panel::Mode::Free ? m_normal : mode == Panel::Mode::English ? m_disabled : m_attention;
    const wchar_t* name = mode == Panel::Mode::Pending ? L"恢复未完成" : mode == Panel::Mode::Blocked ?
        L"前台切换受阻" : mode == Panel::Mode::English ? L"英文模式" : L"自由输入";
    std::wstring tip = std::wstring(L"游戏输入助手 · ") + name;
    if (m_ime.RestoreAt() && !m_ime.Restoring())
    {
        const auto deadline = m_ime.RestoreAt();
        std::tm local{};
        wchar_t time[32]{};
        if (!localtime_s(&local, &deadline) && wcsftime(time, 32, L" · %H:%M 自动恢复", &local)) tip += time;
    }
    tip += L"\n左键";
    tip += Panel::Action(mode);
    tip += L" · 右键打开面板";
    wcscpy_s(m_nid.szTip, tip.c_str());

    // Explorer 重启后需要重新协商回调版本，失败时兼容传统托盘消息。
    if (!m_added || !Shell_NotifyIconW(NIM_MODIFY, &m_nid))
    {
        m_added = Shell_NotifyIconW(NIM_ADD, &m_nid) || Shell_NotifyIconW(NIM_MODIFY, &m_nid);
        m_nid.uVersion = NOTIFYICON_VERSION_4;
        m_version4 = m_added && Shell_NotifyIconW(NIM_SETVERSION, &m_nid);
    }
    if (m_added) KillTimer(m_hWnd, retryTimer);
    else SetTimer(m_hWnd, retryTimer, 2000, nullptr);
    RefreshPanel();
}

void TrayIcon::RemoveTrayIcon()
{
    if (m_added) Shell_NotifyIconW(NIM_DELETE, &m_nid);
    m_added = false;
}

void TrayIcon::ShowBalloon(const wchar_t* title, const wchar_t* message, DWORD type)
{
    if (type == NIIF_INFO && !m_notify) return;
    auto data = m_nid;
    data.uFlags = NIF_INFO;
    data.dwInfoFlags = type;
    wcscpy_s(data.szInfoTitle, title);
    wcscpy_s(data.szInfo, message);
    if (!Shell_NotifyIconW(NIM_MODIFY, &data)) UpdateTrayIcon();
}

void TrayIcon::Error(const wchar_t* title, const wchar_t* message)
{
    m_notice = message;
    RefreshPanel();
    ShowBalloon(title, message, NIIF_ERROR);
}

bool TrayIcon::SyncTimer()
{
    m_warned = false;
    if (!m_ime.IsDisabled() || m_ime.Restoring())
    {
        KillTimer(m_hWnd, layoutTimer);
        return true;
    }
    if (SetTimer(m_hWnd, layoutTimer, 400, nullptr)) return true;

    // 无法检查到期时间时立即回滚，不能留下已承诺定时恢复的英文模式。
    m_ime.Restore();
    UpdateTrayIcon();
    Error(L"无法启动定时检查", m_ime.Restoring() ? L"请单击重试恢复原布局。" : L"已恢复原布局，请稍后重试。");
    return false;
}

void TrayIcon::CheckLayout()
{
    if (!m_ime.IsDisabled() || m_ime.Restoring()) return;
    const auto now = m_clock();
    if (m_ime.RestoreDue(now))
    {
        ToggleIme(nullptr, true);
        return;
    }

    m_panel.Tick(now);
    HWND window = Layout::Foreground();
    if (!window) return;
    const bool failed = !m_ime.Enforce(window);
    if (failed == m_warned) return;
    m_warned = failed;
    UpdateTrayIcon();
    if (failed)
        ShowBalloon(L"前台切换受阻", Advice(m_ime.LastIssue()), NIIF_WARNING);
}

void TrayIcon::ToggleIme(HWND target, bool automatic)
{
    m_notice.clear();
    const bool restoring = m_ime.IsDisabled();
    const auto deadline = m_minutes ? m_clock() + m_minutes * 60 : 0;
    const bool success = restoring ? m_ime.Restore() : m_ime.Disable(target, deadline);
    if (!SyncTimer()) return;
    UpdateTrayIcon();
    if (!success)
        Error(restoring ? L"恢复输入法失败" : L"切换到英文失败", Advice(m_ime.LastIssue()));
    else if (restoring)
        ShowBalloon(automatic ? L"输入法已自动恢复" : L"输入法已恢复", L"已退出英文模式。");
    else
    {
        const auto message = m_minutes ? std::to_wstring(m_minutes) + L" 分钟后自动恢复，单击托盘图标可提前恢复。" :
            std::wstring(L"前台应用将保持美式键盘布局，单击托盘图标恢复。");
        ShowBalloon(L"英文模式已开启", message.c_str());
    }
}

bool TrayIcon::SavePreference(const wchar_t* name, unsigned value) const
{
    return WritePrivateProfileStringW(preferences, name, std::to_wstring(value).c_str(), m_file.c_str()) != FALSE;
}

void TrayIcon::SetDuration(unsigned minutes)
{
    if (m_ime.Restoring() || minutes == m_minutes) return;
    if (!SavePreference(L"Minutes", minutes))
    {
        Error(L"无法保存时长", L"请检查配置目录写入权限。");
        return;
    }
    if (m_ime.IsDisabled() && !m_ime.Reschedule(minutes ? m_clock() + minutes * 60 : 0))
    {
        SavePreference(L"Minutes", m_minutes);
        Error(L"无法更新计时", L"本次时长未变，请检查配置目录权限。");
        return;
    }
    m_minutes = minutes;
    if (m_ime.IsDisabled()) UpdateTrayIcon();
}

bool TrayIcon::SetHotkey(bool enable)
{
    if (enable == m_hotkey) return true;
    const BOOL ok = enable ? RegisterHotKey(m_hWnd, toggleHotkey, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'E') :
                             UnregisterHotKey(m_hWnd, toggleHotkey);
    if (!ok)
    {
        Error(L"设置快捷键失败", enable ? L"Ctrl + Alt + E 不可用，可能已被占用。" : L"无法释放快捷键，请重试。");
        return false;
    }
    m_hotkey = enable;
    return true;
}

void TrayIcon::ShowPanel()
{
    if (!m_panel.Visible())
    {
        // 在弹出面板前记录前台应用，实际使用时再校验窗口所属线程。
        m_panelTarget = Layout::Foreground();
        m_panelThread = Layout::Thread(m_panelTarget);
    }
    POINT anchor{};
    NOTIFYICONIDENTIFIER id{ sizeof(id), m_hWnd, m_nid.uID };
    RECT rect{};
    if (SUCCEEDED(Shell_NotifyIconGetRect(&id, &rect)))
        anchor = { (rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2 };
    else GetCursorPos(&anchor);

    const auto state = State();
    if (!m_panel.Show(m_hWnd, anchor, state)) ShowContextMenu(anchor, state);
}

void TrayIcon::ShowContextMenu(POINT anchor, const Panel::State& state)
{
    // 高对比度模式或面板创建失败时仍可使用全部命令。
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, IDM_TOGGLE_IME, Panel::Action(state.mode));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    for (UINT i = 0; i < Panel::minutes.size(); ++i)
    {
        const auto text = std::wstring(L"自动恢复 · ") + Panel::durations[i];
        AppendMenuW(menu, MF_STRING | (state.duration == Panel::minutes[i] ? MF_CHECKED : 0) |
            (state.mode == Panel::Mode::Pending ? MF_GRAYED : 0), IDM_DURATION + i, text.c_str());
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (state.hotkey ? MF_CHECKED : 0), IDM_HOTKEY, L"切换快捷键\tCtrl + Alt + E");
    AppendMenuW(menu, MF_STRING | (state.notify ? MF_CHECKED : 0), IDM_NOTIFY, L"切换通知");
    AppendMenuW(menu, MF_STRING | (state.startup.value_or(false) ? MF_CHECKED : 0) |
                (state.startup ? 0 : MF_GRAYED), IDM_AUTO_START, L"开机自启");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"退出");
    SetForegroundWindow(m_hWnd);
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                        anchor.x, anchor.y, 0, m_hWnd, nullptr);
    PostMessageW(m_hWnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
    // 菜单显示期间可能恰好到期，避免把原本的恢复命令误当成重新开启。
    if (command == IDM_TOGGLE_IME && (state.mode != Panel::Mode::Free) != m_ime.IsDisabled()) return;
    if (command) Command(command, m_panelTarget);
}

void TrayIcon::OnAutoStart()
{
    const auto enabled = AutoStartState(m_runCommand);
    if (!enabled)
    {
        Error(L"无法设置开机自启", L"请检查程序路径长度和注册表读取权限。");
        return;
    }
    const bool enable = !*enabled;
    const auto command = m_runCommand + background;
    if (enable && command.size() >= MAX_PATH)
    {
        Error(L"无法设置开机自启", L"程序路径过长，请移到较短的路径。");
        return;
    }
    const LSTATUS status = enable
        ? RegSetKeyValueW(HKEY_CURRENT_USER, runKey, appName, REG_SZ, command.c_str(),
                          static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)))
        : RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, appName);
    if (status != ERROR_SUCCESS || AutoStartState(m_runCommand) != enable)
        Error(L"开机自启设置失败", L"请检查注册表写入权限。");
    else if (!WritePrivateProfileStringW(L"Settings", L"AutoStart", enable ? L"1" : L"0", m_file.c_str()))
        ShowBalloon(L"配置保存失败", L"开机自启已更新，但无法同步本地配置。", NIIF_WARNING);
}

void TrayIcon::OnExit(bool endingSession)
{
    if (m_exiting) return;
    m_exiting = true;
    m_panel.Hide();
    KillTimer(m_hWnd, layoutTimer);
    KillTimer(m_hWnd, retryTimer);
    if (!m_ime.Restore() && !endingSession)
    {
        const auto prompt = m_ime.LastIssue() == SwitchIssue::UnsavedRestore
            ? L"无法保存恢复状态，下次启动可能重新开启英文模式。建议检查配置目录的写入权限后重试。\n仍要退出吗？"
            : L"输入法未完全恢复。仍要退出并在下次启动时重试吗？";
        if (MessageBoxW(m_hWnd, prompt,
                        L"游戏输入助手", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
        {
            m_exiting = false;
            m_notice.clear();
            UpdateTrayIcon();
            return;
        }
    }
    RemoveTrayIcon();
    PostQuitMessage(0);
}
