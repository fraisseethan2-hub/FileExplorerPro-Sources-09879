// File Explorer Pro - light/dark themes for the Win32 interface.

#pragma once

#ifdef _WIN32

#include "ui_common.h"

#include <string>

namespace fep::ui {

struct Theme {
    bool dark = true;
    D2D1_COLOR_F background{};
    D2D1_COLOR_F surface{};
    D2D1_COLOR_F surface_alt{};
    D2D1_COLOR_F text{};
    D2D1_COLOR_F text_muted{};
    D2D1_COLOR_F accent{};
    D2D1_COLOR_F accent_text{};
    D2D1_COLOR_F border{};
    D2D1_COLOR_F selection{};
    D2D1_COLOR_F selection_text{};
    D2D1_COLOR_F error{};
    D2D1_COLOR_F success{};
};

Theme dark_theme();
Theme light_theme();

// Reads HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize.
bool system_uses_dark_theme();

// "dark", "light" or "system" (settings value).
Theme resolve_theme(const std::string& name);

// Overrides base colors with values found in resources\\themes\\<name>.theme
// (INI file shipped with the application, next to the executable).
Theme load_theme_file(const std::wstring& name, Theme base);

const wchar_t* theme_name(const Theme& theme);

} // namespace fep::ui

#endif // _WIN32
