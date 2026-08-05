#pragma once

// Prevent Windows min/max macros from conflicting with std::min/max
#define NOMINMAX

// Win32 core
#include <windows.h>
#include <windowsx.h>    // GET_X_LPARAM, etc.
#include <shellapi.h>    // Shell_NotifyIcon
#include <shlobj.h>      // SHGetFolderPath

// C++ standard library
#include <string>
#include <memory>

// GDI+ for programmatic icon drawing
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "shell32.lib")
