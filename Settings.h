#pragma once
#include <windows.h>
#include <string>
#include <map>

// 布局值仅用于查找已加载的 HKL，不作为 LoadKeyboardLayout 的参数。
struct AppSettings
{
    DWORD savedDefault = 0;
    DWORD savedActive = 0;
    bool pendingRestore = false;
    struct Target {
        HWND window;
        DWORD original;
    };
    std::map<DWORD, Target> targets;

    bool Load(const std::wstring& file);
    bool Save(const std::wstring& file) const;
    bool SaveTargets(const std::wstring& file) const;
    static bool Clear(const std::wstring& file);
};
