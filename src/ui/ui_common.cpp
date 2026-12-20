// File Explorer Pro - shared helpers for the native Win32 interface.

#include "ui_common.h"

#ifdef _WIN32

#include "fileexplorerpro/security.h"

#include <chrono>
#include <ctime>
#include <fstream>
#include <sstream>

namespace fep::ui {

std::wstring to_wide(std::string_view value) {
    if (value.empty())
        return {};
    const int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                           value.data(), static_cast<int>(value.size()),
                                           nullptr, 0);
    if (needed <= 0) {
        // Fall back to the system code page rather than failing.
        const int fallback = MultiByteToWideChar(CP_ACP, 0, value.data(),
                                                 static_cast<int>(value.size()), nullptr, 0);
        if (fallback <= 0)
            return {};
        std::wstring result(static_cast<std::size_t>(fallback), L'\0');
        MultiByteToWideChar(CP_ACP, 0, value.data(), static_cast<int>(value.size()),
                            result.data(), fallback);
        return result;
    }
    std::wstring result(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                        static_cast<int>(value.size()), result.data(), needed);
    return result;
}

std::string to_utf8(std::wstring_view value) {
    if (value.empty())
        return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, value.data(),
                                           static_cast<int>(value.size()), nullptr, 0,
                                           nullptr, nullptr);
    if (needed <= 0)
        return {};
    std::string result(static_cast<std::size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                        result.data(), needed, nullptr, nullptr);
    return result;
}

void log_line(const std::string& message) {
    OutputDebugStringA(("[FileExplorerPro] " + message + "\n").c_str());
    std::error_code ec;
    const Path directory = user_data_directory();
    if (directory.empty() || ec)
        return;
    std::ofstream out(directory / "ui.log", std::ios::binary | std::ios::app);
    if (out) {
        out << message << '\n';
    }
}

void log_win32(const wchar_t* context, DWORD error) {
    wchar_t buffer[512] = {};
    const DWORD written = FormatMessageW(
        FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, error,
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), buffer, 512, nullptr);
    std::wstring message = context ? context : L"error";
    if (written > 0) {
        message += L" : ";
        message += buffer;
    } else {
        message += L" : code " + std::to_wstring(error);
    }
    log_line(to_utf8(message));
}

void show_error(HWND owner, const std::wstring& message, const wchar_t* title) {
    log_line(to_utf8(message));
    MessageBoxW(owner, message.c_str(), title, MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
}

void show_information(HWND owner, const std::wstring& message, const wchar_t* title) {
    MessageBoxW(owner, message.c_str(), title, MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
}

bool confirm(HWND owner, const std::wstring& message) {
    const int answer = MessageBoxW(owner, message.c_str(), L"File Explorer Pro",
                                   MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2 | MB_SETFOREGROUND);
    return answer == IDYES;
}

std::wstring format_size(std::uintmax_t bytes) {
    static const wchar_t* kUnits[] = {L"o", L"Kio", L"Mio", L"Gio", L"Tio"};
    if (bytes < 1024)
        return std::to_wstring(bytes) + L" o";
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    wchar_t buffer[64] = {};
    swprintf(buffer, 64, L"%.1f %s", value, kUnits[unit]);
    return buffer;
}

std::wstring format_date(const Clock::time_point& tp) {
    if (tp == Clock::time_point{})
        return L"—";
    const std::time_t raw = Clock::to_time_t(tp);
    std::tm broken_down{};
    if (localtime_s(&broken_down, &raw) != 0)
        return L"—";
    wchar_t buffer[32] = {};
    if (wcsftime(buffer, 32, L"%d/%m/%Y %H:%M", &broken_down) == 0)
        return L"—";
    return buffer;
}

std::wstring format_count(std::size_t count, const wchar_t* singular,
                          const wchar_t* plural) {
    return std::to_wstring(count) + L" " + (count > 1 ? plural : singular);
}

D2D1_COLOR_F color_from_hex(std::string_view hex, D2D1_COLOR_F fallback) {
    if (hex.size() != 7 || hex.front() != '#')
        return fallback;
    auto channel = [&hex](std::size_t offset) -> float {
        auto digit = [&hex](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return 0;
        };
        return static_cast<float>(digit(hex[offset]) * 16 + digit(hex[offset + 1])) / 255.0f;
    };
    D2D1_COLOR_F result = {};
    result.r = channel(1);
    result.g = channel(3);
    result.b = channel(5);
    result.a = 1.0f;
    return result;
}

COLORREF to_color_ref(D2D1_COLOR_F color) {
    const auto channel = [](float value) -> BYTE {
        const long v = static_cast<long>(value * 255.0f + 0.5f);
        return static_cast<BYTE>(v < 0 ? 0 : (v > 255 ? 255 : v));
    };
    return RGB(channel(color.r), channel(color.g), channel(color.b));
}

std::uint32_t pack_color(D2D1_COLOR_F color) {
    const auto channel = [](float value) -> std::uint32_t {
        const long v = static_cast<long>(value * 255.0f + 0.5f);
        return static_cast<std::uint32_t>(v < 0 ? 0 : (v > 255 ? 255 : v));
    };
    return (channel(color.a) << 24) | (channel(color.r) << 16) |
           (channel(color.g) << 8) | channel(color.b);
}

D2D1_COLOR_F scale_color(D2D1_COLOR_F color, float factor) {
    D2D1_COLOR_F result = color;
    result.r = result.r * factor > 1.0f ? 1.0f : result.r * factor;
    result.g = result.g * factor > 1.0f ? 1.0f : result.g * factor;
    result.b = result.b * factor > 1.0f ? 1.0f : result.b * factor;
    return result;
}

} // namespace fep::ui

#endif // _WIN32
