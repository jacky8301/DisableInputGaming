#pragma once

#include <string>

/// Application settings — persisted to %LocalAppData%\DisableInputGaming\settings.ini
struct AppSettings
{
    bool ImeDisabled = false;
    bool AutoStart = false;
    std::wstring SavedLayoutHex;
};
