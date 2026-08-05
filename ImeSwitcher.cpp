#include "pch.h"
#include "ImeSwitcher.h"

// --- Static member initialization ---

bool        ImeSwitcher::s_isDisabled = false;
std::wstring ImeSwitcher::s_savedLayoutHex;
const wchar_t* ImeSwitcher::ENGLISH_LAYOUT = L"00000409";

namespace
{
    std::wstring LayoutToHex(HKL layout)
    {
        wchar_t buffer[16];
        const DWORD layoutId = static_cast<DWORD>(reinterpret_cast<ULONG_PTR>(layout));
        swprintf_s(buffer, L"%08X", layoutId);
        return buffer;
    }

    HKL GetActiveLayout()
    {
        const HWND foregroundWindow = GetForegroundWindow();
        if (foregroundWindow != nullptr)
        {
            const DWORD threadId = GetWindowThreadProcessId(foregroundWindow, nullptr);
            if (threadId != 0)
                return GetKeyboardLayout(threadId);
        }

        return GetKeyboardLayout(0);
    }

    bool ApplyLayout(HKL layout)
    {
        if (layout == nullptr ||
            !SystemParametersInfo(SPI_SETDEFAULTINPUTLANG, 0, &layout,
                                  SPIF_SENDWININICHANGE))
        {
            return false;
        }

        // 广播采用超时机制，避免无响应窗口阻塞托盘线程。
        DWORD_PTR ignoredResult = 0;
        SendMessageTimeout(HWND_BROADCAST, WM_INPUTLANGCHANGEREQUEST,
                           INPUTLANGCHANGE_SYSCHARSET,
                           reinterpret_cast<LPARAM>(layout),
                           SMTO_ABORTIFHUNG, 2000, &ignoredResult);
        return true;
    }
}

// --- Layout name lookup ---

std::wstring ImeSwitcher::SavedLayoutName()
{
    if (s_savedLayoutHex.empty())
        return L"未知";

    if (s_savedLayoutHex == L"08040804")     return L"中文(简体) - 微软拼音";
    if (s_savedLayoutHex == L"00000409")     return L"English (US)";
    if (s_savedLayoutHex == L"00000804")     return L"中文(简体) - 美式键盘";
    if (s_savedLayoutHex == L"00000404")     return L"中文(繁体) - 注音";
    if (s_savedLayoutHex == L"00000411")     return L"Japanese - IME";
    if (s_savedLayoutHex == L"00000412")     return L"Korean - IME";

    return L"键盘布局 (" + s_savedLayoutHex + L")";
}

// --- Public API ---

bool ImeSwitcher::Toggle()
{
    // 以当前前台窗口布局为准，处理用户通过系统快捷键切换输入法的情况。
    std::wstring currentLayout = GetCurrentLayoutHex();
    bool currentlyEnglish = (currentLayout == ENGLISH_LAYOUT);

    // 将内部状态同步为当前实际状态。
    s_isDisabled = currentlyEnglish;

    if (currentlyEnglish)
    {
        // 当前为英文时，恢复此前保存的输入法。
        return !RestoreIme();
    }
    else
    {
        // 当前为非英文时，禁用输入法并切换到英文。
        return DisableIme();
    }
}

bool ImeSwitcher::DisableIme()
{
    if (s_isDisabled) return true;

    try
    {
        // 1. 保存前台窗口的完整 HKL，不能只保留低 16 位。
        HKL currentDefault = GetActiveLayout();

        // 2. 前台窗口不可用时，回退到系统默认布局。
        if (currentDefault == nullptr)
            SystemParametersInfo(SPI_GETDEFAULTINPUTLANG, 0, &currentDefault, 0);

        // If already on English, still mark as disabled
        if (LayoutToHex(currentDefault) == ENGLISH_LAYOUT)
        {
            if (s_savedLayoutHex.empty())
                s_savedLayoutHex = ENGLISH_LAYOUT;
            s_isDisabled = true;
            return true;
        }

        s_savedLayoutHex = LayoutToHex(currentDefault);

        // 3. 激活英文布局。
        HKL englishLayout = LoadKeyboardLayout(ENGLISH_LAYOUT,
            KLF_ACTIVATE | KLF_SUBSTITUTE_OK | KLF_SETFORPROCESS);
        if (englishLayout == nullptr)
            return false;

        if (!ApplyLayout(englishLayout))
            return false;

        s_isDisabled = true;
        return true;
    }
    catch (...)
    {
        return false;
    }
}

bool ImeSwitcher::RestoreIme()
{
    if (!s_isDisabled) return true;
    if (s_savedLayoutHex.empty()) return false;

    try
    {
        // 加载并恢复保存的完整布局；失败时保持禁用状态。
        HKL savedLayout = LoadKeyboardLayout(s_savedLayoutHex.c_str(),
            KLF_ACTIVATE | KLF_SUBSTITUTE_OK | KLF_SETFORPROCESS);
        if (!ApplyLayout(savedLayout))
            return false;

        s_isDisabled = false;
        return true;
    }
    catch (...)
    {
        return false;
    }
}

std::wstring ImeSwitcher::GetCurrentLayoutHex()
{
    return LayoutToHex(GetActiveLayout());
}
