#include "pch.h"
#include "ImeSwitcher.h"

bool ImeSwitcher::Disable(HWND window)
{
    if (IsDisabled()) return false;
    const HKL original = Layout::Default();
    const DWORD thread = Layout::Thread(window);
    const HKL active = thread ? Layout::Current(thread) : original;
    if (!original || !active || !Layout::Resolve(HandleToULong(original)) ||
        !Layout::Resolve(HandleToULong(active))) return false;

    m_english = Layout::English();
    if (!m_english) return false;
    AppSettings snapshot{ HandleToULong(original), HandleToULong(active) };
    if (thread) snapshot.targets[thread] = { window, snapshot.savedActive };
    if (!snapshot.Save(m_file)) return false;
    m_snapshot = snapshot;
    if ((original == m_english || Layout::SetDefault(m_english)) && Enforce(window))
        return true;

    // 任何一步失败都尝试回滚，未完成时保留恢复记录。
    Restore();
    return false;
}

bool ImeSwitcher::Resume(HWND window)
{
    AppSettings saved;
    if (!saved.Load(m_file)) return true;
    // 兼容旧版在已为英文时写入的 KLID。
    if (saved.savedActive == 0x00000409) saved.savedActive = 0x04090409;
    if (saved.savedDefault == 0x00000409) saved.savedDefault = 0x04090409;
    if (!saved.savedActive) return false;
    if (!saved.savedDefault)
    {
        // 旧配置没有独立的系统默认布局和窗口记录。
        saved.savedDefault = saved.savedActive;
        if (const DWORD thread = Layout::Thread(window))
            saved.targets[thread] = { window, saved.savedActive };
        if (!saved.Save(m_file)) return false;
    }

    m_snapshot = saved;
    if (saved.pendingRestore) return Restore();
    m_english = Layout::English();
    if (!Layout::Resolve(saved.savedDefault) || !m_english ||
        (Layout::Default() != m_english && !Layout::SetDefault(m_english)) || !Enforce(window))
    {
        Restore();
        return false;
    }
    return true;
}

bool ImeSwitcher::Enforce(HWND window)
{
    if (!IsDisabled() || Restoring() || !m_english) return false;
    const DWORD thread = Layout::Thread(window);
    if (!thread) return true;
    const HKL current = Layout::Current(thread);
    if (!current) return false;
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
        if (!Layout::Resolve(HandleToULong(current))) return false;
        const auto previous = targets[thread];
        auto& target = targets[thread];
        if (!target.original) target.original = HandleToULong(current);
        target.window = window;
        if (!m_snapshot.SaveTargets(m_file))
        {
            if (previous.window) target = previous;
            else targets.erase(thread);
            return false;
        }
    }
    return Layout::Request(window, m_english) && Layout::Current(thread) == m_english;
}

bool ImeSwitcher::Restore()
{
    if (!IsDisabled()) return true;
    m_snapshot.pendingRestore = true;
    m_snapshot.Save(m_file);
    const HKL original = Layout::Resolve(m_snapshot.savedDefault);
    bool restored = original && (Layout::Default() == original || Layout::SetDefault(original));

    // 限制一次恢复占用托盘线程的总时间，失败项留待重试。
    const ULONGLONG start = GetTickCount64();
    auto& targets = m_snapshot.targets;
    for (auto it = targets.begin(); it != targets.end(); )
    {
        const auto& [thread, target] = *it;
        if (Layout::Thread(target.window) == thread && HandleToULong(Layout::Current(thread)) != target.original)
        {
            if (GetTickCount64() - start >= 400) break;
            const HKL layout = Layout::Resolve(target.original);
            if (!layout || !Layout::Request(target.window, layout) || Layout::Current(thread) != layout)
            {
                ++it;
                continue;
            }
        }
        it = targets.erase(it);
    }
    if (!restored || !targets.empty())
    {
        m_snapshot.Save(m_file);
        return false;
    }
    if (!AppSettings::Clear(m_file)) return false;
    m_snapshot = {};
    m_english = nullptr;
    return true;
}
