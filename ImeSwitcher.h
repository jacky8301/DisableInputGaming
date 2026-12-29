#pragma once
#include "Settings.h"
#include <vector>

namespace Layout {
    constexpr DWORD usEnglishHkl = 0x04090409;
    HKL Default();
    bool SetDefault(HKL layout);
    HKL English();
    std::vector<HKL> Loaded();
    inline HKL Resolve(DWORD id, const std::vector<HKL>& layouts = Loaded())
    {
        for (HKL layout : layouts)
            if (HandleToULong(layout) == id) return layout;
        return nullptr;
    }
    DWORD Thread(HWND window);
    HKL Current(DWORD thread);
    bool Request(HWND window, HKL layout);
    HWND Foreground();
}

enum class SwitchIssue { None, Original, English, DefaultLayout, Window, Settings, UnsavedRestore, Record, Timeout };

class ImeSwitcher
{
public:
    using TickClock = decltype(&GetTickCount64);
    explicit ImeSwitcher(const std::wstring& file, TickClock ticks = GetTickCount64) : m_file(file), m_ticks(ticks) {}
    bool IsDisabled() const { return m_snapshot.savedDefault != 0 || Restoring(); }
    bool Restoring() const { return m_snapshot.pendingRestore; }
    SwitchIssue LastIssue() const { return m_issue; }
    std::time_t RestoreAt() const { return m_snapshot.restoreAt; }
    bool RestoreDue(std::time_t now) const { return !Restoring() && RestoreAt() > 0 && now >= RestoreAt(); }
    bool Disable(HWND window, std::time_t deadline = 0);
    bool Resume(HWND window, std::time_t now = std::time(nullptr));
    bool Reschedule(std::time_t deadline);
    bool Enforce(HWND window);
    bool Restore();

private:
    bool Fail(SwitchIssue issue) { m_issue = issue; return false; }
    bool LoadSnapshot(HWND window);
    bool TrackWindow(HWND window, DWORD thread, HKL current);
    bool Rollback(SwitchIssue issue);

    std::wstring m_file;
    TickClock m_ticks;
    AppSettings m_snapshot;
    HKL m_english = nullptr;
    SwitchIssue m_issue = SwitchIssue::None;
};
