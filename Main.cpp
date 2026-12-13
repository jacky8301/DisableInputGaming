#include "pch.h"
#include "TrayIcon.h"

namespace {
    int Run(HINSTANCE instance)
    {
        PWSTR local = nullptr;
        if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) return 1;
        std::wstring dir = std::wstring(local) + L"\\DisableInputGaming";
        CoTaskMemFree(local);
        if (!CreateDirectoryW(dir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
            return 1;

        TrayIcon tray(instance, dir + L"\\settings.ini");
        if (!tray.Initialize()) return 1;
        MSG msg{};
        while (true)
        {
            const BOOL status = GetMessageW(&msg, nullptr, 0, 0);
            if (status <= 0) return status < 0 ? 1 : static_cast<int>(msg.wParam);
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int)
{
    // 持有对象句柄即可确保单实例，无需获取互斥锁所有权。
    HANDLE mutex = CreateMutexW(nullptr, FALSE, L"DisableInputGaming_SingleInstance");
    if (!mutex) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        CloseHandle(mutex);
        MessageBoxW(nullptr, L"DisableInputGaming 已在运行中。\n请查看系统托盘图标。",
                    L"提示", MB_OK | MB_ICONINFORMATION);
        return 0;
    }

    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token = 0;
    int result = 1;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok)
    {
        result = Run(instance);
        Gdiplus::GdiplusShutdown(token);
    }
    CloseHandle(mutex);
    if (result)
        MessageBoxW(nullptr, L"无法初始化托盘程序或访问本地配置。", L"DisableInputGaming", MB_ICONERROR);
    return result;
}
