#include "pch.h"
#include "ImeSwitcher.h"

bool ImeSwitcher::Disable(HWND window, std::time_t deadline)
{
    if (IsDisabled() || deadline < 0) return false;
    const HKL original = Layout::Default();
    const DWORD thread = Layout::Thread(window);
    const HKL active = thread ? Layout::Current(thread) : original;
    if (!original || !active || !Layout::Resolve(HandleToULong(original)) ||
        !Layout::Resolve(HandleToULong(active))) return Fail(SwitchIssue::Original);

    m_english = Layout::English();
    if (!m_english) return Fail(SwitchIssue::English);
    AppSettings snapshot{ HandleToULong(original), HandleToULong(active) };
    snapshot.restoreAt = deadline;
    if (thread) snapshot.targets[thread] = { window, snapshot.savedActive };
    if (!snapshot.Save(m_file)) return Fail(SwitchIssue::Settings);
    m_snapshot = snapshot;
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

bool ImeSwitcher::Resume(HWND window, std::time_t now)
{
    m_issue = SwitchIssue::None;
    AppSettings saved;
    if (!saved.Load(m_file)) return true;
    // 兼容旧版在已为英文时写入的 KLID。
    if (saved.savedActive == 0x00000409) saved.savedActive = 0x04090409;
    if (saved.savedDefault == 0x00000409) saved.savedDefault = 0x04090409;
    if (!saved.savedActive) return Fail(SwitchIssue::Record);
    if (!saved.savedDefault)
    {
        // 旧配置没有独立的系统默认布局和窗口记录。
        saved.savedDefault = saved.savedActive;
        if (const DWORD thread = Layout::Thread(window))
            saved.targets[thread] = { window, saved.savedActive };
        if (!saved.Save(m_file)) return Fail(SwitchIssue::Settings);
    }

    m_snapshot = saved;
    if (saved.pendingRestore || RestoreDue(now)) return Restore();
    m_english = Layout::English();
    if (!Layout::Resolve(saved.savedDefault)) return Rollback(SwitchIssue::Original);
    if (!m_english) return Rollback(SwitchIssue::English);
    if (Layout::Default() != m_english && !Layout::SetDefault(m_english)) return Rollback(SwitchIssue::DefaultLayout);
    if (!Enforce(window)) return Rollback(m_issue);
    return true;
}

bool ImeSwitcher::Enforce(HWND window)
{
    if (!IsDisabled() || Restoring() || !m_english) return false;
    m_issue = SwitchIssue::None;
    const DWORD thread = Layout::Thread(window);
    if (!thread) return true;
    const HKL current = Layout::Current(thread);
    if (!current) return Fail(SwitchIssue::Window);
    if (current == m_english) return true;

    // 同一线程多次误触切换时，只保存第一次看到的布局。
    auto& targets = m_snapshot.targets;
    const auto found = targets.find(thread);
    if (found == targets.end() || found->second.window != window)
    {
        for (auto it = targets.begin(); it != targets.end(); )
        {
            if (Layout::Thread(it->second.window) != it->first) it = targets.erase(it);
            else ++it;
        }
        if (!Layout::Resolve(HandleToULong(current))) return Fail(SwitchIssue::Original);
        const auto previous = targets[thread];
        auto& target = targets[thread];
        if (!target.original) target.original = HandleToULong(current);
        target.window = window;
        if (!m_snapshot.SaveTargets(m_file))
        {
            if (previous.window) target = previous;
            else targets.erase(thread);
            return Fail(SwitchIssue::Settings);
        }
    }
    if (!Layout::Request(window, m_english) || Layout::Current(thread) != m_english)
        return Fail(SwitchIssue::Window);
    return true;
}

bool ImeSwitcher::Restore()
{
    m_issue = SwitchIssue::None;
    if (!IsDisabled()) return true;
    m_snapshot.pendingRestore = true;
    m_snapshot.Save(m_file);
    const HKL original = Layout::Resolve(m_snapshot.savedDefault);
    if (!original) m_issue = SwitchIssue::Original;
    else if (Layout::Default() != original && !Layout::SetDefault(original)) m_issue = SwitchIssue::DefaultLayout;

    // 限制一次恢复占用托盘线程的总时间，失败项留待重试。
    const ULONGLONG start = GetTickCount64();
    auto& targets = m_snapshot.targets;
    for (auto it = targets.begin(); it != targets.end(); )
    {
        const auto& [thread, target] = *it;
        if (Layout::Thread(target.window) == thread && HandleToULong(Layout::Current(thread)) != target.original)
        {
            if (GetTickCount64() - start >= 400)
            {
                if (m_issue == SwitchIssue::None) m_issue = SwitchIssue::Timeout;
                break;
            }
            const HKL layout = Layout::Resolve(target.original);
            if (!layout || !Layout::Request(target.window, layout) || Layout::Current(thread) != layout)
            {
                if (m_issue == SwitchIssue::None) m_issue = layout ? SwitchIssue::Window : SwitchIssue::Original;
                ++it;
                continue;
            }
        }
        it = targets.erase(it);
    }
    if (m_issue != SwitchIssue::None)
    {
        if (!m_snapshot.Save(m_file)) m_issue = SwitchIssue::Settings;
        return false;
    }
    if (!AppSettings::Clear(m_file)) return Fail(SwitchIssue::Settings);
    m_snapshot = {};
    m_english = nullptr;
    return true;
}
