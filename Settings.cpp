#include "pch.h"
#include "Settings.h"

namespace {
    constexpr auto section = L"Settings";

    DWORD ReadLayout(const std::wstring& file, const wchar_t* key)
    {
        wchar_t value[10]{};
        if (GetPrivateProfileStringW(section, key, L"", value, 10, file.c_str()) != 8 ||
            wcsspn(value, L"0123456789abcdefABCDEF") != 8)
            return 0;
        return wcstoul(value, nullptr, 16);
    }
}

bool AppSettings::Load(const std::wstring& file)
{
    const UINT state = GetPrivateProfileIntW(section, L"ImeDisabled", 0, file.c_str());
    if (!state) return false;
    pendingRestore = state == 2;
    // 旧配置没有期限。损坏的期限按已到期处理，避免无限期保持英文模式。
    wchar_t deadline[24]{};
    const DWORD digits = GetPrivateProfileStringW(section, L"RestoreAt", L"0", deadline, 24, file.c_str());
    restoreAt = digits && digits <= 11 && wcsspn(deadline, L"0123456789") == digits
        ? _wcstoi64(deadline, nullptr, 10) : -1;
    if (restoreAt < 0 || restoreAt > 32535215999LL)
    {
        // 超出 Windows 运行库可转换的时间范围。
        pendingRestore = true;
        restoreAt = 0;
    }
    savedActive = ReadLayout(file, L"SavedLayoutHex");
    savedDefault = ReadLayout(file, L"SavedDefaultHex");
    targets.clear();
    wchar_t data[8192]{};
    const DWORD count = GetPrivateProfileStringW(section, L"Targets", L"", data, 8192, file.c_str());
    for (DWORD pos = 0; pos + 24 <= count; pos += 24)
    {
        DWORD thread, window, layout;
        if (swscanf_s(data + pos, L"%8lx%8lx%8lx", &thread, &window, &layout) != 3) break;
        if (thread && window && layout)
            targets[thread] = { static_cast<HWND>(ULongToHandle(window)), layout };
    }
    return true;
}

bool AppSettings::SaveDeadline(const std::wstring& file, std::time_t deadline)
{
    return WritePrivateProfileStringW(section, L"RestoreAt", std::to_wstring(deadline).c_str(), file.c_str()) != FALSE;
}

bool AppSettings::SaveTargets(const std::wstring& file) const
{
    // 每条记录由线程 ID、窗口句柄、原布局组成，均为八位十六进制。
    std::wstring data;
    for (const auto& [thread, target] : targets)
    {
        wchar_t record[25];
        swprintf_s(record, L"%08lX%08lX%08lX", thread, HandleToULong(target.window), target.original);
        data += record;
    }
    return data.size() < 8192 && WritePrivateProfileStringW(section, L"Targets", data.c_str(), file.c_str());
}

bool AppSettings::Save(const std::wstring& file) const
{
    wchar_t active[9], original[9];
    swprintf_s(active, L"%08lX", savedActive);
    swprintf_s(original, L"%08lX", savedDefault);
    // 最后提交状态，写入失败时不能开始切换。
    return SaveTargets(file) &&
           SaveDeadline(file, restoreAt) &&
           WritePrivateProfileStringW(section, L"SavedDefaultHex", original, file.c_str()) &&
           WritePrivateProfileStringW(section, L"SavedLayoutHex", active, file.c_str()) &&
           WritePrivateProfileStringW(section, L"ImeDisabled", pendingRestore ? L"2" : L"1", file.c_str());
}

bool AppSettings::Clear(const std::wstring& file)
{
    return WritePrivateProfileStringW(section, L"ImeDisabled", L"0", file.c_str()) != FALSE;
}
