// File Explorer Pro - light/dark themes for the Win32 interface.

#include "theme.h"

#ifdef _WIN32

#include <fstream>
#include <map>

namespace fep::ui {

Theme dark_theme() {
    Theme theme;
    theme.dark = true;
    theme.background = D2D1::ColorF(0x1E1E1E);
    theme.surface = D2D1::ColorF(0x252526);
    theme.surface_alt = D2D1::ColorF(0x2D2D30);
    theme.text = D2D1::ColorF(0xD4D4D4);
    theme.text_muted = D2D1::ColorF(0x858585);
    theme.accent = D2D1::ColorF(0x0E639C);
    theme.accent_text = D2D1::ColorF(0xFFFFFF);
    theme.border = D2D1::ColorF(0x3C3C3C);
    theme.selection = D2D1::ColorF(0x094771);
    theme.selection_text = D2D1::ColorF(0xFFFFFF);
    theme.error = D2D1::ColorF(0xF14C4C);
    theme.success = D2D1::ColorF(0x89D185);
    return theme;
}

Theme light_theme() {
    Theme theme;
    theme.dark = false;
    theme.background = D2D1::ColorF(0xFFFFFF);
    theme.surface = D2D1::ColorF(0xF3F3F3);
    theme.surface_alt = D2D1::ColorF(0xEAEAEA);
    theme.text = D2D1::ColorF(0x1E1E1E);
    theme.text_muted = D2D1::ColorF(0x6E6E6E);
    theme.accent = D2D1::ColorF(0x0078D4);
    theme.accent_text = D2D1::ColorF(0xFFFFFF);
    theme.border = D2D1::ColorF(0xE0E0E0);
    theme.selection = D2D1::ColorF(0xCDE7F9);
    theme.selection_text = D2D1::ColorF(0x1E1E1E);
    theme.error = D2D1::ColorF(0xD13438);
    theme.success = D2D1::ColorF(0x107C10);
    return theme;
}

bool system_uses_dark_theme() {
    wchar_t value[8] = {};
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER,
                     L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, value, &size) == ERROR_SUCCESS) {
        return *reinterpret_cast<DWORD*>(value) == 0;
    }
    return true; // dark by default
}

Theme load_theme_file(const std::wstring& name, Theme base) {
    wchar_t module_path[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, module_path, MAX_PATH) == 0)
        return base;
    std::wstring directory = module_path;
    const std::size_t separator = directory.find_last_of(L"\\/");
    if (separator != std::wstring::npos)
        directory.erase(separator);
    const std::wstring file_path =
        directory + L"\\resources\\themes\\" + name + L".theme";

    std::ifstream input(file_path.c_str(), std::ios::binary);
    if (!input)
        return base;

    std::map<std::string, std::string> colors;
    std::string line;
    bool in_colors = false;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty() || line.front() == ';' || line.front() == '#')
            continue;
        if (line.front() == '[') {
            in_colors = (line == "[colors]");
            continue;
        }
        if (!in_colors)
            continue;
        const std::size_t equals = line.find('=');
        if (equals == std::string::npos)
            continue;
        std::string key = line.substr(0, equals);
        std::string value = line.substr(equals + 1);
        const auto trim = [](std::string& text) {
            const std::size_t first = text.find_first_not_of(" \t");
            const std::size_t last = text.find_last_not_of(" \t");
            text = (first == std::string::npos) ? std::string()
                                                : text.substr(first, last - first + 1);
        };
        trim(key);
        trim(value);
        colors[key] = value;
    }

    Theme theme = base;
    const auto apply = [&colors, &theme](const char* key, D2D1_COLOR_F Theme::*member) {
        const auto it = colors.find(key);
        if (it != colors.end())
            theme.*member = color_from_hex(it->second, theme.*member);
    };
    apply("background", &Theme::background);
    apply("surface", &Theme::surface);
    apply("text", &Theme::text);
    apply("text_muted", &Theme::text_muted);
    apply("accent", &Theme::accent);
    apply("accent_text", &Theme::accent_text);
    apply("border", &Theme::border);
    apply("selection", &Theme::selection);
    apply("error", &Theme::error);
    apply("success", &Theme::success);

    // Derived colors keep a coherent look whatever the file contains.
    theme.surface_alt = scale_color(theme.surface, theme.dark ? 1.12f : 0.96f);
    theme.selection_text = theme.text;
    return theme;
}

Theme resolve_theme(const std::string& name) {
    if (name == "light") {
        return load_theme_file(L"light", light_theme());
    }
    if (name == "system") {
        const bool dark = system_uses_dark_theme();
        return load_theme_file(dark ? L"dark" : L"light", dark ? dark_theme() : light_theme());
    }
    return load_theme_file(L"dark", dark_theme());
}

const wchar_t* theme_name(const Theme& theme) {
    return theme.dark ? L"Sombre" : L"Clair";
}

} // namespace fep::ui

#endif // _WIN32
