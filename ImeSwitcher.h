#pragma once
#include "Settings.h"

namespace Layout {
    HKL Default();
    bool SetDefault(HKL layout);
    HKL English();
    HKL Resolve(DWORD id);
    DWORD Thread(HWND window);
    HKL Current(DWORD thread);
    bool Request(HWND window, HKL layout);
    HWND Foreground();
}

enum class SwitchIssue { None, Original, English, DefaultLayout, Window, Settings, Record, Timeout };

class ImeSwitcher
{
public:
    explicit ImeSwitcher(const std::wstring& file) : m_file(file) {}
    bool IsDisabled() const { return m_snapshot.savedDefault != 0; }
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
    bool Rollback(SwitchIssue issue);

    std::wstring m_file;
    AppSettings m_snapshot;
    HKL m_english = nullptr;
    SwitchIssue m_issue = SwitchIssue::None;
};
