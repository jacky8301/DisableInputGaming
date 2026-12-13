#include "pch.h"
#include "ImeSwitcher.h"
#include <vector>

namespace Layout {
    HKL Default()
    {
        HKL layout = nullptr;
        return SystemParametersInfoW(SPI_GETDEFAULTINPUTLANG, 0, &layout, 0) ? layout : nullptr;
    }

    bool SetDefault(HKL layout)
    {
        // 不要求系统同步广播 WM_SETTINGCHANGE，避免等待其他应用。
        return layout && SystemParametersInfoW(SPI_SETDEFAULTINPUTLANG, 0, &layout, 0)
               && Default() == layout;
    }

    HKL Resolve(DWORD id)
    {
        const int size = GetKeyboardLayoutList(0, nullptr);
        if (!id || size <= 0) return nullptr;
        std::vector<HKL> layouts(size);
        const int count = GetKeyboardLayoutList(size, layouts.data());
        for (int i = 0; i < count; ++i)
            if (HandleToULong(layouts[i]) == id) return layouts[i];
        return nullptr;
    }

    HKL English()
    {
        // 美式键盘的标准 HKL 与 KLID 不同。优先复用已加载的句柄。
        if (HKL loaded = Resolve(0x04090409)) return loaded;
        HKL loaded = LoadKeyboardLayoutW(L"00000409", 0);
        return LOWORD(HandleToULong(loaded)) == 0x0409 ? loaded : nullptr;
    }

    HWND Foreground()
    {
        HWND window = GetForegroundWindow();
        const DWORD thread = Thread(window);
        if (!thread || thread == GetCurrentThreadId()) return nullptr;
        // 点击托盘可能使任务栏暂时成为前台，等应用重新获得焦点后再切换。
        wchar_t name[64]{};
        GetClassNameW(window, name, 64);
        if (!wcscmp(name, L"Shell_TrayWnd") || !wcscmp(name, L"Shell_SecondaryTrayWnd") ||
            !wcscmp(name, L"NotifyIconOverflowWindow") || !wcscmp(name, L"TopLevelWindowForOverflowXamlIsland"))
            return nullptr;
        GUITHREADINFO info{ sizeof(info) };
        if (GetGUIThreadInfo(thread, &info) && info.hwndFocus && Thread(info.hwndFocus) != thread)
            return info.hwndFocus;
        return window;
    }

    DWORD Thread(HWND window)
    {
        return window ? GetWindowThreadProcessId(window, nullptr) : 0;
    }

    HKL Current(DWORD thread)
    {
        return thread ? GetKeyboardLayout(thread) : nullptr;
    }

    bool Request(HWND window, HKL layout)
    {
        const DWORD thread = Thread(window);
        if (!thread || !layout) return false;
        // 持久化顶层窗口，仅在发送时定位可能频繁销毁重建的焦点控件。
        GUITHREADINFO info{ sizeof(info) };
        if (GetGUIThreadInfo(thread, &info) && Thread(info.hwndFocus) == thread)
            window = info.hwndFocus;
        DWORD_PTR result = 0;
        // 只联系目标窗口。即使消息送达，应用也可以拒绝，调用方还要核对布局。
        return SendMessageTimeoutW(window, WM_INPUTLANGCHANGEREQUEST, INPUTLANGCHANGE_SYSCHARSET,
            reinterpret_cast<LPARAM>(layout), SMTO_ABORTIFHUNG | SMTO_BLOCK | SMTO_ERRORONEXIT,
            100, &result) != 0;
    }
}
