#include "pch.h"
#include "ImeSwitcher.h"
#include <algorithm>
#include <utility>

namespace {
    SwitchIssue RestoreDefault(DWORD saved, const std::vector<HKL>& layouts)
    {
        const HKL current = Layout::Default();
        if (HandleToULong(current) == saved) return SwitchIssue::None;
        if (const HKL original = Layout::Resolve(saved, layouts))
            return Layout::SetDefault(original) ? SwitchIssue::None : SwitchIssue::DefaultLayout;

        // 原本就是美式键盘时，开启英文模式无需改动默认布局。
        // 若本次登录未加载它，保留系统当前有效的默认布局。
        if (saved == Layout::usEnglishHkl && Layout::Resolve(HandleToULong(current), layouts))
            return SwitchIssue::None;
        return SwitchIssue::Original;
    }
}

bool ImeSwitcher::Disable(HWND window, std::time_t deadline)
{
    if (IsDisabled() || deadline < 0) return false;
    const HKL original = Layout::Default();
    const DWORD thread = Layout::Thread(window);
    const HKL active = thread ? Layout::Current(thread) : original;
    const auto layouts = Layout::Loaded();
    if (!original || !active || !Layout::Resolve(HandleToULong(original), layouts) ||
        !Layout::Resolve(HandleToULong(active), layouts)) return Fail(SwitchIssue::Original);

    m_english = Layout::English();
    if (!m_english) return Fail(SwitchIssue::English);
    AppSettings snapshot{ HandleToULong(original), HandleToULong(active) };
    snapshot.restoreAt = deadline;
    if (thread) snapshot.targets[thread] = { { window }, snapshot.savedActive };
    if (!snapshot.Save(m_file)) return Fail(SwitchIssue::Settings);
    m_snapshot = std::move(snapshot);
    if (original != m_english && !Layout::SetDefault(m_english)) return Rollback(SwitchIssue::DefaultLayout);
    if (!Enforce(window)) return Rollback(m_issue);
    return true;
}

bool ImeSwitcher::Rollback(SwitchIssue issue)
{
    // 成功回滚后提示最初的失败原因，回滚未完成时优先提示恢复问题。
    if (Restore()) m_issue = issue;
    return false;
}

bool ImeSwitcher::Reschedule(std::time_t deadline)
{
    if (!IsDisabled() || Restoring() || deadline < 0 || !AppSettings::SaveDeadline(m_file, deadline))
        return false;
    m_snapshot.restoreAt = deadline;
    return true;
}

bool ImeSwitcher::LoadSnapshot(HWND window)
{
    AppSettings saved;
    if (!saved.Load(m_file))
    {
        m_snapshot = {};
        return true;
    }
    if (saved.format == AppSettings::Format::Invalid)
    {
        // 损坏的记录只允许重读，不能将它当成自由输入而覆盖原文件。
        m_snapshot = {};
        m_snapshot.format = AppSettings::Format::Invalid;
        m_snapshot.pendingRestore = true;
        return Fail(SwitchIssue::Record);
    }
    // 兼容旧版在已为英文时写入的 KLID。
    if (saved.savedActive == 0x00000409) saved.savedActive = Layout::usEnglishHkl;
    if (saved.savedDefault == 0x00000409) saved.savedDefault = Layout::usEnglishHkl;
    if (saved.format == AppSettings::Format::Legacy)
    {
        // 旧版没有窗口身份。只有前台仍为美式键盘时才沿用旧布局，其余由 Enforce 记录实际布局。
        saved.savedDefault = saved.savedActive;
        const DWORD thread = Layout::Thread(window);
        if (!saved.pendingRestore && saved.savedActive != Layout::usEnglishHkl && thread &&
            HandleToULong(Layout::Current(thread)) == Layout::usEnglishHkl)
            saved.targets[thread] = { { window }, saved.savedActive };
        saved.format = AppSettings::Format::Current;
        if (!saved.Save(m_file)) return Fail(SwitchIssue::Settings);
    }

    m_snapshot = std::move(saved);
    return true;
}

bool ImeSwitcher::Resume(HWND window, std::time_t now)
{
    m_issue = SwitchIssue::None;
    if (!LoadSnapshot(window)) return false;
    if (!IsDisabled()) return true;
    if (Restoring() || RestoreDue(now)) return Restore();
    m_english = Layout::English();
    if (!m_english) return Rollback(SwitchIssue::English);
    if (!Layout::Resolve(m_snapshot.savedDefault)) return Rollback(SwitchIssue::Original);
    if (Layout::Default() != m_english && !Layout::SetDefault(m_english)) return Rollback(SwitchIssue::DefaultLayout);
    if (!Enforce(window)) return Rollback(m_issue);
    return true;
}

bool ImeSwitcher::TrackWindow(HWND window, DWORD thread, HKL current)
{
    // 同一线程共享原布局。即使已经是英文，也要记住该线程上可以接替旧窗口的新窗口。
    auto& targets = m_snapshot.targets;
    const auto found = targets.find(thread);
    if (found != targets.end())
    {
        const auto& windows = found->second.windows;
        if (std::find(windows.begin(), windows.end(), window) != windows.end()) return true;
    }
    else if (current == m_english) return true;

    // 只有旧窗口仍能验证线程身份时才沿用原布局，避免线程号被复用。
    for (auto it = targets.begin(); it != targets.end(); )
    {
        auto& windows = it->second.windows;
        windows.erase(std::remove_if(windows.begin(), windows.end(),
            [id = it->first](HWND w) { return Layout::Thread(w) != id; }), windows.end());
        if (windows.empty()) it = targets.erase(it);
        else ++it;
    }
    if (!targets.count(thread))
    {
        if (current == m_english) return true;
        if (!Layout::Resolve(HandleToULong(current))) return Fail(SwitchIssue::Original);
    }
    auto& target = targets[thread];
    if (!target.original) target.original = HandleToULong(current);
    target.windows.push_back(window);
    if (m_snapshot.SaveTargets(m_file)) return true;
    target.windows.pop_back();
    if (target.windows.empty()) targets.erase(thread);
    return Fail(SwitchIssue::Settings);
}

bool ImeSwitcher::Enforce(HWND window)
{
    if (!IsDisabled() || Restoring() || !m_english) return false;
    m_issue = SwitchIssue::None;
    const DWORD thread = Layout::Thread(window);
    if (!thread) return true;
    const HKL current = Layout::Current(thread);
    if (!current) return Fail(SwitchIssue::Window);
    if (!TrackWindow(window, thread, current)) return false;
    if (current == m_english) return true;
    if (!Layout::Request(window, m_english) || Layout::Current(thread) != m_english)
        return Fail(SwitchIssue::Window);
    return true;
}

bool ImeSwitcher::Restore()
{
    m_issue = SwitchIssue::None;
    if (m_snapshot.format == AppSettings::Format::Invalid && !LoadSnapshot(nullptr)) return false;
    if (!IsDisabled()) return true;
    m_snapshot.pendingRestore = true;
    const bool recorded = AppSettings::MarkPending(m_file);
    const auto saveIssue = recorded ? SwitchIssue::Settings : SwitchIssue::UnsavedRestore;
    // 借助同一次枚举确认原布局和当前默认布局，枚举失败时保留需要切换的记录。
    const auto layouts = Layout::Loaded();
    m_issue = RestoreDefault(m_snapshot.savedDefault, layouts);

    // 限制一次恢复占用托盘线程的总时间，失败项留待重试。
    const ULONGLONG start = m_ticks();
    auto& targets = m_snapshot.targets;
    for (DWORD thread : m_snapshot.TargetOrder())
    {
        const auto& target = targets.at(thread);
        const auto live = std::find_if(target.windows.rbegin(), target.windows.rend(),
            [thread](HWND w) { return Layout::Thread(w) == thread; });
        if (live != target.windows.rend() && HandleToULong(Layout::Current(thread)) != target.original)
        {
            if (m_ticks() - start >= 400)
            {
                m_snapshot.nextThread = thread;
                if (m_issue == SwitchIssue::None) m_issue = SwitchIssue::Timeout;
                break;
            }
            const HKL layout = Layout::Resolve(target.original, layouts);
            if (!layout || !Layout::Request(*live, layout) || Layout::Current(thread) != layout)
            {
                if (m_issue == SwitchIssue::None) m_issue = layout ? SwitchIssue::Window : SwitchIssue::Original;
                continue;
            }
        }
        targets.erase(thread);
    }
    if (m_issue != SwitchIssue::None)
    {
        if (!m_snapshot.Save(m_file)) m_issue = saveIssue;
        return false;
    }
    if (!AppSettings::Clear(m_file)) return Fail(saveIssue);
    m_snapshot = {};
    m_english = nullptr;
    return true;
}
