#include "pch.h"
#include "TrayIcon.h"
#include "ImeSwitcher.h"
#include "Resource.h"

// ── Static member initialization ──────────────────────────────

ATOM TrayIcon::s_wndClassAtom = 0;

namespace {
    constexpr const wchar_t* WND_CLASS_NAME = L"DisableInputGaming_TrayWnd";
    constexpr const wchar_t* APP_NAME       = L"DisableInputGaming";
    constexpr const wchar_t* INI_SECTION    = L"Settings";
    constexpr const wchar_t* INI_IME_KEY    = L"ImeDisabled";
    constexpr const wchar_t* INI_AUTO_KEY   = L"AutoStart";
    constexpr const wchar_t* INI_LAYOUT_KEY = L"SavedLayoutHex";
    constexpr const wchar_t* AUTO_START_KEY =
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
}

// ── Construction / Destruction ────────────────────────────────

TrayIcon::TrayIcon(HINSTANCE hInstance)
    : m_hInstance(hInstance)
    , m_hWnd(nullptr)
    , m_hIconNormal(nullptr)
    , m_hIconDisabled(nullptr)
    , m_uTaskbarRestartMsg(0)
    , m_initialized(false)
{
    ZeroMemory(&m_nid,        sizeof(m_nid));
    ZeroMemory(m_configDir,   sizeof(m_configDir));
    ZeroMemory(m_configFile,  sizeof(m_configFile));
}

TrayIcon::~TrayIcon()
{
    if (m_hIconNormal)  DestroyIcon(m_hIconNormal);
    if (m_hIconDisabled) DestroyIcon(m_hIconDisabled);
}

// ── Initialize ────────────────────────────────────────────────

BOOL TrayIcon::Initialize()
{
    // 1. Register the taskbar-restart message (system-wide)
    m_uTaskbarRestartMsg = RegisterWindowMessage(L"TaskbarCreated");

    // 2. Register window class (once)
    if (s_wndClassAtom == 0)
    {
        WNDCLASSEXW wc = {};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = WndProc;
        wc.hInstance     = m_hInstance;
        wc.lpszClassName = WND_CLASS_NAME;
        s_wndClassAtom = RegisterClassExW(&wc);
        if (s_wndClassAtom == 0)
            return FALSE;
    }

    // 3. Create hidden window (passes 'this' via lpParam → WM_CREATE)
    m_hWnd = CreateWindowExW(
        0, WND_CLASS_NAME, L"",
        WS_POPUP,
        0, 0, 0, 0,
        nullptr, nullptr, m_hInstance, this);

    if (!m_hWnd)
        return FALSE;

    // 4. Set up config directory
    wchar_t localAppData[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPath(nullptr, CSIDL_LOCAL_APPDATA,
                                  nullptr, 0, localAppData)))
    {
        swprintf_s(m_configDir,  L"%s\\%s", localAppData, APP_NAME);
    }
    else
    {
        swprintf_s(m_configDir, L".\\%s", APP_NAME);
    }
    swprintf_s(m_configFile, L"%s\\settings.ini", m_configDir);

    // 5. Load saved settings
    LoadSettings();

    // 6. Draw tray icons programmatically
    m_hIconNormal   = CreateTrayIcon(Gdiplus::Color(76, 175, 80),  L"中");
    m_hIconDisabled = CreateTrayIcon(Gdiplus::Color(244, 67, 54), L"EN");

    // 7. Add the tray icon
    AddTrayIcon();

    // 8. Apply saved IME state on startup
    if (m_settings.ImeDisabled)
    {
        ImeSwitcher::SetSavedLayoutHex(m_settings.SavedLayoutHex);
        m_settings.ImeDisabled = ImeSwitcher::DisableIme();
        if (!m_settings.ImeDisabled)
            m_settings.SavedLayoutHex.clear();
    }

    // 9. Sync auto-start state with registry
    UpdateAutoStartState();

    m_initialized = true;
    UpdateTrayIcon();
    SaveSettings();
    return TRUE;
}

// ── Window Procedure ──────────────────────────────────────────

LRESULT CALLBACK TrayIcon::WndProc(HWND hWnd, UINT msg,
                                    WPARAM wParam, LPARAM lParam)
{
    // On WM_CREATE, stash 'this' pointer from CreateWindowEx lpParam
    if (msg == WM_CREATE)
    {
        CREATESTRUCT* cs = reinterpret_cast<CREATESTRUCT*>(lParam);
        TrayIcon* pThis = static_cast<TrayIcon*>(cs->lpCreateParams);
        SetWindowLongPtr(hWnd, GWLP_USERDATA,
                         reinterpret_cast<LONG_PTR>(pThis));
        pThis->m_hWnd = hWnd;
        return 0;
    }

    TrayIcon* pThis = reinterpret_cast<TrayIcon*>(
        GetWindowLongPtr(hWnd, GWLP_USERDATA));

    if (pThis)
        return pThis->HandleMessage(msg, wParam, lParam);

    return DefWindowProc(hWnd, msg, wParam, lParam);
}

LRESULT TrayIcon::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    // ── Tray icon events ──────────────────────────────────
    case WM_TRAY_CALLBACK:
        switch (lParam)
        {
        case WM_LBUTTONUP:
            ToggleIme();
            break;
        case WM_RBUTTONUP:
            ShowContextMenu();
            break;
        }
        return 0;

    // ── Context menu commands ─────────────────────────────
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDM_TOGGLE_IME:  ToggleIme();    break;
        case IDM_AUTO_START:  OnAutoStart();  break;
        case IDM_EXIT:        OnExit();       break;
        }
        return 0;

    // ── Explorer restart → re-add tray icon ───────────────
    default:
        // Check against registered taskbar-restart message
        if (msg == m_uTaskbarRestartMsg)
        {
            AddTrayIcon();
            return 0;
        }
        break;
    }

    return DefWindowProc(m_hWnd, msg, wParam, lParam);
}

// ── Tray Icon Management ──────────────────────────────────────

void TrayIcon::AddTrayIcon()
{
    m_nid.cbSize           = sizeof(NOTIFYICONDATAW);
    m_nid.hWnd             = m_hWnd;
    m_nid.uID              = 1;
    m_nid.uFlags           = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    m_nid.uCallbackMessage = WM_TRAY_CALLBACK;
    m_nid.hIcon            = m_settings.ImeDisabled
                             ? m_hIconDisabled : m_hIconNormal;
    wcscpy_s(m_nid.szTip, m_settings.ImeDisabled
             ? L"输入法已禁用 (点击恢复)" : L"输入法正常");

    Shell_NotifyIcon(NIM_ADD, &m_nid);
}

void TrayIcon::UpdateTrayIcon()
{
    if (!m_initialized) return;

    bool disabled = ImeSwitcher::IsDisabled();
    m_nid.hIcon = disabled ? m_hIconDisabled : m_hIconNormal;
    wcscpy_s(m_nid.szTip, disabled
             ? L"输入法已禁用 (点击恢复)" : L"输入法正常");
    m_nid.uFlags = NIF_ICON | NIF_TIP;
    Shell_NotifyIcon(NIM_MODIFY, &m_nid);
}

void TrayIcon::RemoveTrayIcon()
{
    Shell_NotifyIcon(NIM_DELETE, &m_nid);
}

void TrayIcon::ShowBalloon(bool imeDisabled)
{
    m_nid.uFlags = NIF_INFO;
    m_nid.dwInfoFlags = NIIF_INFO;
    wcscpy_s(m_nid.szInfoTitle, imeDisabled
             ? L"输入法已禁用" : L"输入法已恢复");

    std::wstring savedName = ImeSwitcher::SavedLayoutName();
    if (imeDisabled && !savedName.empty())
    {
        swprintf_s(m_nid.szInfo,
                   L"已切换至纯英文键盘，游戏中不会误触输入法\n原输入法: %s",
                   savedName.c_str());
    }
    else
    {
        wcscpy_s(m_nid.szInfo, L"输入法已恢复，可以正常使用中文输入");
    }

    Shell_NotifyIcon(NIM_MODIFY, &m_nid);

    // Clear NIF_INFO so subsequent NIM_MODIFY calls work normally
    m_nid.uFlags = 0;
    Shell_NotifyIcon(NIM_MODIFY, &m_nid);
}

// ── IME Toggle ────────────────────────────────────────────────

void TrayIcon::ToggleIme()
{
    bool nowDisabled = ImeSwitcher::Toggle();

    m_settings.ImeDisabled = nowDisabled;
    m_settings.SavedLayoutHex = ImeSwitcher::SavedLayoutHex();
    UpdateTrayIcon();
    SaveSettings();
    ShowBalloon(nowDisabled);
}

// ── Context Menu ──────────────────────────────────────────────

void TrayIcon::ShowContextMenu()
{
    HMENU hMenu = CreatePopupMenu();

    // Toggle item — text changes based on state
    const wchar_t* toggleText = ImeSwitcher::IsDisabled()
        ? L"恢复输入法" : L"禁用输入法";
    AppendMenuW(hMenu, MF_STRING, IDM_TOGGLE_IME, toggleText);
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    // Auto-start item with check state
    AppendMenuW(hMenu,
                MF_STRING | (m_settings.AutoStart ? MF_CHECKED : MF_UNCHECKED),
                IDM_AUTO_START, L"开机自启");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    // Exit
    AppendMenuW(hMenu, MF_STRING, IDM_EXIT, L"退出");

    // Get cursor position
    POINT pt;
    GetCursorPos(&pt);

    // Must call SetForegroundWindow before TrackPopupMenu
    // so the menu closes properly when clicking elsewhere
    SetForegroundWindow(m_hWnd);

    TrackPopupMenu(hMenu, TPM_LEFTALIGN | TPM_RIGHTBUTTON,
                   pt.x, pt.y, 0, m_hWnd, nullptr);

    // Required after TrackPopupMenu to restore foreground state
    PostMessage(m_hWnd, WM_NULL, 0, 0);

    DestroyMenu(hMenu);
}

// ── Menu Action Handlers ──────────────────────────────────────

void TrayIcon::OnAutoStart()
{
    m_settings.AutoStart = !m_settings.AutoStart;
    SaveSettings();
    SetAutoStart(m_settings.AutoStart);
}

void TrayIcon::OnExit()
{
    // 依据应用保存的状态恢复，避免托盘窗口成为前台时误判布局。
    if (m_settings.ImeDisabled && ImeSwitcher::RestoreIme())
    {
        m_settings.ImeDisabled = false;
        m_settings.SavedLayoutHex.clear();
        SaveSettings();
    }

    RemoveTrayIcon();
    PostQuitMessage(0);
}

// ── GDI+ Icon Drawing ─────────────────────────────────────────

HICON TrayIcon::CreateTrayIcon(Gdiplus::Color color, const wchar_t* text)
{
    // Initialize GDI+
    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    ULONG_PTR gdiplusToken;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, nullptr);

    HICON hIcon = nullptr;

    {
        Gdiplus::Bitmap bitmap(32, 32, PixelFormat32bppARGB);
        Gdiplus::Graphics graphics(&bitmap);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

        // Draw colored circle
        Gdiplus::SolidBrush circleBrush(color);
        graphics.FillEllipse(&circleBrush, 2, 2, 28, 28);

        // Choose font size based on text length
        // text[1] non-zero → 2+ character text → smaller font
        Gdiplus::Font font(text[1] ? L"Microsoft YaHei" : L"Segoe UI",
                           text[1] ? 9.0f : 11.0f,
                           Gdiplus::FontStyleBold);
        Gdiplus::SolidBrush textBrush(Gdiplus::Color::White);
        Gdiplus::StringFormat stringFormat;
        stringFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
        stringFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);

        Gdiplus::RectF layoutRect(0, 0, 32, 32);
        graphics.DrawString(text, -1, &font, layoutRect,
                           &stringFormat, &textBrush);

        bitmap.GetHICON(&hIcon);
    }

    Gdiplus::GdiplusShutdown(gdiplusToken);
    return hIcon;
}

// ── Config Persistence (INI file) ─────────────────────────────

void TrayIcon::LoadSettings()
{
    // Default values
    m_settings.ImeDisabled = false;
    m_settings.AutoStart   = false;

    if (GetFileAttributes(m_configFile) == INVALID_FILE_ATTRIBUTES)
        return; // No settings file yet

    UINT val = GetPrivateProfileInt(INI_SECTION, INI_IME_KEY,
                                    0, m_configFile);
    m_settings.ImeDisabled = (val != 0);

    val = GetPrivateProfileInt(INI_SECTION, INI_AUTO_KEY,
                               0, m_configFile);
    m_settings.AutoStart = (val != 0);

    wchar_t savedLayout[16] = {};
    GetPrivateProfileString(INI_SECTION, INI_LAYOUT_KEY, L"", savedLayout,
                            static_cast<DWORD>(sizeof(savedLayout) / sizeof(savedLayout[0])),
                            m_configFile);
    m_settings.SavedLayoutHex = savedLayout;
}

void TrayIcon::SaveSettings()
{
    // Ensure directory exists
    if (GetFileAttributes(m_configDir) == INVALID_FILE_ATTRIBUTES)
        CreateDirectory(m_configDir, nullptr);

    wchar_t buf[8];
    swprintf_s(buf, L"%d", m_settings.ImeDisabled ? 1 : 0);
    WritePrivateProfileString(INI_SECTION, INI_IME_KEY,  buf, m_configFile);

    swprintf_s(buf, L"%d", m_settings.AutoStart ? 1 : 0);
    WritePrivateProfileString(INI_SECTION, INI_AUTO_KEY, buf, m_configFile);

    WritePrivateProfileString(INI_SECTION, INI_LAYOUT_KEY,
                              m_settings.SavedLayoutHex.c_str(), m_configFile);
}

// ── Auto-Start (Registry) ─────────────────────────────────────

void TrayIcon::SetAutoStart(bool enable)
{
    HKEY hKey = nullptr;
    LONG result = RegOpenKeyEx(HKEY_CURRENT_USER, AUTO_START_KEY,
                               0, KEY_SET_VALUE, &hKey);
    if (result != ERROR_SUCCESS) return;

    if (enable)
    {
        wchar_t exePath[MAX_PATH];
        GetModuleFileName(nullptr, exePath, MAX_PATH);

        // Build quoted path: "C:\...\DisableInputGaming.exe"
        wchar_t value[MAX_PATH + 4];
        swprintf_s(value, L"\"%s\"", exePath);

        RegSetValueEx(hKey, APP_NAME, 0, REG_SZ,
                      reinterpret_cast<const BYTE*>(value),
                      static_cast<DWORD>((wcslen(value) + 1) * sizeof(wchar_t)));
    }
    else
    {
        RegDeleteValue(hKey, APP_NAME);
    }

    RegCloseKey(hKey);
}

void TrayIcon::UpdateAutoStartState()
{
    HKEY hKey = nullptr;
    LONG result = RegOpenKeyEx(HKEY_CURRENT_USER, AUTO_START_KEY,
                               0, KEY_QUERY_VALUE, &hKey);
    if (result != ERROR_SUCCESS)
    {
        m_settings.AutoStart = false;
        return;
    }

    DWORD type;
    wchar_t val[1024];
    DWORD size = sizeof(val);
    result = RegQueryValueEx(hKey, APP_NAME, nullptr, &type,
                             reinterpret_cast<BYTE*>(val), &size);
    RegCloseKey(hKey);

    m_settings.AutoStart = (result == ERROR_SUCCESS);
}
