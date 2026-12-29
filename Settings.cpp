#include "pch.h"
#include "Settings.h"

namespace {
    constexpr auto section = L"Settings";
    constexpr auto hexDigits = L"0123456789abcdefABCDEF";
    constexpr DWORD targetsCapacity = 8192;
    constexpr DWORD targetLength = 24;

    // 仅在配置无法写入时使用同目录的空文件，不覆盖或删除同名目录、链接及非空文件。
    enum class Marker { Absent, Pending, Unavailable };

    Marker CheckMarker(const std::wstring& path)
    {
        WIN32_FILE_ATTRIBUTE_DATA data{};
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data))
            return GetLastError() == ERROR_FILE_NOT_FOUND ? Marker::Absent : Marker::Unavailable;
        if ((data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
            data.nFileSizeHigh || data.nFileSizeLow) return Marker::Unavailable;
        return Marker::Pending;
    }

    bool RemoveMarker(const std::wstring& file)
    {
        const auto path = file + L".restore";
        const auto state = CheckMarker(path);
        return state == Marker::Absent || (state == Marker::Pending && DeleteFileW(path.c_str()));
    }

    DWORD ReadLayout(const std::wstring& file, const wchar_t* key)
    {
        wchar_t value[10]{};
        if (GetPrivateProfileStringW(section, key, L"", value, 10, file.c_str()) != 8 ||
            wcsspn(value, hexDigits) != 8)
            return 0;
        return wcstoul(value, nullptr, 16);
    }

    bool IsLegacy(const std::wstring& file)
    {
        // 只有确实缺少新版字段才允许迁移。空值、非法值和不完整的键名列表都不能算旧版。
        wchar_t keys[256]{};
        const DWORD count = GetPrivateProfileStringW(section, nullptr, L"", keys, _countof(keys), file.c_str());
        if (!count || count >= _countof(keys) - 2) return false;
        for (auto key = keys; *key; key += wcslen(key) + 1)
            if (!_wcsicmp(key, L"SavedDefaultHex") || !_wcsicmp(key, L"Targets") ||
                !_wcsicmp(key, L"RestoreAt")) return false;
        return true;
    }
}

bool AppSettings::Load(const std::wstring& file)
{
    const UINT state = GetPrivateProfileIntW(section, L"ImeDisabled", 0, file.c_str());
    if (!state) return false;
    pendingRestore = state == 2 || CheckMarker(file + L".restore") == Marker::Pending;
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
    nextThread = 0;
    format = Format::Current;
    if (state > 2 || !savedActive) format = Format::Invalid;
    else if (!savedDefault) format = IsLegacy(file) ? Format::Legacy : Format::Invalid;
    if (format != Format::Current) return true;

    wchar_t data[targetsCapacity]{};
    const DWORD count = GetPrivateProfileStringW(section, L"Targets", L"", data, targetsCapacity, file.c_str());
    if (count % targetLength || wcsspn(data, hexDigits) != count) format = Format::Invalid;
    for (DWORD pos = 0; pos < count && format == Format::Current; pos += targetLength)
    {
        DWORD thread, window, layout;
        if (swscanf_s(data + pos, L"%8lx%8lx%8lx", &thread, &window, &layout) != 3 ||
            !thread || !window || !layout)
        {
            format = Format::Invalid;
            break;
        }
        if (pos == 0 && pendingRestore) nextThread = thread;
        auto& target = targets[thread];
        if (target.original && target.original != layout) format = Format::Invalid;
        target.original = layout;
        target.windows.push_back(static_cast<HWND>(ULongToHandle(window)));
    }
    return true;
}

bool AppSettings::SaveDeadline(const std::wstring& file, std::time_t deadline)
{
    return WritePrivateProfileStringW(section, L"RestoreAt", std::to_wstring(deadline).c_str(), file.c_str()) != FALSE;
}

std::vector<DWORD> AppSettings::TargetOrder() const
{
    // 从上次超时处继续，绕回开头后再重试已失败的线程。保存时沿用这个顺序。
    std::vector<DWORD> order;
    order.reserve(targets.size());
    auto it = targets.lower_bound(nextThread);
    while (order.size() < targets.size())
    {
        if (it == targets.end()) it = targets.begin();
        order.push_back(it->first);
        ++it;
    }
    return order;
}

bool AppSettings::SaveTargets(const std::wstring& file) const
{
    // 每条记录由线程 ID、窗口句柄、原布局组成，均为八位十六进制。
    std::wstring data;
    for (DWORD thread : TargetOrder())
    {
        const auto& target = targets.at(thread);
        for (HWND window : target.windows)
        {
            if (data.size() + targetLength >= targetsCapacity) return false;
            wchar_t record[targetLength + 1];
            swprintf_s(record, L"%08lX%08lX%08lX", thread, HandleToULong(window), target.original);
            data += record;
        }
    }
    return WritePrivateProfileStringW(section, L"Targets", data.c_str(), file.c_str()) != FALSE;
}

bool AppSettings::Save(const std::wstring& file) const
{
    if (!pendingRestore && !RemoveMarker(file)) return false;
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

bool AppSettings::MarkPending(const std::wstring& file)
{
    // 先单独提交恢复意图，避免写入窗口列表失败时仍留下“继续英文”的状态。
    if (GetPrivateProfileIntW(section, L"ImeDisabled", 0, file.c_str()) == 2 ||
        WritePrivateProfileStringW(section, L"ImeDisabled", L"2", file.c_str())) return true;
    const auto path = file + L".restore";
    HANDLE marker = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (marker == INVALID_HANDLE_VALUE) return CheckMarker(path) == Marker::Pending;
    return CloseHandle(marker) != FALSE;
}

bool AppSettings::Clear(const std::wstring& file)
{
    return WritePrivateProfileStringW(section, L"ImeDisabled", L"0", file.c_str()) && RemoveMarker(file);
}
