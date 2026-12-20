// File Explorer Pro - main window of the native Win32 interface.
// Window logic: creation, messages, commands, navigation, file operations.
// Rendering lives in main_window_render.cpp.

#include "main_window.h"

#ifdef _WIN32

#include "dialogs.h"

#include "fileexplorerpro/duplicates.h"
#include "fileexplorerpro/search.h"
#include "fileexplorerpro/security.h"
#include "fileexplorerpro/statistics.h"

#include <windowsx.h>
#include <uxtheme.h>

#include <algorithm>
#include <filesystem>

namespace fep::ui {

int run_application(HINSTANCE instance, int show_command) {
    // Per-monitor DPI awareness: layout is computed in DIPs and child windows
    // are positioned in physical pixels through the dpi helpers.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    const HRESULT com_result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool com_initialized = SUCCEEDED(com_result);

    int exit_code = 1;
    {
        MainWindow window;
        if (!window.create(instance, show_command)) {
            show_error(nullptr,
                       L"Impossible d'initialiser l'interface graphique de File "
                       L"Explorer Pro.");
        } else {
            MSG message = {};
            while (GetMessageW(&message, nullptr, 0, 0) > 0) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
            exit_code = static_cast<int>(message.wParam);
        }
        window.destroy();
    }

    if (com_initialized)
        CoUninitialize();
    return exit_code;
}

MainWindow::~MainWindow() {
    if (edit_background_brush_ != nullptr)
        DeleteObject(edit_background_brush_);
}

// ---------------------------------------------------------------------------
// Window procedure
// ---------------------------------------------------------------------------

LRESULT CALLBACK MainWindow::wnd_proc(HWND hwnd, UINT message, WPARAM wparam,
                                      LPARAM lparam) {
    MainWindow* self = reinterpret_cast<MainWindow*>(
        GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        self = static_cast<MainWindow*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        if (self != nullptr)
            self->hwnd_ = hwnd;
        return TRUE;
    }
    if (self == nullptr)
        return DefWindowProcW(hwnd, message, wparam, lparam);
    return self->handle_message(message, wparam, lparam);
}

LRESULT MainWindow::handle_message(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
        case WM_CREATE:
            return 0;
        case WM_SIZE:
            if (ready_)
                on_size();
            return 0;
        case WM_DPICHANGED:
            if (ready_)
                on_dpi_changed(wparam, lparam);
            return 0;
        case WM_ERASEBKGND:
            return 1; // everything is painted by Direct2D
        case WM_PAINT:
            if (ready_) {
                on_paint();
            } else {
                PAINTSTRUCT ps = {};
                BeginPaint(hwnd_, &ps);
                EndPaint(hwnd_, &ps);
            }
            return 0;
        case WM_COMMAND:
            if (ready_ && lparam == 0)
                on_command(LOWORD(wparam)); // menu command
            return 0;
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wparam);
            SetTextColor(dc, to_color_ref(theme_.text));
            SetBkColor(dc, to_color_ref(theme_.surface));
            if (edit_background_brush_ == nullptr)
                edit_background_brush_ =
                    CreateSolidBrush(to_color_ref(theme_.surface));
            return reinterpret_cast<LRESULT>(edit_background_brush_);
        }
        case WM_KEYDOWN:
            if (ready_)
                on_key_down(wparam);
            return 0;
        case WM_MOUSEMOVE:
            if (ready_)
                on_mouse_move(lparam);
            return 0;
        case WM_MOUSELEAVE:
            hover_toolbar_ = ToolNone;
            hover_tab_ = -1;
            hover_tab_close_ = false;
            hover_plus_ = false;
            hover_fav_row_ = -1;
            tracking_mouse_ = false;
            invalidate_all();
            return 0;
        case WM_LBUTTONDOWN:
            if (ready_)
                on_left_down(lparam, false);
            return 0;
        case WM_LBUTTONDBLCLK:
            if (ready_)
                on_left_down(lparam, true);
            return 0;
        case WM_LBUTTONUP:
            if (ready_)
                content_.on_left_up();
            return 0;
        case WM_RBUTTONDOWN:
            if (ready_)
                on_right_down(lparam);
            return 0;
        case WM_MBUTTONDOWN: {
            if (!ready_)
                return 0;
            const float x = px_to_dip(static_cast<float>(GET_X_LPARAM(lparam)));
            const float y = px_to_dip(static_cast<float>(GET_Y_LPARAM(lparam)));
            bool close_box = false;
            const int tab = tab_at(x, y, &close_box);
            if (tab >= 0) {
                nav_.close_tab(static_cast<std::size_t>(tab));
                on_tab_changed();
            }
            return 0;
        }
        case WM_MOUSEWHEEL:
            if (ready_)
                on_mouse_wheel(wparam, lparam);
            return 0;
        case WM_SETTINGCHANGE:
            if (ready_ && settings_.theme == "system")
                set_theme("system");
            return 0;
        case WM_CLOSE:
            on_close();
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd_, message, wparam, lparam);
    }
}

// ---------------------------------------------------------------------------
// Creation
// ---------------------------------------------------------------------------

bool MainWindow::register_window_class(HINSTANCE instance) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = &MainWindow::wnd_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"FileExplorerProWindow";
    if (RegisterClassExW(&wc) == 0) {
        log_win32(L"RegisterClassExW", GetLastError());
        return false;
    }
    return true;
}

HMENU MainWindow::build_menu() const {
    HMENU bar = CreateMenu();

    HMENU file = CreatePopupMenu();
    AppendMenuW(file, MF_STRING, IDM_FILE_NEW_TAB, L"Nouvel onglet\tCtrl+T");
    AppendMenuW(file, MF_STRING, IDM_FILE_CLOSE_TAB, L"Fermer l'onglet\tCtrl+W");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, IDM_FILE_NEW_FOLDER,
                L"Nouveau dossier\tCtrl+Maj+N");
    AppendMenuW(file, MF_STRING, IDM_FILE_NEW_FILE, L"Nouveau fichier");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, IDM_FILE_OPEN, L"Ouvrir\tEntrée");
    AppendMenuW(file, MF_STRING, IDM_FILE_RENAME, L"Renommer\tF2");
    AppendMenuW(file, MF_STRING, IDM_FILE_DELETE, L"Supprimer\tSuppr");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, IDM_FILE_COPY, L"Copier\tCtrl+C");
    AppendMenuW(file, MF_STRING, IDM_FILE_CUT, L"Couper\tCtrl+X");
    AppendMenuW(file, MF_STRING, IDM_FILE_PASTE, L"Coller\tCtrl+V");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, IDM_FILE_PROPERTIES, L"Propriétés\tAlt+Entrée");
    AppendMenuW(file, MF_STRING, IDM_FILE_ADD_FAVORITE,
                L"Ajouter aux favoris\tCtrl+D");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, IDM_FILE_OPEN_FOLDER,
                L"Ouvrir un dossier...\tCtrl+O");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, IDM_FILE_QUIT, L"Quitter\tAlt+F4");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(file), L"&Fichier");

    HMENU edit = CreatePopupMenu();
    AppendMenuW(edit, MF_STRING, IDM_EDIT_SELECT_ALL, L"Tout sélectionner\tCtrl+A");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(edit), L"&Édition");

    HMENU view = CreatePopupMenu();
    AppendMenuW(view, MF_STRING, IDM_VIEW_DETAILS, L"Détails");
    AppendMenuW(view, MF_STRING, IDM_VIEW_LIST, L"Liste");
    AppendMenuW(view, MF_STRING, IDM_VIEW_SMALL_ICONS, L"Petites icônes");
    AppendMenuW(view, MF_STRING, IDM_VIEW_MEDIUM_ICONS, L"Icônes moyennes");
    AppendMenuW(view, MF_STRING, IDM_VIEW_LARGE_ICONS, L"Grandes icônes");
    AppendMenuW(view, MF_STRING, IDM_VIEW_COMPACT, L"Compact");
    AppendMenuW(view, MF_STRING, IDM_VIEW_GALLERY, L"Galerie");
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    HMENU theme = CreatePopupMenu();
    AppendMenuW(theme, MF_STRING, IDM_VIEW_THEME_LIGHT, L"Clair");
    AppendMenuW(theme, MF_STRING, IDM_VIEW_THEME_DARK, L"Sombre");
    AppendMenuW(theme, MF_STRING, IDM_VIEW_THEME_SYSTEM, L"Système");
    AppendMenuW(view, MF_POPUP, reinterpret_cast<UINT_PTR>(theme), L"Thème");
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(view, MF_STRING, IDM_VIEW_TOGGLE_FAVORITES, L"Panneau des favoris");
    AppendMenuW(view, MF_STRING, IDM_VIEW_TOGGLE_PREVIEW, L"Volet d'aperçu");
    AppendMenuW(view, MF_STRING, IDM_VIEW_SHOW_HIDDEN, L"Fichiers cachés");
    AppendMenuW(view, MF_STRING, IDM_VIEW_CONFIRM_DELETE,
                L"Confirmer la suppression");
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(view, MF_STRING, IDM_VIEW_REFRESH, L"Actualiser\tF5");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(view), L"&Affichage");

    HMENU go = CreatePopupMenu();
    AppendMenuW(go, MF_STRING, IDM_GO_BACK, L"Précédent\tAlt+G");
    AppendMenuW(go, MF_STRING, IDM_GO_FORWARD, L"Suivant\tAlt+D");
    AppendMenuW(go, MF_STRING, IDM_GO_UP, L"Dossier parent\tAlt+Haut");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(go), L"&Aller");

    HMENU tools = CreatePopupMenu();
    AppendMenuW(tools, MF_STRING, IDM_TOOLS_SEARCH, L"Recherche\tCtrl+F");
    AppendMenuW(tools, MF_STRING, IDM_TOOLS_FAVORITES, L"Favoris");
    AppendMenuW(tools, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(tools, MF_STRING, IDM_TOOLS_STATISTICS, L"Tableau de bord");
    AppendMenuW(tools, MF_STRING, IDM_TOOLS_DUPLICATES, L"Doublons");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(tools), L"&Outils");

    HMENU help = CreatePopupMenu();
    AppendMenuW(help, MF_STRING, IDM_HELP_ABOUT, L"À propos");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(help), L"&Aide");

    return bar;
}

void MainWindow::create_edit_controls() {
    address_edit_ = CreateWindowExW(WS_EX_CLIENTEDGE, L"Edit", L"",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                        ES_AUTOHSCROLL,
                                    0, 0, 100, 26, hwnd_, nullptr, hinstance_,
                                    nullptr);
    search_edit_ = CreateWindowExW(WS_EX_CLIENTEDGE, L"Edit", L"",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                       ES_AUTOHSCROLL,
                                   0, 0, 100, 26, hwnd_, nullptr, hinstance_,
                                   nullptr);
    if (address_edit_ == nullptr || search_edit_ == nullptr) {
        log_win32(L"CreateWindowExW(Edit)", GetLastError());
        return;
    }
    SendMessageW(address_edit_, EM_SETCUEBANNER, TRUE,
                 reinterpret_cast<LPARAM>(L"Adresse du dossier"));
    SendMessageW(search_edit_, EM_SETCUEBANNER, TRUE,
                 reinterpret_cast<LPARAM>(L"Rechercher dans le dossier…"));

    address_subclass_.owner = this;
    address_subclass_.is_address = true;
    SetWindowLongPtrW(address_edit_, GWLP_USERDATA,
                      reinterpret_cast<LONG_PTR>(&address_subclass_));
    address_subclass_.old_proc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
        address_edit_, GWLP_WNDPROC,
        reinterpret_cast<LONG_PTR>(&MainWindow::edit_wnd_proc)));

    search_subclass_.owner = this;
    search_subclass_.is_address = false;
    SetWindowLongPtrW(search_edit_, GWLP_USERDATA,
                      reinterpret_cast<LONG_PTR>(&search_subclass_));
    search_subclass_.old_proc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
        search_edit_, GWLP_WNDPROC,
        reinterpret_cast<LONG_PTR>(&MainWindow::edit_wnd_proc)));
}

bool MainWindow::create(HINSTANCE instance, int show_command) {
    hinstance_ = instance;

    // Settings and per-user data.
    const Path data_directory = user_data_directory();
    settings_store_ =
        std::make_unique<SettingsStore>(data_directory / "settings.json");
    settings_ = settings_store_->load();
    theme_ = resolve_theme(settings_.theme);

    // Database + favorites (non-fatal if the database cannot be opened).
    database_ = std::make_unique<Database>(data_directory / "fileexplorerpro.db");
    std::string error;
    if (!database_->open(error) || !database_->initialize(error))
        log_line("Database init failed: " + error);
    favorites_ = std::make_unique<FavoriteManager>(*database_);
    if (!favorites_->reload(error))
        log_line("Favorites reload failed: " + error);

    // Tabs: restore the previous session when requested.
    if (settings_.restore_tabs && !settings_.open_tabs.empty()) {
        for (std::size_t i = 0; i < settings_.open_tabs.size(); ++i)
            nav_.add_tab(settings_.open_tabs[i], i == 0);
        if (nav_.count() > settings_.open_tabs.size())
            nav_.close_tab(0); // drop the automatic startup tab
        nav_.set_current_index(0);
    }

    drives_ = enumerate_drives();

    if (!register_window_class(instance))
        return false;

    hwnd_ = CreateWindowExW(0, L"FileExplorerProWindow", L"File Explorer Pro",
                            WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT,
                            CW_USEDEFAULT, 1280, 820, nullptr, nullptr, instance,
                            this);
    if (hwnd_ == nullptr) {
        log_win32(L"CreateWindowExW", GetLastError());
        return false;
    }

    dpi_ = GetDpiForWindow(hwnd_);
    if (dpi_ <= 0)
        dpi_ = 96;

    menu_ = build_menu();
    SetMenu(hwnd_, menu_);

    if (!d2d_.initialize()) {
        show_error(hwnd_, L"Initialisation Direct2D/DirectWrite impossible.");
        return false;
    }
    d2d_.set_theme(theme_);
    RECT client = {};
    GetClientRect(hwnd_, &client);
    if (!d2d_.create_render_target(
            hwnd_, D2D1::SizeU(static_cast<UINT32>(client.right),
                               static_cast<UINT32>(client.bottom)))) {
        show_error(hwnd_, L"Impossible de créer la cible de rendu Direct2D.");
        return false;
    }

    create_edit_controls();

    content_.bind(&d2d_, hwnd_);
    content_.set_callbacks(
        [this](const Path& path) { open_path(path); },
        [this]() { on_selection_changed(); },
        [this](const POINT& point) { show_content_menu(point); },
        [this](const std::wstring& text) { status_left_ = text; });

    apply_title_bar_theme();
    switch_to_directory_view();
    sync_address_bar();
    layout();
    update_menu_state();

    ready_ = true;
    ShowWindow(hwnd_, show_command);
    UpdateWindow(hwnd_);
    SetFocus(hwnd_);
    return true;
}

void MainWindow::destroy() {
    if (hwnd_ != nullptr) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

void MainWindow::layout() {
    if (hwnd_ == nullptr)
        return;
    RECT client = {};
    GetClientRect(hwnd_, &client);
    const float width = px_to_dip(static_cast<float>(client.right));
    const float height = px_to_dip(static_cast<float>(client.bottom));

    toolbar_rect_ = D2D1::RectF(0, 0, width, kToolbarHeight);
    tabs_rect_ =
        D2D1::RectF(0, kToolbarHeight, width, kToolbarHeight + kTabsHeight);
    status_rect_ = D2D1::RectF(0, height - kStatusHeight, width, height);
    const float middle_top = kToolbarHeight + kTabsHeight;
    const float middle_bottom = height - kStatusHeight;

    const float favorites_width = favorites_visible_ ? kFavoritesWidth : 0.0f;
    const float preview_width = preview_visible_ ? kPreviewWidth : 0.0f;
    favorites_rect_ = D2D1::RectF(0, middle_top, favorites_width, middle_bottom);
    preview_rect_ =
        D2D1::RectF(width - preview_width, middle_top, width, middle_bottom);
    content_rect_ = D2D1::RectF(favorites_width, middle_top, width - preview_width,
                                middle_bottom);
    content_.set_rect(content_rect_);

    // Child edit controls live in physical pixels.
    const float search_x = width - 8.0f - kSearchBoxWidth;
    const float address_width = search_x - 104.0f - 8.0f;
    if (address_edit_ != nullptr) {
        const int x = static_cast<int>(dip_to_px(104.0f));
        const int y = static_cast<int>(dip_to_px(8.0f));
        const int w = static_cast<int>(
            dip_to_px(address_width > 60.0f ? address_width : 60.0f));
        const int h = static_cast<int>(dip_to_px(26.0f));
        MoveWindow(address_edit_, x, y, w > 0 ? w : 60, h > 0 ? h : 26, TRUE);
    }
    if (search_edit_ != nullptr) {
        const int x = static_cast<int>(dip_to_px(search_x));
        const int y = static_cast<int>(dip_to_px(8.0f));
        const int w = static_cast<int>(dip_to_px(kSearchBoxWidth));
        const int h = static_cast<int>(dip_to_px(26.0f));
        MoveWindow(search_edit_, x, y, w > 0 ? w : 100, h > 0 ? h : 26, TRUE);
    }
}

// ---------------------------------------------------------------------------
// Paint / sizing
// ---------------------------------------------------------------------------

void MainWindow::on_size() {
    RECT client = {};
    GetClientRect(hwnd_, &client);
    if (d2d_.has_render_target()) {
        d2d_.resize(D2D1::SizeU(static_cast<UINT32>(client.right),
                                static_cast<UINT32>(client.bottom)));
    }
    layout();
    invalidate_all();
}

void MainWindow::on_dpi_changed(WPARAM wparam, LPARAM lparam) {
    dpi_ = HIWORD(wparam);
    if (dpi_ <= 0)
        dpi_ = 96;
    const RECT* suggested = reinterpret_cast<const RECT*>(lparam);
    SetWindowPos(hwnd_, nullptr, suggested->left, suggested->top,
                 suggested->right - suggested->left,
                 suggested->bottom - suggested->top,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    RECT client = {};
    GetClientRect(hwnd_, &client);
    d2d_.discard_render_target();
    d2d_.create_render_target(
        hwnd_, D2D1::SizeU(static_cast<UINT32>(client.right),
                           static_cast<UINT32>(client.bottom)));
    layout();
    invalidate_all();
}

void MainWindow::on_paint() {
    PAINTSTRUCT ps = {};
    BeginPaint(hwnd_, &ps);

    RECT client = {};
    GetClientRect(hwnd_, &client);
    if (!d2d_.has_render_target()) {
        d2d_.create_render_target(
            hwnd_, D2D1::SizeU(static_cast<UINT32>(client.right),
                               static_cast<UINT32>(client.bottom)));
    }
    d2d_.begin_draw();
    ID2D1RenderTarget* rt = d2d_.target();
    if (rt != nullptr) {
        const float width = px_to_dip(static_cast<float>(client.right));
        const float height = px_to_dip(static_cast<float>(client.bottom));
        rt->FillRectangle(D2D1::RectF(0, 0, width, height),
                          d2d_.brush(d2d_.theme().background));
        render_toolbar(rt);
        render_tabs(rt);
        if (favorites_visible_)
            render_favorites_panel(rt);
        if (preview_visible_)
            render_preview_panel(rt);
        content_.render(rt);
        render_status_bar(rt);
    }
    if (!d2d_.end_draw()) {
        // Device lost: recreate on the next paint.
        RECT fresh = {};
        GetClientRect(hwnd_, &fresh);
        d2d_.create_render_target(
            hwnd_, D2D1::SizeU(static_cast<UINT32>(fresh.right),
                               static_cast<UINT32>(fresh.bottom)));
    }
    EndPaint(hwnd_, &ps);
}

void MainWindow::invalidate_all() {
    if (hwnd_ != nullptr)
        InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::set_wait_cursor(bool wait) {
    SetCursor(wait ? LoadCursorW(nullptr, IDC_WAIT)
                   : LoadCursorW(nullptr, IDC_ARROW));
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

void MainWindow::on_command(UINT id) {
    switch (id) {
        case IDM_FILE_OPEN:
            if (const FileEntry* entry = content_.focused_entry())
                open_path(entry->path);
            break;
        case IDM_FILE_NEW_TAB: new_tab(); break;
        case IDM_FILE_CLOSE_TAB: close_current_tab(); break;
        case IDM_FILE_NEW_FOLDER: new_folder(); break;
        case IDM_FILE_NEW_FILE: new_file(); break;
        case IDM_FILE_RENAME: rename_selected(); break;
        case IDM_FILE_DELETE: delete_selected(); break;
        case IDM_FILE_COPY: copy_selection(false); break;
        case IDM_FILE_CUT: copy_selection(true); break;
        case IDM_FILE_PASTE: paste_clipboard(); break;
        case IDM_FILE_PROPERTIES: show_properties(); break;
        case IDM_FILE_ADD_FAVORITE: add_favorite_current(); break;
        case IDM_FILE_OPEN_FOLDER: browse_folder(); break;
        case IDM_FILE_QUIT: on_close(); break;
        case IDM_EDIT_SELECT_ALL:
            focus_region_ = FocusRegion::Content;
            content_.select_all();
            break;
        case IDM_VIEW_DETAILS: set_view_mode(ViewMode::Details); break;
        case IDM_VIEW_LIST: set_view_mode(ViewMode::List); break;
        case IDM_VIEW_SMALL_ICONS: set_view_mode(ViewMode::SmallIcons); break;
        case IDM_VIEW_MEDIUM_ICONS: set_view_mode(ViewMode::MediumIcons); break;
        case IDM_VIEW_LARGE_ICONS: set_view_mode(ViewMode::LargeIcons); break;
        case IDM_VIEW_COMPACT: set_view_mode(ViewMode::Compact); break;
        case IDM_VIEW_GALLERY: set_view_mode(ViewMode::Gallery); break;
        case IDM_VIEW_THEME_LIGHT: set_theme("light"); break;
        case IDM_VIEW_THEME_DARK: set_theme("dark"); break;
        case IDM_VIEW_THEME_SYSTEM: set_theme("system"); break;
        case IDM_VIEW_TOGGLE_FAVORITES: toggle_favorites_panel(); break;
        case IDM_VIEW_TOGGLE_PREVIEW: toggle_preview_panel(); break;
        case IDM_VIEW_SHOW_HIDDEN: toggle_show_hidden(); break;
        case IDM_VIEW_CONFIRM_DELETE: toggle_confirm_delete(); break;
        case IDM_VIEW_REFRESH: refresh_view(); break;
        case IDM_GO_BACK: go_back(); break;
        case IDM_GO_FORWARD: go_forward(); break;
        case IDM_GO_UP: go_up(); break;
        case IDM_TOOLS_SEARCH:
            if (search_edit_ != nullptr) {
                SetFocus(search_edit_);
                SendMessageW(search_edit_, EM_SETSEL, 0, -1);
            }
            break;
        case IDM_TOOLS_FAVORITES: show_favorites_view(); break;
        case IDM_TOOLS_STATISTICS: show_statistics_view(); break;
        case IDM_TOOLS_DUPLICATES: show_duplicates_view(); break;
        case IDM_HELP_ABOUT:
            show_information_dialog(
                hwnd_, L"À propos",
                L"File Explorer Pro 1.0.0\r\n\r\n"
                L"Explorateur de fichiers natif Windows (C++20, Win32, "
                L"Direct2D/DirectWrite).\r\n\r\n"
                L"Onglets, favoris, recherche, tableau de bord, détection de "
                L"doublons, thèmes clair et sombre.");
            break;
        case IDM_TAB_NEW: new_tab(); break;
        case IDM_TAB_DUPLICATE:
            if (context_tab_index_ >= 0)
                duplicate_tab(static_cast<std::size_t>(context_tab_index_));
            break;
        case IDM_TAB_RENAME:
            if (context_tab_index_ >= 0)
                rename_tab(static_cast<std::size_t>(context_tab_index_));
            break;
        case IDM_TAB_CLOSE:
            if (context_tab_index_ >= 0) {
                nav_.close_tab(static_cast<std::size_t>(context_tab_index_));
                on_tab_changed();
            }
            break;
        case IDM_FAV_OPEN:
            if (context_fav_index_ >= 0 &&
                static_cast<std::size_t>(context_fav_index_) <
                    favorites_->items().size()) {
                navigate_to(utf8_to_path(
                    favorites_->items()[static_cast<std::size_t>(context_fav_index_)]
                        .path));
            }
            break;
        case IDM_FAV_REMOVE:
            if (context_fav_index_ >= 0)
                remove_favorite_at(context_fav_index_);
            break;
        default:
            break;
    }
}

void MainWindow::update_menu_state() {
    if (menu_ == nullptr)
        return;
    const auto enable = [this](UINT id, bool enabled) {
        EnableMenuItem(menu_, id, enabled ? MF_ENABLED : MF_GRAYED);
    };
    const auto check = [this](UINT id, bool checked) {
        CheckMenuItem(menu_, id, checked ? MF_CHECKED : MF_UNCHECKED);
    };

    enable(IDM_GO_BACK, nav_.can_go_back());
    enable(IDM_GO_FORWARD, nav_.can_go_forward());
    enable(IDM_FILE_CLOSE_TAB, nav_.count() > 1);

    const bool has_selection = content_.has_selection();
    enable(IDM_FILE_COPY, has_selection);
    enable(IDM_FILE_CUT, has_selection);
    enable(IDM_FILE_DELETE, has_selection);
    enable(IDM_FILE_RENAME, has_selection);
    enable(IDM_FILE_PROPERTIES, has_selection);
    enable(IDM_FILE_OPEN, has_selection);
    enable(IDM_FILE_PASTE, !clipboard_paths_.empty());

    const ViewMode mode = nav_.view_mode();
    check(IDM_VIEW_DETAILS, mode == ViewMode::Details);
    check(IDM_VIEW_LIST, mode == ViewMode::List);
    check(IDM_VIEW_SMALL_ICONS, mode == ViewMode::SmallIcons);
    check(IDM_VIEW_MEDIUM_ICONS, mode == ViewMode::MediumIcons);
    check(IDM_VIEW_LARGE_ICONS, mode == ViewMode::LargeIcons);
    check(IDM_VIEW_COMPACT, mode == ViewMode::Compact);
    check(IDM_VIEW_GALLERY, mode == ViewMode::Gallery);

    check(IDM_VIEW_THEME_LIGHT, settings_.theme == "light");
    check(IDM_VIEW_THEME_DARK, settings_.theme == "dark" || settings_.theme.empty());
    check(IDM_VIEW_THEME_SYSTEM, settings_.theme == "system");

    check(IDM_VIEW_TOGGLE_FAVORITES, favorites_visible_);
    check(IDM_VIEW_TOGGLE_PREVIEW, preview_visible_);
    check(IDM_VIEW_SHOW_HIDDEN, settings_.show_hidden_files);
    check(IDM_VIEW_CONFIRM_DELETE, settings_.confirm_delete);
}

// ---------------------------------------------------------------------------
// Keyboard
// ---------------------------------------------------------------------------

void MainWindow::on_key_down(WPARAM key) {
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;

    if (alt) {
        if (key == VK_LEFT) {
            go_back();
            return;
        }
        if (key == VK_RIGHT) {
            go_forward();
            return;
        }
        if (key == VK_UP) {
            go_up();
            return;
        }
        if (key == VK_RETURN) {
            show_properties();
            return;
        }
    }
    if (ctrl && !alt) {
        switch (key) {
            case 'T': new_tab(); return;
            case 'W': close_current_tab(); return;
            case 'L':
                if (address_edit_ != nullptr) {
                    SetFocus(address_edit_);
                    SendMessageW(address_edit_, EM_SETSEL, 0, -1);
                }
                return;
            case 'F':
                if (search_edit_ != nullptr) {
                    SetFocus(search_edit_);
                    SendMessageW(search_edit_, EM_SETSEL, 0, -1);
                }
                return;
            case 'C': copy_selection(false); return;
            case 'X': copy_selection(true); return;
            case 'V': paste_clipboard(); return;
            case 'A':
                focus_region_ = FocusRegion::Content;
                content_.select_all();
                return;
            case 'D': add_favorite_current(); return;
            case 'O': browse_folder(); return;
            case VK_TAB: cycle_tab(shift ? -1 : 1); return;
            case 'N':
                if (shift) {
                    new_folder();
                    return;
                }
                break;
            default: break;
        }
    }
    if (key == VK_F5) {
        refresh_view();
        return;
    }
    if (key == VK_DELETE) {
        delete_selected();
        return;
    }
    if (key == VK_F2) {
        rename_selected();
        return;
    }

    if (focus_region_ == FocusRegion::Content) {
        content_.on_key(key, ctrl, shift);
    } else {
        on_favorites_panel_key(key);
    }
}

// ---------------------------------------------------------------------------
// Mouse
// ---------------------------------------------------------------------------

void MainWindow::on_mouse_move(LPARAM lparam) {
    const float x = px_to_dip(static_cast<float>(GET_X_LPARAM(lparam)));
    const float y = px_to_dip(static_cast<float>(GET_Y_LPARAM(lparam)));

    const ToolButton toolbar = toolbar_button_at(x, y);
    bool close_box = false;
    const int tab = tab_at(x, y, &close_box);
    const bool plus = plus_button_at(x, y);
    const int fav_row = favorites_visible_ ? favorites_row_at(x, y) : -1;

    // Always forward: ContentPane only acts while a scrollbar drag is active,
    // and pane-relative coordinates stay valid outside the pane.
    content_.on_mouse_move(x - content_rect_.left, y - content_rect_.top);

    if (toolbar != hover_toolbar_ || tab != hover_tab_ ||
        close_box != hover_tab_close_ || plus != hover_plus_ ||
        fav_row != hover_fav_row_) {
        hover_toolbar_ = toolbar;
        hover_tab_ = tab;
        hover_tab_close_ = close_box;
        hover_plus_ = plus;
        hover_fav_row_ = fav_row;
        invalidate_all();
    }

    if (!tracking_mouse_) {
        TRACKMOUSEEVENT track = {};
        track.cbSize = sizeof(track);
        track.dwFlags = TME_LEAVE;
        track.hwndTrack = hwnd_;
        TrackMouseEvent(&track);
        tracking_mouse_ = true;
    }
}

void MainWindow::on_left_down(LPARAM lparam, bool double_click) {
    const float x = px_to_dip(static_cast<float>(GET_X_LPARAM(lparam)));
    const float y = px_to_dip(static_cast<float>(GET_Y_LPARAM(lparam)));
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;

    if (const ToolButton button = toolbar_button_at(x, y); button != ToolNone) {
        if (button == ToolBack)
            go_back();
        else if (button == ToolForward)
            go_forward();
        else
            go_up();
        return;
    }

    bool close_box = false;
    const int tab = tab_at(x, y, &close_box);
    if (tab >= 0) {
        if (close_box) {
            nav_.close_tab(static_cast<std::size_t>(tab));
            on_tab_changed();
        } else if (!double_click) {
            activate_tab(static_cast<std::size_t>(tab));
        }
        return;
    }
    if (plus_button_at(x, y)) {
        new_tab();
        return;
    }

    if (favorites_visible_ && x >= favorites_rect_.left &&
        x <= favorites_rect_.right && y >= favorites_rect_.top &&
        y <= favorites_rect_.bottom) {
        focus_region_ = FocusRegion::FavoritesPanel;
        SetFocus(hwnd_);
        // Header "+" button: add the current folder to the favorites.
        const D2D1_RECT_F add_box =
            D2D1::RectF(favorites_rect_.right - 28, favorites_rect_.top + 5,
                        favorites_rect_.right - 8, favorites_rect_.top + 25);
        if (x >= add_box.left && x <= add_box.right && y >= add_box.top &&
            y <= add_box.bottom) {
            add_favorite_current();
            return;
        }
        const int row = favorites_row_at(x, y);
        if (row >= 0 && row < static_cast<int>(fav_rows_.size())) {
            const FavRow& fav_row = fav_rows_[static_cast<std::size_t>(row)];
            if (fav_row.is_drive) {
                if (double_click && fav_row.index >= 0 &&
                    static_cast<std::size_t>(fav_row.index) < drives_.size()) {
                    const DriveInfo& drive =
                        drives_[static_cast<std::size_t>(fav_row.index)];
                    navigate_to(utf8_to_path(drive.letter + ":\\"));
                }
            } else {
                fav_selected_ = fav_row.index;
                ensure_favorite_visible();
                if (double_click && fav_row.index >= 0 &&
                    static_cast<std::size_t>(fav_row.index) <
                        favorites_->items().size()) {
                    navigate_to(utf8_to_path(
                        favorites_->items()[static_cast<std::size_t>(fav_row.index)]
                            .path));
                }
                invalidate_all();
            }
        }
        return;
    }

    const bool in_content = x >= content_rect_.left && x <= content_rect_.right &&
                            y >= content_rect_.top && y <= content_rect_.bottom;
    if (in_content) {
        focus_region_ = FocusRegion::Content;
        SetFocus(hwnd_);
        content_.on_left_down(x - content_rect_.left, y - content_rect_.top, shift,
                              ctrl, double_click);
    }
}

void MainWindow::on_right_down(LPARAM lparam) {
    const float x = px_to_dip(static_cast<float>(GET_X_LPARAM(lparam)));
    const float y = px_to_dip(static_cast<float>(GET_Y_LPARAM(lparam)));
    POINT screen = {GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
    ClientToScreen(hwnd_, &screen);

    const bool in_content = x >= content_rect_.left && x <= content_rect_.right &&
                            y >= content_rect_.top && y <= content_rect_.bottom;
    if (in_content) {
        focus_region_ = FocusRegion::Content;
        content_.on_right_down(x - content_rect_.left, y - content_rect_.top);
        return;
    }
    if (favorites_visible_ && x >= favorites_rect_.left &&
        x <= favorites_rect_.right && y >= favorites_rect_.top &&
        y <= favorites_rect_.bottom) {
        const int row = favorites_row_at(x, y);
        if (row >= 0 && row < static_cast<int>(fav_rows_.size()) &&
            !fav_rows_[static_cast<std::size_t>(row)].is_drive) {
            show_favorites_menu(fav_rows_[static_cast<std::size_t>(row)].index,
                                screen);
        }
        return;
    }
    bool close_box = false;
    const int tab = tab_at(x, y, &close_box);
    if (tab >= 0)
        show_tab_menu(tab, screen);
}

void MainWindow::on_mouse_wheel(WPARAM wparam, LPARAM lparam) {
    const int delta = GET_WHEEL_DELTA_WPARAM(wparam);
    POINT point = {GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
    ScreenToClient(hwnd_, &point);
    const float x = px_to_dip(static_cast<float>(point.x));
    const float y = px_to_dip(static_cast<float>(point.y));

    if (favorites_visible_ && x >= favorites_rect_.left &&
        x <= favorites_rect_.right && y >= favorites_rect_.top &&
        y <= favorites_rect_.bottom) {
        const float viewport =
            favorites_rect_.bottom - favorites_rect_.top - kFavoritePanelHeader;
        float panel_content_height = 20.0f; // "Ce PC" label
        panel_content_height +=
            static_cast<float>(drives_.size()) * kFavoriteRowHeight;
        panel_content_height += 20.0f; // "Favoris" label
        panel_content_height +=
            static_cast<float>(favorites_->items().size()) * kFavoriteRowHeight;
        const float max_scroll = panel_content_height > viewport
                                     ? panel_content_height - viewport
                                     : 0.0f;
        fav_scroll_ -= delta / 120.0f * 3.0f * kFavoriteRowHeight;
        if (fav_scroll_ < 0.0f)
            fav_scroll_ = 0.0f;
        if (fav_scroll_ > max_scroll)
            fav_scroll_ = max_scroll;
        invalidate_all();
        return;
    }
    content_.on_wheel(static_cast<float>(delta));
}

void MainWindow::on_close() {
    save_settings();
    if (hwnd_ != nullptr)
        DestroyWindow(hwnd_);
}

// ---------------------------------------------------------------------------
// Edit controls
// ---------------------------------------------------------------------------

LRESULT CALLBACK MainWindow::edit_wnd_proc(HWND hwnd, UINT message, WPARAM wparam,
                                           LPARAM lparam) {
    auto* data =
        reinterpret_cast<EditSubclass*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (data != nullptr && data->owner != nullptr) {
        if (message == WM_KEYDOWN) {
            if (wparam == VK_RETURN) {
                data->owner->on_edit_enter(data->is_address);
                return 0;
            }
            if (wparam == VK_ESCAPE) {
                data->owner->on_edit_escape(data->is_address);
                return 0;
            }
        }
        if (message == WM_NCDESTROY) {
            SetWindowLongPtrW(hwnd, GWLP_WNDPROC,
                              reinterpret_cast<LONG_PTR>(data->old_proc));
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            data->old_proc = nullptr;
        }
    }
    const WNDPROC previous = data != nullptr ? data->old_proc : nullptr;
    if (previous != nullptr)
        return CallWindowProcW(previous, hwnd, message, wparam, lparam);
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

void MainWindow::on_edit_enter(bool is_address) {
    if (is_address) {
        wchar_t buffer[32768] = {};
        GetWindowTextW(address_edit_, buffer, 32768);
        const std::wstring text = buffer;
        if (text.empty()) {
            sync_address_bar();
            return;
        }
        const Path path = utf8_to_path(to_utf8(text));
        if (!fep::path_exists(path)) {
            show_error(hwnd_, L"Le chemin n'existe pas :\n" + path.wstring());
            sync_address_bar();
            return;
        }
        navigate_to(path);
    } else {
        wchar_t buffer[4096] = {};
        GetWindowTextW(search_edit_, buffer, 4096);
        const std::wstring query = buffer;
        if (!query.empty())
            run_search(query);
    }
    SetFocus(hwnd_);
}

void MainWindow::on_edit_escape(bool is_address) {
    if (is_address)
        sync_address_bar();
    else
        SetWindowTextW(search_edit_, L"");
    SetFocus(hwnd_);
}

// ---------------------------------------------------------------------------
// Navigation and tabs
// ---------------------------------------------------------------------------

void MainWindow::navigate_to(const Path& path, bool add_history) {
    std::error_code ec;
    if (!std::filesystem::is_directory(path, ec) || ec) {
        show_error(hwnd_, L"Le dossier n'existe pas :\n" + path.wstring());
        return;
    }
    if (!nav_.navigate(path, add_history))
        return;
    std::string db_error;
    database_->add_history("navigate", path, nav_.current().title, db_error);
    switch_to_directory_view();
    sync_address_bar();
    update_menu_state();
    invalidate_all();
}

void MainWindow::go_back() {
    if (nav_.back())
        on_tab_changed();
}

void MainWindow::go_forward() {
    if (nav_.forward())
        on_tab_changed();
}

void MainWindow::go_up() {
    const Path current = nav_.current().path;
    const Path parent = current.parent_path();
    if (parent.empty() || parent == current)
        return;
    navigate_to(parent);
}

void MainWindow::refresh_view() {
    switch (content_.kind()) {
        case ContentKind::Directory:
            switch_to_directory_view();
            break;
        case ContentKind::SearchResults:
            if (!last_search_query_.empty())
                run_search(last_search_query_);
            break;
        case ContentKind::Favorites:
            content_.show_favorites(favorites_->items());
            break;
        case ContentKind::Statistics:
            show_statistics_view();
            break;
        case ContentKind::Duplicates:
            show_duplicates_view();
            break;
    }
    update_menu_state();
    invalidate_all();
}

void MainWindow::new_tab() {
    nav_.add_tab(nav_.current().path, true);
    on_tab_changed();
}

void MainWindow::close_current_tab() {
    if (nav_.count() > 1) {
        nav_.close_tab(nav_.current_index());
        on_tab_changed();
    }
}

void MainWindow::activate_tab(std::size_t index) {
    if (index < nav_.count() && index != nav_.current_index()) {
        nav_.set_current_index(index);
        on_tab_changed();
    }
}

void MainWindow::duplicate_tab(std::size_t index) {
    const std::size_t created = nav_.duplicate_tab(index);
    if (created != static_cast<std::size_t>(-1)) {
        nav_.set_current_index(created);
        on_tab_changed();
    }
}

void MainWindow::rename_tab(std::size_t index) {
    if (index >= nav_.count())
        return;
    std::wstring title = to_wide(nav_.at(index).title);
    if (!prompt_text(hwnd_, L"Renommer l'onglet", L"Titre de l'onglet :", title))
        return;
    if (title.empty())
        return;
    nav_.rename_tab(index, to_utf8(title));
    invalidate_all();
}

void MainWindow::cycle_tab(int direction) {
    const std::size_t count = nav_.count();
    if (count <= 1)
        return;
    const std::size_t current = nav_.current_index();
    const std::size_t next =
        direction > 0 ? (current + 1) % count : (current + count - 1) % count;
    nav_.set_current_index(next);
    on_tab_changed();
}

void MainWindow::on_tab_changed() {
    switch_to_directory_view();
    sync_address_bar();
    update_menu_state();
    update_preview();
    invalidate_all();
}

void MainWindow::switch_to_directory_view() {
    const DirectoryListing listing =
        fep::list_directory(nav_.current().path, settings_.show_hidden_files);
    content_.show_directory(listing, nav_.view_mode());
}

void MainWindow::sync_address_bar() {
    if (address_edit_ != nullptr)
        SetWindowTextW(address_edit_, nav_.current().path.wstring().c_str());
}

// ---------------------------------------------------------------------------
// File operations
// ---------------------------------------------------------------------------

void MainWindow::open_path(const Path& path) {
    std::error_code ec;
    if (std::filesystem::is_directory(path, ec) && !ec) {
        navigate_to(path);
        return;
    }
    const Result result = fep::open_path(path);
    if (!result) {
        show_error(hwnd_, to_wide(result.error));
        return;
    }
    std::string db_error;
    database_->add_history("open", path, {}, db_error);
}

void MainWindow::new_folder() {
    std::wstring name = L"Nouveau dossier";
    if (!prompt_text(hwnd_, L"Nouveau dossier", L"Nom du dossier :", name) ||
        name.empty()) {
        return;
    }
    const Path target = nav_.current().path / utf8_to_path(to_utf8(name));
    std::string error;
    if (!fep::is_valid_path(target, error)) {
        show_error(hwnd_, to_wide(error));
        return;
    }
    const Result result = fep::create_directory(target);
    if (!result) {
        show_error(hwnd_, to_wide(result.error));
        return;
    }
    refresh_view();
}

void MainWindow::new_file() {
    std::wstring name = L"nouveau_fichier.txt";
    if (!prompt_text(hwnd_, L"Nouveau fichier", L"Nom du fichier :", name) ||
        name.empty()) {
        return;
    }
    const Path target = nav_.current().path / utf8_to_path(to_utf8(name));
    std::string error;
    if (!fep::is_valid_path(target, error)) {
        show_error(hwnd_, to_wide(error));
        return;
    }
    const Result result = fep::create_file(target);
    if (!result) {
        show_error(hwnd_, to_wide(result.error));
        return;
    }
    refresh_view();
}

void MainWindow::rename_selected() {
    const FileEntry* entry = content_.focused_entry();
    if (entry == nullptr)
        return;
    std::wstring name = to_wide(entry->name);
    if (!prompt_text(hwnd_, L"Renommer", L"Nouveau nom :", name) || name.empty() ||
        name == to_wide(entry->name)) {
        return;
    }
    const Path destination =
        entry->path.parent_path() / utf8_to_path(to_utf8(name));
    std::string error;
    if (!fep::is_valid_path(destination, error)) {
        show_error(hwnd_, to_wide(error));
        return;
    }
    const Result result = fep::rename_path(entry->path, destination);
    if (!result) {
        show_error(hwnd_, to_wide(result.error));
        return;
    }
    std::string db_error;
    database_->add_history("rename", destination, entry->name, db_error);
    refresh_view();
}

void MainWindow::delete_selected() {
    if (content_.kind() == ContentKind::Favorites) {
        const std::vector<std::int64_t> ids = content_.selected_favorite_ids();
        for (const std::int64_t id : ids) {
            std::string error;
            favorites_->remove(id, error);
        }
        content_.show_favorites(favorites_->items());
        invalidate_all();
        return;
    }
    const std::vector<Path> paths = content_.selected_paths();
    if (paths.empty())
        return;
    for (const Path& path : paths) {
        if (fep::is_protected_system_path(path)) {
            show_error(hwnd_, L"Suppression bloquée (chemin protégé) :\n" +
                                  path.wstring());
            return;
        }
    }
    if (settings_.confirm_delete &&
        !confirm(hwnd_, L"Supprimer " +
                            format_count(paths.size(), L"élément", L"éléments") +
                            L" ?")) {
        return;
    }
    const Result result = operations_.remove(paths, true);
    if (!result)
        show_error(hwnd_, to_wide(result.error));
    for (const Path& path : paths) {
        OperationRecord record;
        record.operation = "delete";
        record.source = fep::wide_to_utf8(path);
        record.status = result ? "ok" : "failed";
        record.error = result.error;
        std::string db_error;
        database_->add_operation(record, db_error);
    }
    refresh_view();
}

void MainWindow::copy_selection(bool cut) {
    const std::vector<Path> paths = content_.selected_paths();
    if (paths.empty())
        return;
    clipboard_paths_ = paths;
    clipboard_cut_ = cut;
    update_menu_state();
}

void MainWindow::paste_clipboard() {
    if (clipboard_paths_.empty())
        return;
    if (content_.kind() != ContentKind::Directory) {
        show_information(hwnd_,
                         L"Ouvrez un dossier pour y coller les éléments.");
        return;
    }
    const Path destination = nav_.current().path;
    const Result result =
        clipboard_cut_
            ? operations_.move(clipboard_paths_, destination,
                               ConflictPolicy::Rename)
            : operations_.copy(clipboard_paths_, destination,
                               ConflictPolicy::Rename);
    if (!result) {
        show_error(hwnd_, to_wide(result.error));
    } else {
        OperationRecord record;
        record.operation = clipboard_cut_ ? "move" : "copy";
        record.destination = fep::wide_to_utf8(destination);
        record.status = "ok";
        std::string db_error;
        database_->add_operation(record, db_error);
        if (clipboard_cut_)
            clipboard_paths_.clear();
        refresh_view();
    }
    update_menu_state();
}

void MainWindow::show_properties() {
    const FileEntry* entry = content_.focused_entry();
    if (entry == nullptr) {
        if (const FavoriteItem* favorite = content_.focused_favorite()) {
            preview_entry_ = fep::entry_from_path(utf8_to_path(favorite->path));
            entry = &preview_entry_;
        }
    }
    if (entry == nullptr)
        return;
    const FileEntry full = fep::entry_from_path(entry->path);
    const PreviewData preview = PreviewService{}.inspect(entry->path);

    std::wstring body;
    body += L"Nom : " + to_wide(full.name) + L"\r\n";
    body += L"Chemin : " + full.path.wstring() + L"\r\n";
    body += L"Type : " + entry_type_label(full) + L"\r\n";
    body += L"Taille : " +
            (full.is_directory ? L"—" : format_size(full.size)) + L"\r\n";
    body += L"Créé : " + format_date(full.created) + L"\r\n";
    body += L"Modifié : " + format_date(full.modified) + L"\r\n";
    body += L"Accédé : " + format_date(full.accessed) + L"\r\n";
    if (!preview.metadata.empty())
        body += L"\r\nMétadonnées :\r\n" + to_wide(preview.metadata);
    if (preview.is_text && !preview.text.empty()) {
        body += L"\r\n\r\nAperçu :\r\n" +
                to_wide(preview.text.substr(0, 2000));
    }
    if (!preview.error.empty())
        body += L"\r\n\r\n" + to_wide(preview.error);
    show_information_dialog(hwnd_, L"Propriétés", body);
}

void MainWindow::browse_folder() {
    // Raw COM pointers: avoids IID_PPV_ARGS / ComPtr address conversions.
    IFileDialog* raw_dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr,
                                CLSCTX_INPROC_SERVER, IID_IFileDialog,
                                reinterpret_cast<void**>(&raw_dialog)))) {
        return;
    }
    Microsoft::WRL::ComPtr<IFileDialog> dialog;
    dialog.Attach(raw_dialog);
    DWORD options = 0;
    if (SUCCEEDED(dialog->GetOptions(&options)))
        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM |
                           FOS_PATHMUSTEXIST);
    if (FAILED(dialog->Show(hwnd_)))
        return;
    IShellItem* raw_item = nullptr;
    if (FAILED(dialog->GetResult(&raw_item)))
        return;
    Microsoft::WRL::ComPtr<IShellItem> item;
    item.Attach(raw_item);
    PWSTR name = nullptr;
    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSTEMPATH, &name))) {
        navigate_to(Path(name));
        CoTaskMemFree(name);
    }
}

// ---------------------------------------------------------------------------
// Favorites
// ---------------------------------------------------------------------------

void MainWindow::add_favorite_current() {
    std::string error;
    if (!favorites_->add(nav_.current().path, "Autres", {}, error)) {
        show_error(hwnd_, to_wide(error));
        return;
    }
    if (content_.kind() == ContentKind::Favorites)
        content_.show_favorites(favorites_->items());
    invalidate_all();
}

void MainWindow::remove_favorite_at(int index) {
    if (index < 0 ||
        static_cast<std::size_t>(index) >= favorites_->items().size())
        return;
    std::string error;
    if (!favorites_->remove(
            favorites_->items()[static_cast<std::size_t>(index)].id, error)) {
        show_error(hwnd_, to_wide(error));
        return;
    }
    if (fav_selected_ == index)
        fav_selected_ = -1;
    if (content_.kind() == ContentKind::Favorites)
        content_.show_favorites(favorites_->items());
    invalidate_all();
}

void MainWindow::show_favorites_view() {
    content_.show_favorites(favorites_->items());
    update_menu_state();
    invalidate_all();
}

void MainWindow::on_favorites_panel_key(WPARAM key) {
    const std::size_t count = favorites_->items().size();
    if (count == 0)
        return;
    if (key == VK_UP || key == VK_DOWN) {
        if (fav_selected_ < 0)
            fav_selected_ = 0;
        else if (key == VK_UP && fav_selected_ > 0)
            --fav_selected_;
        else if (key == VK_DOWN &&
                 static_cast<std::size_t>(fav_selected_ + 1) < count)
            ++fav_selected_;
        ensure_favorite_visible();
        invalidate_all();
        return;
    }
    if (key == VK_RETURN && fav_selected_ >= 0) {
        navigate_to(utf8_to_path(
            favorites_->items()[static_cast<std::size_t>(fav_selected_)].path));
        return;
    }
    if (key == VK_DELETE && fav_selected_ >= 0)
        remove_favorite_at(fav_selected_);
}

void MainWindow::ensure_favorite_visible() {
    if (fav_selected_ < 0)
        return;
    const float viewport =
        favorites_rect_.bottom - favorites_rect_.top - kFavoritePanelHeader;
    const float list_top =
        20.0f +
        static_cast<float>(drives_.size()) * kFavoriteRowHeight + 20.0f;
    const float row_top = list_top + fav_selected_ * kFavoriteRowHeight;
    const float row_bottom = row_top + kFavoriteRowHeight;
    if (row_top < fav_scroll_)
        fav_scroll_ = row_top;
    else if (row_bottom > fav_scroll_ + viewport)
        fav_scroll_ = row_bottom - viewport;
    if (fav_scroll_ < 0.0f)
        fav_scroll_ = 0.0f;
}

// ---------------------------------------------------------------------------
// Search and analysis views
// ---------------------------------------------------------------------------

void MainWindow::run_search(const std::wstring& query) {
    last_search_query_ = query;
    if (query.empty())
        return;
    set_wait_cursor(true);
    SearchOptions options;
    options.root = nav_.current().path;
    options.query = to_utf8(query);
    options.recursive = true;
    std::string error;
    const std::vector<FileEntry> results =
        SearchEngine{}.search(options, {}, nullptr, &error);
    set_wait_cursor(false);
    std::string db_error;
    database_->add_search(options.query, options.root, db_error);
    if (!error.empty()) {
        show_error(hwnd_, to_wide(error));
        return;
    }
    content_.show_search_results(results);
    update_menu_state();
    invalidate_all();
}

void MainWindow::show_statistics_view() {
    set_wait_cursor(true);
    const StorageStats stats = StatisticsAnalyzer{}.analyze(nav_.current().path);
    set_wait_cursor(false);
    content_.show_statistics(stats, nav_.current().path);
    update_menu_state();
    invalidate_all();
}

void MainWindow::show_duplicates_view() {
    set_wait_cursor(true);
    std::string error;
    const std::vector<DuplicateGroup> groups =
        DuplicateFinder{}.find(nav_.current().path, {}, nullptr, &error);
    set_wait_cursor(false);
    if (!error.empty()) {
        show_error(hwnd_, to_wide(error));
        return;
    }
    content_.show_duplicates(groups);
    update_menu_state();
    invalidate_all();
}

// ---------------------------------------------------------------------------
// Settings and theme
// ---------------------------------------------------------------------------

void MainWindow::set_view_mode(ViewMode mode) {
    nav_.set_view_mode(mode);
    settings_.view_mode = mode;
    if (content_.kind() == ContentKind::Directory ||
        content_.kind() == ContentKind::SearchResults) {
        content_.set_view_mode(mode);
    }
    save_settings();
    update_menu_state();
    invalidate_all();
}

void MainWindow::set_theme(const std::string& name) {
    settings_.theme = name;
    theme_ = resolve_theme(name);
    d2d_.set_theme(theme_);
    if (edit_background_brush_ != nullptr) {
        DeleteObject(edit_background_brush_);
        edit_background_brush_ = nullptr;
    }
    apply_title_bar_theme();
    save_settings();
    update_menu_state();
    invalidate_all();
}

void MainWindow::apply_title_bar_theme() {
    SetWindowTheme(hwnd_, theme_.dark ? L"DarkMode_Explorer" : nullptr, nullptr);
}

void MainWindow::toggle_favorites_panel() {
    favorites_visible_ = !favorites_visible_;
    layout();
    update_menu_state();
    invalidate_all();
}

void MainWindow::toggle_preview_panel() {
    preview_visible_ = !preview_visible_;
    layout();
    update_menu_state();
    invalidate_all();
}

void MainWindow::toggle_show_hidden() {
    settings_.show_hidden_files = !settings_.show_hidden_files;
    save_settings();
    refresh_view();
    update_menu_state();
}

void MainWindow::toggle_confirm_delete() {
    settings_.confirm_delete = !settings_.confirm_delete;
    save_settings();
    update_menu_state();
}

void MainWindow::save_settings() {
    if (!settings_store_)
        return;
    settings_.open_tabs.clear();
    for (const Tab& tab : nav_.tabs())
        settings_.open_tabs.push_back(tab.path);
    settings_.view_mode = nav_.view_mode();
    const Result result = settings_store_->save(settings_);
    if (!result)
        log_line("Settings save failed: " + result.error);
}

// ---------------------------------------------------------------------------
// Content callbacks
// ---------------------------------------------------------------------------

void MainWindow::on_selection_changed() {
    update_preview();
    update_menu_state();
}

void MainWindow::update_preview() {
    preview_valid_ = false;
    preview_thumb_ = nullptr;
    if (const FileEntry* entry = content_.focused_entry();
        entry != nullptr && content_.selection_count() <= 1) {
        preview_entry_ = *entry;
        preview_data_ = PreviewService{}.inspect(entry->path);
        if (PreviewService::is_image_extension(entry->extension) &&
            preview_data_.error.empty()) {
            preview_thumb_ = d2d_.thumbnail(entry->path, 256);
        }
        preview_valid_ = true;
    } else if (const FavoriteItem* favorite = content_.focused_favorite();
               favorite != nullptr) {
        preview_entry_ = fep::entry_from_path(utf8_to_path(favorite->path));
        preview_data_ = PreviewService{}.inspect(preview_entry_.path);
        preview_valid_ = true;
    }
    invalidate_all();
}

// ---------------------------------------------------------------------------
// Context menus
// ---------------------------------------------------------------------------

void MainWindow::show_content_menu(const POINT& screen_pos) {
    HMENU menu = CreatePopupMenu();
    if (content_.kind() == ContentKind::Favorites) {
        AppendMenuW(menu, MF_STRING, IDM_FAV_OPEN, L"Ouvrir");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, IDM_FAV_REMOVE, L"Retirer des favoris");
    } else if (content_.kind() == ContentKind::Directory ||
               content_.kind() == ContentKind::SearchResults ||
               content_.kind() == ContentKind::Duplicates) {
        AppendMenuW(menu, MF_STRING, IDM_FILE_OPEN, L"Ouvrir");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, IDM_FILE_COPY, L"Copier\tCtrl+C");
        AppendMenuW(menu, MF_STRING, IDM_FILE_CUT, L"Couper\tCtrl+X");
        AppendMenuW(menu, MF_STRING, IDM_FILE_RENAME, L"Renommer\tF2");
        AppendMenuW(menu, MF_STRING, IDM_FILE_DELETE, L"Supprimer\tSuppr");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, IDM_FILE_PROPERTIES, L"Propriétés");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, IDM_FILE_NEW_FOLDER, L"Nouveau dossier");
        AppendMenuW(menu, MF_STRING, IDM_VIEW_REFRESH, L"Actualiser");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, IDM_FILE_ADD_FAVORITE,
                    L"Ajouter aux favoris");
    } else {
        AppendMenuW(menu, MF_STRING, IDM_VIEW_REFRESH, L"Actualiser");
    }
    const UINT command = TrackPopupMenuW(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                         screen_pos.x, screen_pos.y, 0, hwnd_,
                                         nullptr);
    DestroyMenu(menu);
    if (command != 0)
        on_command(command);
}

void MainWindow::show_tab_menu(int tab_index, const POINT& screen_pos) {
    context_tab_index_ = tab_index;
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IDM_TAB_NEW, L"Nouvel onglet");
    AppendMenuW(menu, MF_STRING, IDM_TAB_DUPLICATE, L"Dupliquer l'onglet");
    AppendMenuW(menu, MF_STRING, IDM_TAB_RENAME, L"Renommer l'onglet");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_TAB_CLOSE, L"Fermer l'onglet");
    const UINT command = TrackPopupMenuW(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                         screen_pos.x, screen_pos.y, 0, hwnd_,
                                         nullptr);
    DestroyMenu(menu);
    context_tab_index_ = -1;
    if (command != 0)
        on_command(command);
}

void MainWindow::show_favorites_menu(int fav_index, const POINT& screen_pos) {
    context_fav_index_ = fav_index;
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IDM_FAV_OPEN, L"Ouvrir");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_FAV_REMOVE, L"Retirer des favoris");
    const UINT command = TrackPopupMenuW(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                         screen_pos.x, screen_pos.y, 0, hwnd_,
                                         nullptr);
    DestroyMenu(menu);
    context_fav_index_ = -1;
    if (command != 0)
        on_command(command);
}

} // namespace fep::ui

#endif // _WIN32
