#include "pch.h"
#include "ImeSwitcher.h"
#include <cstdio>

// 隔离系统布局接口和超时计时。配置文件、状态切换与恢复均运行实际代码。
namespace {
    const HKL zh = reinterpret_cast<HKL>(0x08040804);
    const HKL en = reinterpret_cast<HKL>(0x04090409);
    const HKL jp = reinterpret_cast<HKL>(0x04110411);
    const HWND app = reinterpret_cast<HWND>(1);
    const HWND other = reinterpret_cast<HWND>(2);
    const HWND sibling = reinterpret_cast<HWND>(3);
    HWND closed = nullptr;
    HKL systemLayout = zh, active = zh, second = jp;
    HKL unloaded = nullptr;
    bool failNextList = false;
    bool stallFirst = false;
    ULONGLONG ticks = 0;
    ULONGLONG WINAPI Ticks() { return ticks; }
    bool denyDefault = false, denyRequest = false, ignoreRequest = false, missingEnglish = false;
}
namespace Layout {
    HKL Default() { return systemLayout; }
    bool SetDefault(HKL layout) {
        if (denyDefault) return false;
        systemLayout = layout;
        return true;
    }
    HKL English() { return missingEnglish ? nullptr : en; }
    std::vector<HKL> Loaded() {
        if (failNextList) { failNextList = false; return {}; }
        std::vector<HKL> layouts;
        for (HKL layout : { zh, en, jp })
            if (layout != unloaded) layouts.push_back(layout);
        return layouts;
    }
    DWORD Thread(HWND window) {
        if (window == closed) return 0;
        return window == sibling ? 1 : HandleToULong(window);
    }
    HKL Current(DWORD thread) { return thread == 1 ? active : second; }
    bool Request(HWND window, HKL layout) {
        if (stallFirst && window == app) { ticks += 400; return false; }
        if (denyRequest) return false;
        if (!ignoreRequest) (Thread(window) == 1 ? active : second) = layout;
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

    // 同一线程的窗口共享布局。无论关闭哪个窗口，剩余窗口都应恢复，进程重启后也一样。
    for (HWND closing : { app, sibling })
    {
        ImeSwitcher shared(file);
        CHECK(shared.Disable(app));
        CHECK(shared.Enforce(sibling) && active == en);
        closed = closing;
        if (closing == app)
            CHECK(shared.Restore() && active == zh);
        else
        {
            ImeSwitcher restarted(file);
            CHECK(restarted.Resume(nullptr) && restarted.Restore() && active == zh);
        }
        closed = nullptr;
    }

    // 旧窗口已失效才看到相同线程号时，不能把原布局套用到新的英文窗口。
    CHECK(ime.Disable(app));
    closed = app;
    CHECK(ime.Enforce(sibling) && ime.Restore() && active == en);
    closed = nullptr;
    active = zh;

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
    CHECK(ime.LastIssue() == SwitchIssue::DefaultLayout);
    denyDefault = false;
    CHECK(ime.Restore() && systemLayout == zh && active == en);
    active = zh;
    denyDefault = true;
    CHECK(!ime.Disable(app) && !ime.IsDisabled() && active == zh);
    CHECK(ime.LastIssue() == SwitchIssue::DefaultLayout);
    denyDefault = false;
    denyRequest = true;
    CHECK(!ime.Disable(app) && systemLayout == zh && !ime.IsDisabled());
    CHECK(ime.LastIssue() == SwitchIssue::Window);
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

    // 美式键盘未加载时，仍须逐个恢复匹配的窗口，失败时保留重试记录。
    unloaded = en;
    AppSettings saved{ 0x04090409, 0x04110411, true };
    saved.targets[1] = { { app }, saved.savedActive };
    CHECK(saved.Save(file));
    denyRequest = true;
    ImeSwitcher recovery(file);
    CHECK(!recovery.Resume(app) && recovery.LastIssue() == SwitchIssue::Window);
    CHECK(saved.Load(file) && saved.pendingRestore && saved.targets.size() == 1);
    denyRequest = false;
    CHECK(recovery.Restore() && systemLayout == zh && active == jp);
    CHECK(!saved.Load(file) && !recovery.IsDisabled());
    active = zh;

    // 当前默认无法确认，或缺少的是其他原布局时，不能丢弃恢复记录。
    systemLayout = nullptr;
    saved = { 0x04090409, 0x04090409, true };
    CHECK(saved.Save(file));
    CHECK(!recovery.Resume(app) && recovery.LastIssue() == SwitchIssue::Original);
    CHECK(saved.Load(file) && saved.pendingRestore);
    systemLayout = reinterpret_cast<HKL>(0x12345678);
    CHECK(!recovery.Restore() && recovery.Restoring());
    systemLayout = zh;
    CHECK(recovery.Restore() && systemLayout == zh);
    unloaded = jp;
    saved = { 0x04110411, 0x04110411, true };
    CHECK(saved.Save(file));
    CHECK(!recovery.Resume(app) && recovery.LastIssue() == SwitchIssue::Original);
    CHECK(saved.Load(file) && saved.pendingRestore && systemLayout == zh);
    unloaded = nullptr;
    CHECK(recovery.Restore() && systemLayout == jp);

    // 枚举瞬时失败不能被误判成美式键盘未加载。重试时仍能恢复原默认布局。
    saved = { 0x04090409, 0x04090409, true };
    CHECK(saved.Save(file));
    failNextList = true;
    CHECK(!recovery.Resume(app) && recovery.Restoring() && systemLayout == jp);
    CHECK(saved.Load(file) && saved.pendingRestore && saved.savedDefault == Layout::usEnglishHkl);
    CHECK(recovery.Restore() && systemLayout == en && !saved.Load(file));

    // 到期时系统默认已与旧版记录一致，即使枚举列表未同步也无需重新设置。
    unloaded = systemLayout = en;
    saved = { 0x00000409, 0x00000409, false, 5000 };
    CHECK(saved.Save(file));
    CHECK(recovery.Resume(app, 5000) && !recovery.IsDisabled() && systemLayout == en);
    unloaded = nullptr;

    // 同一线程的多个窗口只能对应同一个原布局。损坏的记录不能部分执行后清除。
    for (const auto* invalid : { L"0000000100000001080408040", L"000000010000000100000000",
                                 L"000000010000000108040804000000010000000304110411" })
    {
        saved = { 0x08040804, 0x08040804, true };
        CHECK(saved.Save(file));
        CHECK(WritePrivateProfileStringW(L"Settings", L"Targets", invalid, file));
        ImeSwitcher broken(file);
        CHECK(!broken.Resume(other) && broken.LastIssue() == SwitchIssue::Record && systemLayout == en);
        CHECK(GetPrivateProfileIntW(L"Settings", L"ImeDisabled", 0, file) == 2);
    }

    // 新版记录的默认布局缺失或损坏时，不能按旧配置迁移，也不能改动无关的前台窗口。
    const wchar_t* invalidDefaults[] = { L"ZZZZZZZZ", L"00000000", L"", L"?", nullptr };
    for (const auto* invalid : invalidDefaults)
    {
        systemLayout = second = zh;
        active = en;
        saved = { 0x08040804, 0x04110411, true };
        saved.targets[1] = { { app }, saved.savedActive };
        CHECK(saved.Save(file));
        CHECK(WritePrivateProfileStringW(L"Settings", L"SavedDefaultHex", invalid, file));
        ImeSwitcher broken(file);
        CHECK(!broken.Resume(other) && broken.LastIssue() == SwitchIssue::Record);
        CHECK(!broken.Disable(other) && broken.Restoring() && !broken.Restore());
        CHECK(systemLayout == zh && active == en && second == zh);
        CHECK(GetPrivateProfileIntW(L"Settings", L"ImeDisabled", 0, file) == 2);
        CHECK(saved.Load(file) && saved.savedDefault == 0 && saved.targets.count(2) == 0);
        CHECK(WritePrivateProfileStringW(L"Settings", L"SavedDefaultHex", L"08040804", file));
        CHECK(broken.Restore() && !broken.IsDisabled() && active == jp && second == zh);
    }
    second = jp;

    CHECK(WritePrivateProfileStringW(L"Settings", nullptr, nullptr, file));
    CHECK(WritePrivateProfileStringW(L"Settings", L"ImeDisabled", L"1", file));
    CHECK(WritePrivateProfileStringW(L"Settings", L"SavedLayoutHex", L"08040804", file));
    active = systemLayout = en;
    ImeSwitcher legacy(file);
    CHECK(legacy.Resume(app) && legacy.Restore() && active == zh && systemLayout == zh);

    // 旧版仅存美式键盘时，不能凭空给本次前台窗口登记一个无法恢复的英文布局。
    CHECK(WritePrivateProfileStringW(L"Settings", nullptr, nullptr, file));
    CHECK(WritePrivateProfileStringW(L"Settings", L"ImeDisabled", L"1", file));
    CHECK(WritePrivateProfileStringW(L"Settings", L"SavedLayoutHex", L"00000409", file));
    unloaded = en;
    missingEnglish = true;
    CHECK(!legacy.Resume(app) && !legacy.IsDisabled() && legacy.LastIssue() == SwitchIssue::English);
    CHECK(!saved.Load(file) && systemLayout == zh && active == zh);
    unloaded = nullptr;
    missingEnglish = false;

    // 旧版记录中文，但程序重启时前台已经换成日文窗口。退出时应恢复该窗口自己的布局。
    CHECK(WritePrivateProfileStringW(L"Settings", nullptr, nullptr, file));
    CHECK(WritePrivateProfileStringW(L"Settings", L"ImeDisabled", L"1", file));
    CHECK(WritePrivateProfileStringW(L"Settings", L"SavedLayoutHex", L"08040804", file));
    CHECK(legacy.Resume(other) && second == en);
    CHECK(legacy.Restore() && second == jp && systemLayout == zh);

    // 默认布局尚未加载时，不能进入不可恢复的英文模式。
    systemLayout = reinterpret_cast<HKL>(0x12345678);
    CHECK(!legacy.Disable(app) && !legacy.IsDisabled() && active == zh);
    CHECK(legacy.LastIssue() == SwitchIssue::Original);
    systemLayout = zh;
    missingEnglish = true;
    CHECK(!legacy.Disable(app) && legacy.LastIssue() == SwitchIssue::English);
    missingEnglish = false;

    ImeSwitcher badPath(std::wstring(file) + L"\\no.ini");
    CHECK(!badPath.Disable(app) && active == zh && systemLayout == zh);
    CHECK(badPath.LastIssue() == SwitchIssue::Settings);

    // 配置在运行中变成只读时，仍要先恢复输入。重启后不能沿用磁盘上过期的开启状态。
    for (bool denied : { false, true })
    {
        ImeSwitcher readOnly(file);
        CHECK(readOnly.Disable(app) && systemLayout == en && active == en);
        CHECK(SetFileAttributesW(file, FILE_ATTRIBUTE_READONLY));
        denyRequest = denied;
        const bool restored = readOnly.Restore();
        ImeSwitcher stillReadOnly(file);
        const bool resumed = stillReadOnly.Resume(app);
        denyRequest = false;
        CHECK(SetFileAttributesW(file, FILE_ATTRIBUTE_NORMAL));
        CHECK(!restored && readOnly.Restoring() && readOnly.LastIssue() == SwitchIssue::Settings);
        CHECK(!resumed && stillReadOnly.Restoring());
        CHECK(systemLayout == zh && active == (denied ? en : zh));
        CHECK(GetPrivateProfileIntW(L"Settings", L"ImeDisabled", 0, file) == 1);
        ImeSwitcher reopened(file);
        CHECK(reopened.Resume(app) && !reopened.IsDisabled() && systemLayout == zh && active == zh);
        CHECK(!saved.Load(file));
        CHECK(GetFileAttributesW((std::wstring(file) + L".restore").c_str()) == INVALID_FILE_ATTRIBUTES);
    }

    // 首个窗口耗尽本轮时间，下一轮必须优先恢复未尝试过的窗口，重启也要保留进度。
    for (bool restart : { false, true })
    {
        ImeSwitcher slow(file, Ticks), next(file, Ticks);
        CHECK(slow.Disable(app) && slow.Enforce(other));
        stallFirst = true;
        CHECK(!slow.Restore() && active == en && second == en);
        CHECK(!(restart ? next.Resume(nullptr) : slow.Restore()));
        CHECK(active == en && second == jp);
        CHECK(saved.Load(file) && saved.pendingRestore && saved.targets.size() == 1 && saved.targets.count(1));
        stallFirst = false;
        CHECK((restart ? next : slow).Restore() && active == zh && !saved.Load(file));
    }

    // 手动模式不设期限。定时模式在重启时沿用绝对时间，调整时不改动窗口记录。
    ImeSwitcher timed(file);
    CHECK(timed.Disable(app) && timed.RestoreAt() == 0 && !timed.RestoreDue(9999));
    CHECK(timed.Enforce(other) && timed.Reschedule(5500000000LL));
    CHECK(!timed.RestoreDue(5499999999LL) && timed.RestoreDue(5500000000LL));
    ImeSwitcher continued(file);
    CHECK(continued.Resume(app, 5499999999LL) && continued.IsDisabled());
    CHECK(continued.RestoreAt() == 5500000000LL);
    CHECK(continued.Reschedule(0) && !continued.RestoreDue(5500000001LL));
    CHECK(continued.Reschedule(6000));
    ImeSwitcher expired(file);
    CHECK(expired.Resume(other, 6000) && !expired.IsDisabled());
    CHECK(systemLayout == zh && active == zh && second == jp);
    CHECK(!expired.Reschedule(1234));

    // 到期恢复被拒绝时停止强制英文，保留重试入口。重新开启不沿用上次期限。
    CHECK(expired.Disable(app, 1000));
    denyRequest = true;
    ImeSwitcher pending(file);
    CHECK(!pending.Resume(app, 1001) && pending.Restoring() && systemLayout == zh);
    CHECK(!pending.RestoreDue(1002) && !pending.Reschedule(3000));
    denyRequest = false;
    CHECK(pending.Restore() && active == zh && pending.RestoreAt() == 0);
    CHECK(pending.LastIssue() == SwitchIssue::None);
    CHECK(pending.Disable(app) && pending.RestoreAt() == 0);
    ImeSwitcher untimed(file);
    CHECK(untimed.Resume(other, 5000) && untimed.IsDisabled() && untimed.Restore());
    CHECK(systemLayout == zh && active == zh && second == jp);
    for (const auto* invalid : { L"abc", L"-1", L"99999999999", L"18446744073709551615" })
    {
        CHECK(untimed.Disable(app, 6000));
        CHECK(WritePrivateProfileStringW(L"Settings", L"RestoreAt", invalid, file));
        ImeSwitcher invalidTime(file);
        CHECK(invalidTime.Resume(app, 5000) && !invalidTime.IsDisabled());
        CHECK(systemLayout == zh && active == zh);
        CHECK(untimed.Restore());
    }
    CHECK(DeleteFileW(file));
    return 0;
}
