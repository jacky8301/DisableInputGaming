#include "pch.h"
#include "TrayIcon.h"

namespace {
    int Run(HINSTANCE instance, bool showPanel)
    {
        PWSTR local = nullptr;
        if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) return 1;
        std::wstring dir = std::wstring(local) + L"\\DisableInputGaming";
        CoTaskMemFree(local);
        if (!CreateDirectoryW(dir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
            return 1;

        TrayIcon tray(instance, dir + L"\\settings.ini");
        if (!tray.Initialize(showPanel)) return 1;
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

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR args, int show)
{
    const bool showPanel = show != SW_HIDE && show != SW_SHOWMINIMIZED && show != SW_SHOWMINNOACTIVE &&
                           _stricmp(args, "--background") != 0;
    // 持有对象句柄即可确保单实例，无需获取互斥锁所有权。
    HANDLE mutex = CreateMutexW(nullptr, FALSE, L"DisableInputGaming_SingleInstance");
    if (!mutex) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        CloseHandle(mutex);
        if (showPanel && !TrayIcon::ShowExisting())
            MessageBoxW(nullptr, L"程序已在运行，请右键单击托盘图标打开面板。",
                        L"游戏输入助手", MB_OK | MB_ICONINFORMATION);
        return 0;
    }

    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token = 0;
    int result = 1;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok)
    {
        result = Run(instance, showPanel);
        Gdiplus::GdiplusShutdown(token);
    }
    CloseHandle(mutex);
    if (result)
        MessageBoxW(nullptr, L"无法初始化托盘程序或访问本地配置。", L"DisableInputGaming", MB_ICONERROR);
    return result;
}
