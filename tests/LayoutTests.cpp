#include "pch.h"
#include "ImeSwitcher.h"
#include <cstdio>

namespace {
    HKL received = nullptr;
    LRESULT CALLBACK CheckRequest(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_INPUTLANGCHANGEREQUEST)
        {
            received = reinterpret_cast<HKL>(lParam);
            return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }
}

int main()
{
    // 在独立隐藏窗口验证真实 Win32 查询和消息传递，不激活布局或写入系统设置。
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"DIG_Layout_Test";
    wc.lpfnWndProc = CheckRequest;
    if (!RegisterClassW(&wc)) return 1;
    HWND window = CreateWindowW(wc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0,
                                nullptr, nullptr, wc.hInstance, nullptr);
    if (!window) return 2;
    const DWORD thread = Layout::Thread(window);
    const HKL active = Layout::Current(thread);
    const HKL original = Layout::Default();
    wchar_t name[KL_NAMELENGTH]{};
    if (!GetKeyboardLayoutNameW(name) || thread != GetCurrentThreadId() || !active || !original) return 3;
    wprintf(L"HKL=%08lX KLID=%s default=%08lX\n", HandleToULong(active), name, HandleToULong(original));
    if (Layout::Resolve(HandleToULong(active)) != active || Layout::Resolve(0)) return 4;
    if (!Layout::Request(window, active) || received != active) return 5;
    DestroyWindow(window);
    return 0;
}
