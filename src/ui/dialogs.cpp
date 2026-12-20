// File Explorer Pro - modal dialogs for the Win32 interface.

#include "dialogs.h"

#ifdef _WIN32

#include <utility>

namespace fep::ui {

namespace {

enum DialogKind { DialogPrompt, DialogInformation };

struct DialogState {
    DialogKind kind = DialogPrompt;
    HWND owner = nullptr;
    HWND hwnd = nullptr;
    HWND label = nullptr;
    HWND edit = nullptr;
    bool running = false;
    bool accepted = false;
    std::wstring* text = nullptr; // prompt only
};

DialogState g_dialog; // one modal dialog at a time (main thread only)

constexpr int kButtonOk = 1;
constexpr int kButtonCancel = 2;
constexpr int kDialogWidth = 460;
constexpr int kPromptHeight = 156;
constexpr int kInfoHeight = 420;

void end_dialog(bool accepted) {
    if (!g_dialog.running)
        return;
    g_dialog.accepted = accepted;
    if (accepted && g_dialog.kind == DialogPrompt && g_dialog.text != nullptr &&
        g_dialog.edit != nullptr) {
        const int length = GetWindowTextLengthW(g_dialog.edit);
        std::wstring value(static_cast<std::size_t>(length) + 1, L'\0');
        GetWindowTextW(g_dialog.edit, value.data(), length + 1);
        value.resize(length);
        *g_dialog.text = std::move(value);
    }
    g_dialog.running = false;
    if (g_dialog.hwnd != nullptr)
        PostMessageW(g_dialog.hwnd, WM_NULL, 0, 0); // wake the modal loop
}

LRESULT CALLBACK dialog_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
        case WM_COMMAND: {
            const int id = LOWORD(wparam);
            if (id == kButtonOk || id == IDOK) {
                end_dialog(true);
                return 0;
            }
            if (id == kButtonCancel || id == IDCANCEL) {
                end_dialog(false);
                return 0;
            }
            return 0;
        }
        case WM_CLOSE:
            end_dialog(false);
            return 0;
        case WM_GETMINMAXINFO: {
            auto* info = reinterpret_cast<MINMAXINFO*>(lparam);
            info->ptMinTrackSize.x = 340;
            info->ptMinTrackSize.y = 150;
            return 0;
        }
        default:
            return DefWindowProcW(hwnd, message, wparam, lparam);
    }
}

void layout_dialog(HWND hwnd) {
    RECT client = {};
    GetClientRect(hwnd, &client);
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    const bool multiline = g_dialog.kind == DialogInformation;

    HDWP deps = BeginDeferWindowPos(8);
    if (deps == nullptr)
        return;
    if (!multiline && g_dialog.label != nullptr) {
        deps = DeferWindowPos(deps, g_dialog.label, nullptr, 12, 14, width - 24, 18,
                              SWP_NOZORDER | SWP_NOACTIVATE);
    }
    const int edit_top = multiline ? 12 : 42;
    const int edit_height = multiline ? height - 12 - 46 : 26;
    deps = DeferWindowPos(deps, g_dialog.edit, nullptr, 12, edit_top, width - 24,
                          edit_height, SWP_NOZORDER | SWP_NOACTIVATE);
    const int button_y = multiline ? height - 36 : edit_top + edit_height + 14;
    deps = DeferWindowPos(deps, GetDlgItem(hwnd, kButtonOk), nullptr, width - 184,
                          button_y, 80, 26, SWP_NOZORDER | SWP_NOACTIVATE);
    if (!multiline) {
        deps = DeferWindowPos(deps, GetDlgItem(hwnd, kButtonCancel), nullptr,
                              width - 96, button_y, 80, 26,
                              SWP_NOZORDER | SWP_NOACTIVATE);
    }
    EndDeferWindowPos(deps);
}

void run_modal_loop() {
    g_dialog.running = true;
    if (g_dialog.owner != nullptr)
        EnableWindow(g_dialog.owner, FALSE);

    MSG message = {};
    while (g_dialog.running) {
        const BOOL result = GetMessageW(&message, nullptr, 0, 0);
        if (result == -1 || result == 0)
            break;
        // Enter validates, Escape cancels, wherever the focus is.
        if (message.message == WM_KEYDOWN &&
            (message.wParam == VK_RETURN || message.wParam == VK_ESCAPE)) {
            end_dialog(message.wParam == VK_RETURN);
            continue;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    if (g_dialog.owner != nullptr)
        EnableWindow(g_dialog.owner, TRUE);
    if (g_dialog.hwnd != nullptr) {
        DestroyWindow(g_dialog.hwnd);
        g_dialog.hwnd = nullptr;
    }
    g_dialog.label = nullptr;
    g_dialog.edit = nullptr;
}

void register_dialog_class(HINSTANCE instance) {
    static bool registered = false;
    if (registered)
        return;
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = dialog_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
    wc.lpszClassName = L"FepModalDialog";
    RegisterClassExW(&wc);
    registered = true;
}

HWND create_dialog_window(HINSTANCE instance, HWND owner, const wchar_t* title,
                          int height) {
    register_dialog_class(instance);
    RECT rect = {0, 0, kDialogWidth, height};
    AdjustWindowRect(&rect, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE);
    const int width = rect.right - rect.left;
    const int full_height = rect.bottom - rect.top;

    int x = CW_USEDEFAULT;
    int y = CW_USEDEFAULT;
    if (owner != nullptr) {
        RECT owner_rect = {};
        GetWindowRect(owner, &owner_rect);
        x = owner_rect.left +
            ((owner_rect.right - owner_rect.left) - width) / 2;
        y = owner_rect.top +
            ((owner_rect.bottom - owner_rect.top) - full_height) / 2;
    }
    return CreateWindowExW(WS_EX_DLGMODALFRAME, L"FepModalDialog", title,
                           WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, x, y,
                           width, full_height, owner, nullptr, instance, nullptr);
}

} // namespace

bool prompt_text(HWND owner, const wchar_t* title, const wchar_t* label,
                 std::wstring& text) {
    HINSTANCE instance = GetModuleHandleW(nullptr);
    g_dialog = DialogState{};
    g_dialog.kind = DialogPrompt;
    g_dialog.owner = owner;
    g_dialog.text = &text;

    g_dialog.hwnd =
        create_dialog_window(instance, owner, title, kPromptHeight);
    if (g_dialog.hwnd == nullptr)
        return false;

    g_dialog.label = CreateWindowExW(0, L"Static", label, WS_CHILD | WS_VISIBLE, 12, 14,
                                     kDialogWidth - 24, 18, g_dialog.hwnd, nullptr,
                                     instance, nullptr);
    g_dialog.edit = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"Edit", text.c_str(),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 12, 42,
        kDialogWidth - 24, 26, g_dialog.hwnd, nullptr, instance, nullptr);
    CreateWindowExW(0, L"Button", L"OK",
                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 0, 0, 80, 26,
                    g_dialog.hwnd, reinterpret_cast<HMENU>(kButtonOk), instance,
                    nullptr);
    CreateWindowExW(0, L"Button", L"Annuler",
                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, 0, 80, 26,
                    g_dialog.hwnd, reinterpret_cast<HMENU>(kButtonCancel), instance,
                    nullptr);

    layout_dialog(g_dialog.hwnd);
    ShowWindow(g_dialog.hwnd, SW_SHOW);
    SetFocus(g_dialog.edit);
    SendMessageW(g_dialog.edit, EM_SETSEL, 0, -1);

    run_modal_loop();
    return g_dialog.accepted;
}

void show_information_dialog(HWND owner, const wchar_t* title,
                             const std::wstring& body) {
    HINSTANCE instance = GetModuleHandleW(nullptr);
    g_dialog = DialogState{};
    g_dialog.kind = DialogInformation;
    g_dialog.owner = owner;

    g_dialog.hwnd =
        create_dialog_window(instance, owner, title, kInfoHeight);
    if (g_dialog.hwnd == nullptr)
        return;

    g_dialog.edit = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"Edit", body.c_str(),
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_READONLY | ES_MULTILINE |
            ES_AUTOVSCROLL | ES_WANTRETURN,
        12, 12, kDialogWidth - 24, kInfoHeight - 58, g_dialog.hwnd, nullptr, instance,
        nullptr);
    CreateWindowExW(0, L"Button", L"Fermer",
                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 0, 0, 80, 26,
                    g_dialog.hwnd, reinterpret_cast<HMENU>(kButtonOk), instance,
                    nullptr);

    layout_dialog(g_dialog.hwnd);
    ShowWindow(g_dialog.hwnd, SW_SHOW);
    SetFocus(g_dialog.edit);
    run_modal_loop();
}

} // namespace fep::ui

#endif // _WIN32
