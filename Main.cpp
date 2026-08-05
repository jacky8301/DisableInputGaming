#include "pch.h"
#include "TrayIcon.h"

// ── Entry point ───────────────────────────────────────────────

int WINAPI WinMain(_In_ HINSTANCE     hInstance,
                   _In_opt_ HINSTANCE hPrevInstance,
                   _In_ LPSTR         lpCmdLine,
                   _In_ int           nCmdShow)
{
    UNREFERENCED_PARAMETER(hPrevInstance);
    UNREFERENCED_PARAMETER(lpCmdLine);
    UNREFERENCED_PARAMETER(nCmdShow);

    // ── Single-instance enforcement ─────────────────────────
    HANDLE hMutex = CreateMutex(nullptr, TRUE,
                                L"DisableInputGaming_SingleInstance");
    if (hMutex == nullptr)
        return 1;

    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        MessageBox(nullptr,
                   L"DisableInputGaming 已在运行中。\n请查看系统托盘图标。",
                   L"提示", MB_OK | MB_ICONINFORMATION);
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    // ── GDI+ initialization ─────────────────────────────────
    Gdiplus::GdiplusStartupInput gdiplusInput;
    ULONG_PTR gdiplusToken;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusInput, nullptr);

    // ── Create the tray icon application ────────────────────
    TrayIcon trayIcon(hInstance);
    if (!trayIcon.Initialize())
    {
        Gdiplus::GdiplusShutdown(gdiplusToken);
        if (hMutex) { ReleaseMutex(hMutex); CloseHandle(hMutex); }
        return 1;
    }

    // ── Message loop ────────────────────────────────────────
    MSG msg;
    while (GetMessage(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    // ── Cleanup ─────────────────────────────────────────────
    Gdiplus::GdiplusShutdown(gdiplusToken);
    if (hMutex) { ReleaseMutex(hMutex); CloseHandle(hMutex); }

    return static_cast<int>(msg.wParam);
}
