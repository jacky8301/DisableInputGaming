#include "pch.h"
#include "TrayIcon.h"
#include "Resource.h"
#include <cstdio>

// 运行真实隐藏窗口及消息处理，仅隔离系统托盘、注册表和输入法。
namespace {
    bool available = false, added = false, writable = false;
    std::wstring runValue, tip, title;
    UINT severity = 0;
    BOOL Notify(DWORD action, NOTIFYICONDATAW* icon)
    {
        if (!available) return FALSE;
        if (action == NIM_DELETE) { added = false; return TRUE; }
        if (action == NIM_ADD) added = true;
        if (!added) return FALSE;
        if (icon->uFlags & NIF_TIP) tip = icon->szTip;
        if (icon->uFlags & NIF_INFO) {
            title = icon->szInfoTitle;
            severity = icon->dwInfoFlags;
        }
        return TRUE;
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
#define RegGetValueW ReadRun
#define RegSetKeyValueW WriteRun
#define RegDeleteKeyValueW RemoveRun
#include "../TrayIcon.cpp"

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); return 1; } } while (false)
int main()
{
    wchar_t dir[MAX_PATH], file[MAX_PATH];
    CHECK(GetTempPathW(MAX_PATH, dir) && GetTempFileNameW(dir, L"DIG", 0, file));
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token = 0;
    CHECK(Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok);
    {
        TrayIcon tray(GetModuleHandleW(nullptr), file);
        CHECK(tray.Initialize() && !added);
        available = true;
        const HWND hwnd = tray.GetHwnd();
        SendMessageW(hwnd, WM_TIMER, retryTimer, 0);
        CHECK(added && !tip.empty());
        added = false;
        SendMessageW(hwnd, RegisterWindowMessageW(L"TaskbarCreated"), 0, 0);
        CHECK(added);
        SendMessageW(hwnd, WM_COMMAND, IDM_AUTO_START, 0);
        CHECK(severity == NIIF_ERROR && runValue.empty());
        writable = true;
        SendMessageW(hwnd, WM_COMMAND, IDM_AUTO_START, 0);
        CHECK(!runValue.empty() && runValue.front() == L'"');
        SendMessageW(hwnd, WM_COMMAND, IDM_AUTO_START, 0);
        CHECK(runValue.empty());
        SendMessageW(hwnd, WM_COMMAND, IDM_TOGGLE_IME, 0);
        CHECK(severity == NIIF_ERROR && title.find(L"失败") != std::wstring::npos);
        SendMessageW(hwnd, WM_CLOSE, 0, 0);
        CHECK(!added);
    }
    Gdiplus::GdiplusShutdown(token);
    CHECK(DeleteFileW(file));
    return 0;
}

namespace Layout {
    HWND Foreground() { return nullptr; }
    HKL Default() { return nullptr; }
    HKL English() { return nullptr; }
    HKL Resolve(DWORD) { return nullptr; }
    HKL Current(DWORD) { return nullptr; }
    DWORD Thread(HWND) { return 0; }
    bool SetDefault(HKL) { return false; }
    bool Request(HWND, HKL) { return false; }
}
