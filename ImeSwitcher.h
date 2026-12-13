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

class ImeSwitcher
{
public:
    explicit ImeSwitcher(const std::wstring& file) : m_file(file) {}
    bool IsDisabled() const { return m_snapshot.savedDefault != 0; }
    bool Restoring() const { return m_snapshot.pendingRestore; }
    bool Disable(HWND window);
    bool Resume(HWND window);
    bool Enforce(HWND window);
    bool Restore();

private:
    std::wstring m_file;
    AppSettings m_snapshot;
    HKL m_english = nullptr;
};
