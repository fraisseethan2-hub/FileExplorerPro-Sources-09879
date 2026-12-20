// File Explorer Pro - main window of the native Win32 interface.

#pragma once

#ifdef _WIN32

#include "content_pane.h"
#include "d2d_context.h"
#include "theme.h"
#include "ui_common.h"

#include "fileexplorerpro/database.h"
#include "fileexplorerpro/favorites.h"
#include "fileexplorerpro/operations.h"
#include "fileexplorerpro/preview.h"
#include "fileexplorerpro/settings.h"
#include "fileexplorerpro/storage.h"

#include <memory>
#include <string>
#include <vector>

namespace fep::ui {

// Application entry point (called from src/main.cpp).
int run_application(HINSTANCE instance, int show_command);

// Menu and context-menu command identifiers.
enum : UINT {
    IDM_FILE_OPEN = 1001,
    IDM_FILE_NEW_TAB,
    IDM_FILE_CLOSE_TAB,
    IDM_FILE_NEW_FOLDER,
    IDM_FILE_NEW_FILE,
    IDM_FILE_RENAME,
    IDM_FILE_DELETE,
    IDM_FILE_COPY,
    IDM_FILE_CUT,
    IDM_FILE_PASTE,
    IDM_FILE_PROPERTIES,
    IDM_FILE_ADD_FAVORITE,
    IDM_FILE_OPEN_FOLDER,
    IDM_FILE_QUIT,
    IDM_EDIT_SELECT_ALL,
    IDM_VIEW_DETAILS,
    IDM_VIEW_LIST,
    IDM_VIEW_SMALL_ICONS,
    IDM_VIEW_MEDIUM_ICONS,
    IDM_VIEW_LARGE_ICONS,
    IDM_VIEW_COMPACT,
    IDM_VIEW_GALLERY,
    IDM_VIEW_THEME_LIGHT,
    IDM_VIEW_THEME_DARK,
    IDM_VIEW_THEME_SYSTEM,
    IDM_VIEW_TOGGLE_FAVORITES,
    IDM_VIEW_TOGGLE_PREVIEW,
    IDM_VIEW_SHOW_HIDDEN,
    IDM_VIEW_CONFIRM_DELETE,
    IDM_VIEW_REFRESH,
    IDM_GO_BACK,
    IDM_GO_FORWARD,
    IDM_GO_UP,
    IDM_TOOLS_SEARCH,
    IDM_TOOLS_FAVORITES,
    IDM_TOOLS_STATISTICS,
    IDM_TOOLS_DUPLICATES,
    IDM_HELP_ABOUT,
    IDM_TAB_NEW,
    IDM_TAB_DUPLICATE,
    IDM_TAB_RENAME,
    IDM_TAB_CLOSE,
    IDM_FAV_OPEN,
    IDM_FAV_REMOVE,
};

// Shared layout constants (DIPs) used by main_window.cpp and
// main_window_render.cpp.
inline constexpr float kToolbarHeight = 44.0f;
inline constexpr float kTabsHeight = 32.0f;
inline constexpr float kStatusHeight = 26.0f;
inline constexpr float kFavoritesWidth = 210.0f;
inline constexpr float kPreviewWidth = 290.0f;
inline constexpr float kFavoritePanelHeader = 30.0f;
inline constexpr float kFavoriteRowHeight = 26.0f;
inline constexpr float kSearchBoxWidth = 200.0f;

inline std::wstring entry_type_label(const FileEntry& entry) {
    if (entry.is_directory)
        return L"Dossier";
    if (!entry.kind.empty())
        return to_wide(entry.kind);
    return L"Fichier";
}

class MainWindow {
public:
    MainWindow() = default;
    ~MainWindow();
    MainWindow(const MainWindow&) = delete;
    MainWindow& operator=(const MainWindow&) = delete;

    bool create(HINSTANCE instance, int show_command);
    void destroy();
    HWND hwnd() const { return hwnd_; }

    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT message, WPARAM wparam,
                                     LPARAM lparam);

private:
    enum class FocusRegion { Content, FavoritesPanel };
    enum ToolButton { ToolNone = -1, ToolBack = 0, ToolForward = 1, ToolUp = 2 };

    struct EditSubclass {
        MainWindow* owner = nullptr;
        WNDPROC old_proc = nullptr;
        bool is_address = false;
    };

    struct FavRow {
        D2D1_RECT_F box;
        bool is_drive = false;
        int index = -1; // drive index or favorite index
    };

    LRESULT handle_message(UINT message, WPARAM wparam, LPARAM lparam);

    // Setup
    bool register_window_class(HINSTANCE instance);
    HMENU build_menu() const;
    void create_edit_controls();
    void layout();

    // Message handlers
    void on_paint();
    void on_command(UINT id);
    void on_key_down(WPARAM key);
    void on_mouse_move(LPARAM lparam);
    void on_left_down(LPARAM lparam, bool double_click);
    void on_right_down(LPARAM lparam);
    void on_mouse_wheel(WPARAM wparam, LPARAM lparam);
    void on_size();
    void on_dpi_changed(WPARAM wparam, LPARAM lparam);
    void on_close();

    // Edit controls
    static LRESULT CALLBACK edit_wnd_proc(HWND hwnd, UINT message, WPARAM wparam,
                                          LPARAM lparam);
    void on_edit_enter(bool is_address);
    void on_edit_escape(bool is_address);

    // Navigation and tabs
    void navigate_to(const Path& path, bool add_history = true);
    void go_back();
    void go_forward();
    void go_up();
    void refresh_view();
    void new_tab();
    void close_current_tab();
    void activate_tab(std::size_t index);
    void duplicate_tab(std::size_t index);
    void rename_tab(std::size_t index);
    void cycle_tab(int direction);
    void on_tab_changed();
    void switch_to_directory_view();
    void sync_address_bar();

    // File operations
    void open_path(const Path& path);
    void new_folder();
    void new_file();
    void rename_selected();
    void delete_selected();
    void copy_selection(bool cut);
    void paste_clipboard();
    void show_properties();
    void browse_folder();

    // Favorites
    void add_favorite_current();
    void remove_favorite_at(int index);
    void show_favorites_view();

    // Search / analysis views
    void run_search(const std::wstring& query);
    void show_statistics_view();
    void show_duplicates_view();

    // Settings and theme
    void set_view_mode(ViewMode mode);
    void set_theme(const std::string& name);
    void toggle_favorites_panel();
    void toggle_preview_panel();
    void toggle_show_hidden();
    void toggle_confirm_delete();
    void save_settings();
    void update_menu_state();
    void apply_title_bar_theme();

    // Content callbacks
    void on_selection_changed();
    void update_preview();

    // Context menus
    void show_content_menu(const POINT& screen_pos);
    void show_tab_menu(int tab_index, const POINT& screen_pos);
    void show_favorites_menu(int fav_index, const POINT& screen_pos);

    // Rendering
    void render_toolbar(ID2D1RenderTarget* rt);
    void render_tabs(ID2D1RenderTarget* rt);
    void render_favorites_panel(ID2D1RenderTarget* rt);
    void render_preview_panel(ID2D1RenderTarget* rt);
    void render_status_bar(ID2D1RenderTarget* rt);

    // Hit testing (DIPs, window-relative)
    ToolButton toolbar_button_at(float x, float y) const;
    int tab_at(float x, float y, bool* close_box) const;
    bool plus_button_at(float x, float y) const;
    int favorites_row_at(float x, float y) const; // index into fav_rows_
    D2D1_RECT_F tab_rect(int index) const;
    D2D1_RECT_F tab_close_rect(int index) const;
    D2D1_RECT_F plus_rect() const;

    // Helpers
    void invalidate_all();
    void set_wait_cursor(bool wait);
    float dip_to_px(float dip) const { return dip * static_cast<float>(dpi_) / 96.0f; }
    float px_to_dip(float px) const { return px * 96.0f / static_cast<float>(dpi_); }
    void on_favorites_panel_key(WPARAM key);
    void ensure_favorite_visible();

    HWND hwnd_ = nullptr;
    HINSTANCE hinstance_ = nullptr;
    HMENU menu_ = nullptr;
    bool ready_ = false;
    int dpi_ = 96;

    // Core services
    NavigationManager nav_;
    std::unique_ptr<Database> database_;
    std::unique_ptr<FavoriteManager> favorites_;
    std::unique_ptr<SettingsStore> settings_store_;
    Settings settings_;
    OperationManager operations_;

    // UI state
    D2DContext d2d_;
    Theme theme_;
    ContentPane content_;
    HWND address_edit_ = nullptr;
    HWND search_edit_ = nullptr;
    EditSubclass address_subclass_;
    EditSubclass search_subclass_;
    HBRUSH edit_background_brush_ = nullptr;

    // Layout (DIPs)
    D2D1_RECT_F toolbar_rect_ = {};
    D2D1_RECT_F tabs_rect_ = {};
    D2D1_RECT_F favorites_rect_ = {};
    D2D1_RECT_F preview_rect_ = {};
    D2D1_RECT_F content_rect_ = {};
    D2D1_RECT_F status_rect_ = {};

    bool favorites_visible_ = true;
    bool preview_visible_ = true;
    FocusRegion focus_region_ = FocusRegion::Content;
    std::wstring status_left_;

    // Hover / capture state
    ToolButton hover_toolbar_ = ToolNone;
    int hover_tab_ = -1;
    bool hover_tab_close_ = false;
    bool hover_plus_ = false;
    int hover_fav_row_ = -1;
    bool tracking_mouse_ = false;

    // Favorites panel
    std::vector<DriveInfo> drives_;
    std::vector<FavRow> fav_rows_;
    int fav_selected_ = -1;
    float fav_scroll_ = 0.0f;
    int context_fav_index_ = -1;
    int context_tab_index_ = -1;

    // Preview pane
    bool preview_valid_ = false;
    FileEntry preview_entry_;
    PreviewData preview_data_;
    ID2D1Bitmap* preview_thumb_ = nullptr; // owned by D2DContext cache

    // Clipboard (internal path list)
    std::vector<Path> clipboard_paths_;
    bool clipboard_cut_ = false;

    std::wstring last_search_query_;
};

} // namespace fep::ui

#endif // _WIN32
