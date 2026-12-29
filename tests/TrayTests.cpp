#include "pch.h"
#include "TrayIcon.h"
#include "Resource.h"
#include <cstdio>

// 实际处理窗口消息，隔离系统托盘、注册表、全局快捷键和输入法。
namespace {
    bool available = false, added = false, writable = false;
    bool modern = true, registered = false, conflict = false, rejected = false, timerDenied = false;
    unsigned balloons = 0, versions = 0;
    const HKL zh = reinterpret_cast<HKL>(0x08040804);
    const HKL en = reinterpret_cast<HKL>(0x04090409);
    const HWND app = reinterpret_cast<HWND>(1);
    HKL current = zh, original = nullptr;
    bool englishLoaded = false;
    HWND foregroundWindow = app;
    std::time_t fakeTime = 1800000000;
    std::time_t Now() { return fakeTime; }
    std::wstring runValue, lastTip, lastTitle;
    std::wstring exitPrompt;
    int CancelExit(HWND, LPCWSTR message, LPCWSTR, UINT) {
        exitPrompt = message;
        return IDNO;
    }
    UINT severity = 0;
    BOOL Notify(DWORD action, NOTIFYICONDATAW* icon)
    {
        if (!available) return FALSE;
        if (action == NIM_DELETE) { added = false; return TRUE; }
        if (action == NIM_ADD) added = true;
        if (!added) return FALSE;
        if (action == NIM_SETVERSION) { ++versions; return modern && icon->uVersion == NOTIFYICON_VERSION_4; }
        if (icon->uFlags & NIF_TIP) lastTip = icon->szTip;
        if (icon->uFlags & NIF_INFO) {
            ++balloons;
            lastTitle = icon->szInfoTitle;
            severity = icon->dwInfoFlags;
        }
        return TRUE;
    }
    HRESULT IconRect(const NOTIFYICONIDENTIFIER*, RECT* rect)
    {
        *rect = { 600, 580, 632, 612 };
        return S_OK;
    }
    BOOL RegisterKey(HWND, int, UINT modifiers, UINT key)
    {
        if (conflict || registered || key != 'E' || modifiers != (MOD_ALT | MOD_CONTROL | MOD_NOREPEAT))
            return FALSE;
        registered = true;
        return TRUE;
    }
    BOOL ReleaseKey(HWND, int)
    {
        if (!registered) return FALSE;
        registered = false;
        return TRUE;
    }
    UINT_PTR StartTimer(HWND window, UINT_PTR id, UINT interval, TIMERPROC callback)
    {
        if (timerDenied && interval == 400) return 0;
        return SetTimer(window, id, interval, callback);
    }
    LSTATUS ReadRun(HKEY, LPCWSTR, LPCWSTR, DWORD, DWORD*, void* data, DWORD* size)
    {
        if (runValue.empty()) return ERROR_FILE_NOT_FOUND;
        if (*size < (runValue.size()+1)*sizeof(wchar_t)) return ERROR_MORE_DATA;
        wcscpy_s(static_cast<wchar_t*>(data), *size/sizeof(wchar_t), runValue.c_str());
        return ERROR_SUCCESS;
    }
    LSTATUS WriteRun(HKEY, LPCWSTR, LPCWSTR, DWORD, const void* data, DWORD)
    {
        if (!writable) return ERROR_ACCESS_DENIED;
        runValue = static_cast<const wchar_t*>(data);
        return ERROR_SUCCESS;
    }
    LSTATUS RemoveRun(HKEY, LPCWSTR, LPCWSTR)
    {
        if (!writable) return ERROR_ACCESS_DENIED;
        runValue.clear();
        return ERROR_SUCCESS;
    }
}
#define Shell_NotifyIconW Notify
#define Shell_NotifyIconGetRect IconRect
#define RegisterHotKey RegisterKey
#define UnregisterHotKey ReleaseKey
#define SetTimer StartTimer
#define RegGetValueW ReadRun
#define RegSetKeyValueW WriteRun
#define RegDeleteKeyValueW RemoveRun
#define MessageBoxW CancelExit
#include "../TrayIcon.cpp"

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); return 1; } } while (false)
int CheckTray(const wchar_t* file)
{
    {
        // 上次记录的是美式键盘，本次登录只有中文，且没有窗口需要恢复。
        available = true;
        original = zh;
        AppSettings pending{ 0x04090409, 0x04090409, true };
        CHECK(pending.Save(file));
        TrayIcon tray(GetModuleHandleW(nullptr), file, Now);
        CHECK(tray.Initialize());
        CHECK(balloons == 0 && lastTip.find(L"自由输入") != std::wstring::npos);
        CHECK(!pending.Load(file) && !englishLoaded && original == zh && current == zh);
        SendMessageW(tray.GetHwnd(), WM_COMMAND, IDM_TOGGLE_IME, 0);
        CHECK(englishLoaded && original == en && current == en);
        SendMessageW(tray.GetHwnd(), WM_COMMAND, IDM_TOGGLE_IME, 0);
        CHECK(original == zh && current == zh && !pending.Load(file));
    }
    {
        // 设置无法写入时，不应暗中占用快捷键或切换布局。
        available = true;
        original = zh;
        TrayIcon tray(GetModuleHandleW(nullptr), std::wstring(file) + L"\\unwritable.ini", Now);
        CHECK(tray.Initialize());
        const HWND hwnd = tray.GetHwnd();
        SendMessageW(hwnd, WM_COMMAND, IDM_HOTKEY, 0);
        CHECK(!registered && severity == NIIF_ERROR);
        SendMessageW(hwnd, WM_COMMAND, IDM_DURATION + 3, 0);
        CHECK(severity == NIIF_ERROR);
        SendMessageW(hwnd, WM_COMMAND, IDM_TOGGLE_IME, 0);
        CHECK(original == zh && current == zh && severity == NIIF_ERROR);
    }
    {
        // 恢复记录损坏时只允许重读，避免点击托盘覆盖原有记录。
        AppSettings pending{ 0x08040804, 0x08040804, true };
        CHECK(pending.Save(file));
        CHECK(WritePrivateProfileStringW(L"Settings", L"SavedDefaultHex", L"?", file));
        TrayIcon tray(GetModuleHandleW(nullptr), file, Now);
        CHECK(tray.Initialize() && lastTip.find(L"重试恢复") != std::wstring::npos);
        const HWND hwnd = tray.GetHwnd();
        SendMessageW(hwnd, trayCallback, 0, MAKELPARAM(NIN_SELECT, 1));
        CHECK(current == zh && original == zh && pending.Load(file) && !pending.savedDefault);
        CHECK(WritePrivateProfileStringW(L"Settings", L"SavedDefaultHex", L"08040804", file));
        SendMessageW(hwnd, trayCallback, 0, MAKELPARAM(NIN_SELECT, 1));
        CHECK(lastTip.find(L"自由输入") != std::wstring::npos && !pending.Load(file));
    }
    {
        // 同时阻止更新配置和创建备用标记。取消退出后，修复权限即可重试。
        TrayIcon tray(GetModuleHandleW(nullptr), file, Now);
        CHECK(tray.Initialize());
        const HWND hwnd = tray.GetHwnd();
        SendMessageW(hwnd, WM_COMMAND, IDM_TOGGLE_IME, 0);
        CHECK(current == en);
        const auto marker = std::wstring(file) + L".restore";
        CHECK(CreateDirectoryW(marker.c_str(), nullptr));
        CHECK(SetFileAttributesW(file, FILE_ATTRIBUTE_READONLY));
        SendMessageW(hwnd, WM_CLOSE, 0, 0);
        CHECK(SetFileAttributesW(file, FILE_ATTRIBUTE_NORMAL));
        CHECK(RemoveDirectoryW(marker.c_str()));
        CHECK(exitPrompt.find(L"重新开启英文模式") != std::wstring::npos);
        CHECK(added && lastTip.find(L"重试") != std::wstring::npos && original == zh && current == zh);
        SendMessageW(hwnd, WM_COMMAND, IDM_TOGGLE_IME, 0);
        CHECK(lastTip.find(L"自由输入") != std::wstring::npos && current == zh);
    }
    available = false;
    versions = 0;
    original = nullptr;
    {
        TrayIcon tray(GetModuleHandleW(nullptr), file, Now);
        CHECK(tray.Initialize() && !added);
        available = true;
        const HWND hwnd = tray.GetHwnd();
        SendMessageW(hwnd, WM_TIMER, retryTimer, 0);
        CHECK(added && versions == 1 && lastTip.find(L"自由输入") != std::wstring::npos);
        added = false;
        SendMessageW(hwnd, RegisterWindowMessageW(L"TaskbarCreated"), 0, 0);
        CHECK(added && versions == 2);
        SendMessageW(hwnd, WM_COMMAND, IDM_AUTO_START, 0);
        CHECK(severity == NIIF_ERROR && runValue.empty());
        writable = true;
        SendMessageW(hwnd, WM_COMMAND, IDM_AUTO_START, 0);
        CHECK(!runValue.empty() && runValue.front() == L'"' && runValue.find(L"\" --background") != std::wstring::npos);
        const auto legacyCommand = runValue.substr(0, runValue.find(L" --background"));
        SendMessageW(hwnd, WM_COMMAND, IDM_AUTO_START, 0);
        CHECK(runValue.empty());
        SendMessageW(hwnd, WM_COMMAND, IDM_TOGGLE_IME, 0);
        CHECK(severity == NIIF_ERROR && lastTitle.find(L"失败") != std::wstring::npos);
        original = zh;
        CHECK(!registered);
        SendMessageW(hwnd, WM_HOTKEY, toggleHotkey, 0);
        CHECK(current == zh);
        conflict = true;
        SendMessageW(hwnd, WM_COMMAND, IDM_HOTKEY, 0);
        CHECK(!registered && severity == NIIF_ERROR && GetPrivateProfileIntW(preferences, L"Hotkey", 0, file) == 0);
        conflict = false;
        SendMessageW(hwnd, WM_COMMAND, IDM_HOTKEY, 0);
        CHECK(registered && GetPrivateProfileIntW(preferences, L"Hotkey", 0, file) == 1);
        timerDenied = true;
        SendMessageW(hwnd, WM_COMMAND, IDM_TOGGLE_IME, 0);
        CHECK(original == zh && current == zh && severity == NIIF_ERROR);
        CHECK(lastTitle == L"无法启动定时检查" && lastTip.find(L"自由输入") != std::wstring::npos);
        timerDenied = false;
        SendMessageW(hwnd, WM_COMMAND, IDM_NOTIFY, 0);
        const auto quiet = balloons;
        SendMessageW(hwnd, WM_COMMAND, IDM_DURATION + 1, 0);
        CHECK(GetPrivateProfileIntW(preferences, L"Minutes", 0, file) == 30);
        SendMessageW(hwnd, WM_HOTKEY, toggleHotkey, 0);
        CHECK(current == en && original == en && quiet == balloons);
        CHECK(lastTip.find(L"自动恢复") != std::wstring::npos);
        AppSettings settings;
        CHECK(settings.Load(file) && settings.restoreAt == fakeTime + 1800);
        fakeTime += 600;
        SendMessageW(hwnd, WM_COMMAND, IDM_DURATION + 2, 0);
        CHECK(settings.Load(file) && settings.restoreAt == fakeTime + 3600);
        SendMessageW(hwnd, WM_COMMAND, IDM_DURATION, 0);
        fakeTime += 7200;
        SendMessageW(hwnd, WM_TIMER, layoutTimer, 0);
        CHECK(settings.Load(file) && !settings.restoreAt && current == en);
        SendMessageW(hwnd, WM_COMMAND, IDM_DURATION + 1, 0);
        fakeTime += 1799;
        SendMessageW(hwnd, WM_TIMER, layoutTimer, 0);
        CHECK(current == en && original == en && balloons == quiet);
        ++fakeTime;
        foregroundWindow = nullptr;
        SendMessageW(hwnd, WM_TIMER, layoutTimer, 0);
        CHECK(current == zh && original == zh && !settings.Load(file) && quiet == balloons);
        foregroundWindow = app;

        // 同一次鼠标操作只能切换一次。普通通知关闭后，失败提醒仍然可见。
        SendMessageW(hwnd, trayCallback, 0, MAKELPARAM(WM_LBUTTONUP, 1));
        CHECK(current == zh);
        SendMessageW(hwnd, trayCallback, 0, MAKELPARAM(NIN_SELECT, 1));
        CHECK(current == en && quiet == balloons);
        current = zh;
        rejected = true;
        SendMessageW(hwnd, WM_TIMER, layoutTimer, 0);
        CHECK(severity == NIIF_WARNING && lastTip.find(L"受阻") != std::wstring::npos);
        SendMessageW(hwnd, WM_TIMER, layoutTimer, 0);
        CHECK(balloons == quiet + 1);
        rejected = false;
        SendMessageW(hwnd, WM_TIMER, layoutTimer, 0);
        CHECK(current == en && lastTip.find(L"受阻") == std::wstring::npos);
        fakeTime += 1800;
        rejected = true;
        SendMessageW(hwnd, WM_TIMECHANGE, 0, 0);
        CHECK(current == en && original == zh && settings.Load(file) && settings.pendingRestore);
        CHECK(lastTip.find(L"重试") != std::wstring::npos && severity == NIIF_ERROR);
        SendMessageW(hwnd, WM_COMMAND, IDM_DURATION, 0);
        CHECK(GetPrivateProfileIntW(preferences, L"Minutes", 0, file) == 30);
        rejected = false;
        SendMessageW(hwnd, WM_TIMER, layoutTimer, 0);
        CHECK(current == en);
        SendMessageW(hwnd, trayCallback, 0, MAKELPARAM(NIN_KEYSELECT, 1));
        CHECK(!settings.Load(file) && original == zh && current == zh);
        runValue = legacyCommand;
    }
    CHECK(!registered && !added);
    {
        // 重启后沿用偏好。旧版消息下仍可一键切换和提前恢复。
        modern = false;
        const auto count = balloons;
        TrayIcon tray(GetModuleHandleW(nullptr), file, Now);
        CHECK(tray.Initialize(true) && registered);
        const HWND hwnd = tray.GetHwnd();
        MSG startup{};
        CHECK(!PeekMessageW(&startup, hwnd, openPanel, openPanel, PM_REMOVE));
        CHECK(!runValue.empty());
        SendMessageW(hwnd, WM_COMMAND, IDM_AUTO_START, 0);
        CHECK(runValue.empty());
        SendMessageW(hwnd, trayCallback, 1, WM_LBUTTONUP);
        CHECK(current == en && balloons == count && lastTip.find(L"自动恢复") != std::wstring::npos);
        SendMessageW(hwnd, WM_COMMAND, IDM_NOTIFY, 0);
        SendMessageW(hwnd, WM_COMMAND, IDM_HOTKEY, 0);
        CHECK(!registered);
        fakeTime += 1800;
        SendMessageW(hwnd, WM_TIMER, layoutTimer, 0);
        CHECK(current == zh && lastTitle.find(L"自动恢复") != std::wstring::npos);
        SendMessageW(hwnd, trayCallback, 1, WM_LBUTTONUP);
        CHECK(current == en);
        SendMessageW(hwnd, WM_CLOSE, 0, 0);
        CHECK(!added && current == zh && original == zh);
    }
    return 0;
}

namespace Layout {
    HWND Foreground() { return foregroundWindow; }
    HKL Default() { return original; }
    HKL English() { englishLoaded = true; return en; }
    std::vector<HKL> Loaded() {
        if (englishLoaded) return { zh, en };
        return { zh };
    }
    HKL Current(DWORD thread) { return thread ? current : nullptr; }
    DWORD Thread(HWND window) { return window == app ? 1 : 0; }
    bool SetDefault(HKL layout) { original = layout; return true; }
    bool Request(HWND window, HKL layout) {
        if (rejected || window != app) return false;
        current = layout;
        return true;
    }
}

bool CheckPainting(HWND panel, const wchar_t* path)
{
    RECT r{};
    GetClientRect(panel, &r);
    HDC source = GetDC(panel);
    HDC dc = CreateCompatibleDC(source);
    HBITMAP bitmap = CreateCompatibleBitmap(source, r.right, r.bottom);
    ReleaseDC(panel, source);
    const auto previous = SelectObject(dc, bitmap);
    SendMessageW(panel, WM_PRINT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT | PRF_CHILDREN);
    const auto sample = [&](int x, int y) {
        return GetPixel(dc, MulDiv(x, r.right, Panel::width), MulDiv(y, r.bottom, Panel::height));
    };
    // 验证真实子窗口绘制出了主按钮和时长选项，防止父窗口盖住控件。
    bool ok = sample(43, 162) != sample(30, 162) && sample(30, 260) != sample(10, 260);
    SelectObject(dc, previous);
    DeleteDC(dc);
    if (path)
    {
        const CLSID png{ 0x557cf406, 0x1a04, 0x11d3, { 0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e } };
        Gdiplus::Bitmap image(bitmap, nullptr);
        ok = image.Save(path, &png) == Gdiplus::Ok && ok;
    }
    DeleteObject(bitmap);
    return ok;
}

int CheckWindow(const wchar_t* file, bool preview)
{
    available = writable = true;
    original = zh;
    TrayIcon tray(GetModuleHandleW(nullptr), file, Now);
    CHECK(tray.Initialize(true));
    const HWND host = tray.GetHwnd();
    MSG startup{};
    CHECK(PeekMessageW(&startup, host, openPanel, openPanel, PM_REMOVE));
    DispatchMessageW(&startup);
    const HWND panel = FindWindowW(L"DisableInputGaming_Panel", nullptr);
    CHECK(panel && GetWindow(panel, GW_OWNER) == host && IsWindowVisible(panel));
    const HWND primary = GetDlgItem(panel, IDM_TOGGLE_IME);
    CHECK(primary && GetFocus() == primary);
    auto label = [&](UINT id) {
        wchar_t text[128]{};
        GetDlgItemTextW(panel, id, text, 128);
        return std::wstring(text);
    };
    auto click = [&](UINT id) { SendDlgItemMessageW(panel, id, BM_CLICK, 0, 0); };
    CHECK(label(IDM_TOGGLE_IME) == L"开启英文模式");
    CHECK(CheckPainting(panel, preview ? L"window.png" : nullptr));
    CHECK(label(IDM_AUTO_START).find(L"已关闭") != std::wstring::npos);
    click(IDM_AUTO_START);
    CHECK(!runValue.empty() && label(IDM_AUTO_START).find(L"已开启") != std::wstring::npos);
    click(IDM_AUTO_START);
    CHECK(runValue.empty());
    SendMessageW(primary, WM_KEYDOWN, VK_TAB, 0);
    CHECK(GetFocus() == GetDlgItem(panel, IDM_DURATION));
    SendMessageW(GetFocus(), WM_KEYDOWN, VK_RIGHT, 0);
    CHECK(GetFocus() == GetDlgItem(panel, IDM_DURATION + 1));
    SendMessageW(GetFocus(), WM_KEYDOWN, VK_RETURN, 0);
    CHECK(label(IDM_DURATION + 1).find(L"已选中") != std::wstring::npos);
    foregroundWindow = nullptr;
    click(IDM_TOGGLE_IME);
    CHECK(current == en && original == en && label(IDM_TOGGLE_IME) == L"恢复输入法");
    CHECK(WritePrivateProfileStringW(L"Settings", L"RestoreAt", L"01800001800", file));
    SendMessageW(host, RegisterWindowMessageW(L"TaskbarCreated"), 0, 0);
    SendMessageW(host, WM_TIMER, layoutTimer, 0);
    SendMessageW(panel, WM_SETTINGCHANGE, 0, 0);
    RedrawWindow(panel, nullptr, nullptr, RDW_ALLCHILDREN | RDW_INVALIDATE | RDW_UPDATENOW);
    CHECK(CheckPainting(panel, preview ? L"window-active.png" : nullptr));
    wchar_t value[24]{};
    GetPrivateProfileStringW(L"Settings", L"RestoreAt", L"", value, 24, file);
    CHECK(!wcscmp(value, L"01800001800"));

    rejected = true;
    SetFocus(GetDlgItem(panel, IDM_DURATION + 1));
    fakeTime += 1800;
    SendMessageW(host, WM_TIMER, layoutTimer, 0);
    CHECK(label(IDM_TOGGLE_IME) == L"重试恢复" && !IsWindowEnabled(GetDlgItem(panel, IDM_DURATION)));
    CHECK(GetFocus() == primary);
    rejected = false;
    click(IDM_TOGGLE_IME);
    CHECK(current == zh && original == zh && IsWindowEnabled(GetDlgItem(panel, IDM_DURATION)));
    // 用户按住恢复按钮时恰好到期，松开按钮不能误开启下一轮。
    foregroundWindow = app;
    click(IDM_TOGGLE_IME);
    CHECK(current == en);
    SendMessageW(primary, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(12, 12));
    fakeTime += 1800;
    SendMessageW(host, WM_TIMER, layoutTimer, 0);
    SendMessageW(primary, WM_LBUTTONUP, 0, MAKELPARAM(12, 12));
    CHECK(current == zh && original == zh);
    SendMessageW(primary, WM_KEYDOWN, VK_ESCAPE, 0);
    CHECK(!IsWindowVisible(panel) && added);
    SendMessageW(host, trayCallback, 0, MAKELPARAM(WM_CONTEXTMENU, 1));
    CHECK(IsWindowVisible(panel));
    click(IDM_CLOSE_PANEL);
    CHECK(!IsWindowVisible(panel) && added);
    CHECK(TrayIcon::ShowExisting() && PeekMessageW(&startup, host, openPanel, openPanel, PM_REMOVE));
    DispatchMessageW(&startup);
    CHECK(IsWindowVisible(panel) && GetFocus() == primary);
    SendMessageW(panel, WM_ACTIVATE, WA_INACTIVE, 0);
    CHECK(!IsWindowVisible(panel) && added);
    // 进程级 GDI 计数在空闲时也会因后台初始化变化。分批检查是否每批均持续增长。
    DWORD previous = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    bool stabilized = false;
    for (int batch = 0; batch < 3; ++batch)
    {
        for (int i = 0; i < 8; ++i)
        {
            SendMessageW(host, openPanel, 0, 0);
            CHECK(IsWindowVisible(panel));
            RedrawWindow(panel, nullptr, nullptr, RDW_ALLCHILDREN | RDW_INVALIDATE | RDW_UPDATENOW);
            click(IDM_CLOSE_PANEL);
            CHECK(!IsWindowVisible(panel));
        }
        const DWORD objects = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
        CHECK(objects > 0);
        if (objects <= previous) stabilized = true;
        previous = objects;
    }
    CHECK(stabilized);
    SendMessageW(host, openPanel, 0, 0);
    click(IDM_EXIT);
    CHECK(!IsWindowVisible(panel) && !added);
    return 0;
}

int wmain(int argc, wchar_t** argv)
{
    const bool window = argc >= 2 && !wcscmp(argv[1], L"--window");
    const bool preview = argc >= 3 && !wcscmp(argv[2], L"--preview");
    HDESK desktop = nullptr;
    HDESK previous = GetThreadDesktop(GetCurrentThreadId());
    if (window)
    {
        // 使用独立桌面运行真实弹窗，避免抢走用户焦点。无桌面权限时跳过这一组。
        HIGHCONTRASTW hc{ sizeof(hc) };
        if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) &&
            (hc.dwFlags & HCF_HIGHCONTRASTON)) return 77;
        const auto name = L"DIG_test_" + std::to_wstring(GetCurrentProcessId());
        desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
        if (!desktop || !SetThreadDesktop(desktop)) return 77;
    }
    wchar_t dir[MAX_PATH], file[MAX_PATH];
    CHECK(GetTempPathW(MAX_PATH, dir) && GetTempFileNameW(dir, L"DIG", 0, file));
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token = 0;
    CHECK(Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok);
    const int result = window ? CheckWindow(file, preview) : CheckTray(file);
    Gdiplus::GdiplusShutdown(token);
    CHECK(DeleteFileW(file));
    if (desktop)
    {
        CHECK(SetThreadDesktop(previous));
        CHECK(CloseDesktop(desktop));
    }
    return result;
}
