#include "pch.h"
#include "ImeSwitcher.h"
#include <cstdio>

// 仅替换系统布局接口。配置文件、状态切换与恢复均运行实际代码。
namespace {
    const HKL zh = reinterpret_cast<HKL>(0x08040804);
    const HKL en = reinterpret_cast<HKL>(0x04090409);
    const HKL jp = reinterpret_cast<HKL>(0x04110411);
    const HWND app = reinterpret_cast<HWND>(1);
    const HWND other = reinterpret_cast<HWND>(2);
    HKL systemLayout = zh, active = zh, second = jp;
    bool denyDefault = false, denyRequest = false, ignoreRequest = false;
}
namespace Layout {
    HKL Default() { return systemLayout; }
    bool SetDefault(HKL layout) {
        if (denyDefault) return false;
        systemLayout = layout;
        return true;
    }
    HKL English() { return en; }
    HKL Resolve(DWORD id) {
        for (HKL layout : { zh, en, jp })
            if (HandleToULong(layout) == id) return layout;
        return nullptr;
    }
    DWORD Thread(HWND window) { return HandleToULong(window); }
    HKL Current(DWORD thread) { return thread == 1 ? active : second; }
    bool Request(HWND window, HKL layout) {
        if (denyRequest) return false;
        if (!ignoreRequest) (window == app ? active : second) = layout;
        return true;
    }
}

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); return 1; } } while (false)

int main()
{
    wchar_t dir[MAX_PATH], file[MAX_PATH];
    CHECK(GetTempPathW(MAX_PATH, dir) && GetTempFileNameW(dir, L"DIG", 0, file));
    ImeSwitcher ime(file);
    CHECK(!ime.IsDisabled());
    CHECK(ime.Disable(app));
    CHECK(ime.IsDisabled() && ime.IsDisabled() && active == en && systemLayout == en);
    CHECK(ime.Restore() && !ime.IsDisabled() && active == zh && systemLayout == zh);

    systemLayout = en;
    CHECK(!ime.IsDisabled() && ime.Disable(app));
    CHECK(ime.Enforce(other) && second == en);
    active = jp;
    CHECK(ime.Enforce(app) && active == en);
    CHECK(ime.Restore() && systemLayout == en && active == zh && second == jp);

    systemLayout = zh;
    active = en;
    CHECK(ime.Disable(app) && systemLayout == en);
    denyDefault = true;
    CHECK(!ime.Restore() && ime.IsDisabled());
    denyDefault = false;
    CHECK(ime.Restore() && systemLayout == zh && active == en);
    active = zh;
    denyDefault = true;
    CHECK(!ime.Disable(app) && !ime.IsDisabled() && active == zh);
    denyDefault = false;
    denyRequest = true;
    CHECK(!ime.Disable(app) && systemLayout == zh && !ime.IsDisabled());
    denyRequest = false;

    ignoreRequest = true;
    CHECK(!ime.Disable(app) && active == zh && systemLayout == zh && !ime.IsDisabled());
    ignoreRequest = false;

    CHECK(ime.Disable(app));
    ImeSwitcher restarted(file);
    CHECK(restarted.Resume(app) && restarted.IsDisabled());
    denyRequest = true;
    CHECK(!restarted.Restore() && restarted.IsDisabled());
    denyRequest = false;
    CHECK(restarted.Restore() && active == zh && systemLayout == zh);

    // 进程异常结束后，重启时前台可能已换成另一个应用。
    ImeSwitcher beforeCrash(file);
    CHECK(beforeCrash.Disable(app));
    CHECK(beforeCrash.Enforce(other));
    ImeSwitcher afterCrash(file);
    CHECK(afterCrash.Resume(other) && afterCrash.Restore());
    CHECK(active == zh && second == jp && systemLayout == zh);

    CHECK(afterCrash.Disable(app));
    denyDefault = true;
    CHECK(!afterCrash.Restore());
    denyDefault = false;
    ImeSwitcher retry(file);
    CHECK(retry.Resume(other) && !retry.IsDisabled() && systemLayout == zh && second == jp);

    CHECK(WritePrivateProfileStringW(L"Settings", nullptr, nullptr, file));
    CHECK(WritePrivateProfileStringW(L"Settings", L"ImeDisabled", L"1", file));
    CHECK(WritePrivateProfileStringW(L"Settings", L"SavedLayoutHex", L"08040804", file));
    active = systemLayout = en;
    ImeSwitcher legacy(file);
    CHECK(legacy.Resume(app) && legacy.Restore() && active == zh && systemLayout == zh);

    // 默认布局尚未加载时，不能进入不可恢复的英文模式。
    systemLayout = reinterpret_cast<HKL>(0x12345678);
    CHECK(!legacy.Disable(app) && !legacy.IsDisabled() && active == zh);
    systemLayout = zh;

    ImeSwitcher badPath(std::wstring(file) + L"\\no.ini");
    CHECK(!badPath.Disable(app) && active == zh && systemLayout == zh);
    CHECK(DeleteFileW(file));
    return 0;
}
