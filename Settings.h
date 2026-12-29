#pragma once
#include <windows.h>
#include <ctime>
#include <string>
#include <map>
#include <vector>

// 布局值仅用于查找已加载的 HKL，不作为 LoadKeyboardLayout 的参数。
struct AppSettings
{
    DWORD savedDefault = 0;
    DWORD savedActive = 0;
    bool pendingRestore = false;
    std::time_t restoreAt = 0;
    struct Target {
        std::vector<HWND> windows;
        DWORD original = 0;
    };
    std::map<DWORD, Target> targets;
    DWORD nextThread = 0;
    enum class Format { Current, Legacy, Invalid };
    Format format = Format::Current;

    bool Load(const std::wstring& file);
    bool Save(const std::wstring& file) const;
    std::vector<DWORD> TargetOrder() const;
    bool SaveTargets(const std::wstring& file) const;
    static bool SaveDeadline(const std::wstring& file, std::time_t deadline);
    static bool MarkPending(const std::wstring& file);
    static bool Clear(const std::wstring& file);
};
