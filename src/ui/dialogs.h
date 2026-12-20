// File Explorer Pro - modal dialogs for the Win32 interface.

#pragma once

#ifdef _WIN32

#include "ui_common.h"

#include <string>

namespace fep::ui {

// Modal prompt with a single-line edit field. Returns true when validated
// (OK / Enter); text receives the edited value. Escape cancels.
bool prompt_text(HWND owner, const wchar_t* title, const wchar_t* label,
                 std::wstring& text);

// Modal read-only, scrollable information dialog (Fermer / Enter / Escape).
void show_information_dialog(HWND owner, const wchar_t* title,
                             const std::wstring& body);

} // namespace fep::ui

#endif // _WIN32
