// File Explorer Pro - application entry point (native Win32, Unicode).
// The graphical application is only built with MSVC on Windows (see
// CMakeLists.txt, target FileExplorerPro); other platforms build the core
// diagnostic executable from src/cli_main.cpp instead.

#ifdef _WIN32

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include "ui/main_window.h"

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int show_command) {
    return fep::ui::run_application(instance, show_command);
}

#else

#include <iostream>

int main() {
    std::cerr << "FileExplorerPro: l'interface Win32 nécessite Windows. "
                 "Utilisez FileExplorerPro.Core pour le diagnostic du cœur.\n";
    return 1;
}

#endif // _WIN32
