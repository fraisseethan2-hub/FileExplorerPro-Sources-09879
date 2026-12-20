// File Explorer Pro - shared helpers for the native Win32 interface.
// Everything in src/ui is confined to Windows; the core library stays portable.

#pragma once

#ifdef _WIN32

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <windows.h>

#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include "fileexplorerpro/types.h"
#include "fileexplorerpro/filesystem.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace fep::ui {

// ---------------------------------------------------------------------------
// UTF conversions (the core uses UTF-8 std::string; Win32 uses UTF-16)
// ---------------------------------------------------------------------------

std::wstring to_wide(std::string_view value);
std::string to_utf8(std::wstring_view value);

// ---------------------------------------------------------------------------
// Logging — appended to %LOCALAPPDATA%\FileExplorerPro\ui.log + debugger output
// ---------------------------------------------------------------------------

void log_line(const std::string& message);
void log_win32(const wchar_t* context, DWORD error);

// ---------------------------------------------------------------------------
// Message boxes
// ---------------------------------------------------------------------------

void show_error(HWND owner, const std::wstring& message,
                const wchar_t* title = L"File Explorer Pro");
void show_information(HWND owner, const std::wstring& message,
                      const wchar_t* title = L"File Explorer Pro");
bool confirm(HWND owner, const std::wstring& message);

// ---------------------------------------------------------------------------
// Formatting
// ---------------------------------------------------------------------------

std::wstring format_size(std::uintmax_t bytes);
std::wstring format_date(const Clock::time_point& tp);
std::wstring format_count(std::size_t count, const wchar_t* singular,
                          const wchar_t* plural);

// ---------------------------------------------------------------------------
// Colors
// ---------------------------------------------------------------------------

D2D1_COLOR_F color_from_hex(std::string_view hex, D2D1_COLOR_F fallback);
COLORREF to_color_ref(D2D1_COLOR_F color);
std::uint32_t pack_color(D2D1_COLOR_F color); // 0xAARRGGBB, for caches
D2D1_COLOR_F scale_color(D2D1_COLOR_F color, float factor); // >1 lightens, <1 darkens

} // namespace fep::ui

#endif // _WIN32
