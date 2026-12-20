// File Explorer Pro - main content pane: directory listings, search results,
// favorites, statistics dashboard and duplicate groups.

#pragma once

#ifdef _WIN32

#include "d2d_context.h"
#include "ui_common.h"

#include "fileexplorerpro/duplicates.h"
#include "fileexplorerpro/favorites.h"
#include "fileexplorerpro/navigation.h"
#include "fileexplorerpro/statistics.h"

#include <functional>
#include <set>
#include <vector>

namespace fep::ui {

enum class ContentKind { Directory, SearchResults, Favorites, Statistics, Duplicates };

class ContentPane {
public:
    using OpenPathFn = std::function<void(const Path&)>;
    using ChangedFn = std::function<void()>;
    using ContextMenuFn = std::function<void(const POINT& screen_pos)>;
    using StatusFn = std::function<void(const std::wstring& left_text)>;

    void bind(D2DContext* d2d, HWND hwnd);
    void set_callbacks(OpenPathFn open, ChangedFn changed, ContextMenuFn menu,
                       StatusFn status);

    void set_rect(const D2D1_RECT_F& rect);
    const D2D1_RECT_F& rect() const { return rect_; }

    // -------------------------------------------------------------------------
    // Data
    // -------------------------------------------------------------------------

    void show_directory(const DirectoryListing& listing, ViewMode mode);
    void show_search_results(const std::vector<FileEntry>& results);
    void show_favorites(const std::vector<FavoriteItem>& items);
    void show_statistics(const StorageStats& stats, const Path& root);
    void show_duplicates(const std::vector<DuplicateGroup>& groups);
    void clear();

    ContentKind kind() const { return kind_; }
    ViewMode view_mode() const { return view_mode_; }
    void set_view_mode(ViewMode mode);

    // -------------------------------------------------------------------------
    // Selection
    // -------------------------------------------------------------------------

    bool has_selection() const { return !selected_.empty(); }
    std::size_t selection_count() const { return selected_.size(); }
    std::vector<Path> selected_paths() const;
    std::vector<std::int64_t> selected_favorite_ids() const;
    const FileEntry* focused_entry() const;
    const FavoriteItem* focused_favorite() const;
    void select_all();
    void refresh_status();

    // -------------------------------------------------------------------------
    // Input (coordinates in DIPs, relative to the pane)
    // -------------------------------------------------------------------------

    void on_left_down(float x, float y, bool shift, bool ctrl, bool double_click);
    void on_right_down(float x, float y);
    void on_mouse_move(float x, float y);
    void on_left_up();
    void on_wheel(float delta);
    bool on_key(WPARAM key, bool ctrl, bool shift);

    void render(ID2D1RenderTarget* rt);
    void invalidate();

private:
    enum class SortKey { Name, Size, Type, Modified };

    struct DupFileRef {
        std::size_t group = 0;
        std::size_t file = 0;
    };

    // Geometry helpers (all in DIPs, pane-relative).
    bool is_grid_mode() const;
    float row_height() const;
    float header_height() const;
    float tile_width() const;
    float tile_height() const;
    float icon_size() const;
    int grid_columns() const;
    float viewport_height() const;
    float content_height() const;
    float max_scroll() const;
    void clamp_scroll();
    void ensure_focus_visible();

    int row_count() const; // selectable rows for the current kind
    int hit_test(float x, float y) const; // index or -1; -2 = details header
    int header_column_at(float x) const; // 0..3 or -1
    void scrollbar_geometry(D2D1_RECT_F& track, D2D1_RECT_F& thumb) const;

    void sort_entries();
    void set_focus(std::size_t index, bool extend, bool ctrl);
    void activate_index(int index);
    void notify_changed();

    // Rendering
    void render_entries(ID2D1RenderTarget* rt);
    void render_favorites(ID2D1RenderTarget* rt);
    void render_statistics(ID2D1RenderTarget* rt);
    void render_duplicates(ID2D1RenderTarget* rt);
    void render_scrollbar(ID2D1RenderTarget* rt);

    D2DContext* d2d_ = nullptr;
    HWND hwnd_ = nullptr;
    OpenPathFn on_open_path_;
    ChangedFn on_changed_;
    ContextMenuFn on_context_menu_;
    StatusFn on_status_;

    ContentKind kind_ = ContentKind::Directory;
    ViewMode view_mode_ = ViewMode::Details;

    std::vector<FileEntry> entries_;
    std::vector<FavoriteItem> favorites_;
    StorageStats stats_;
    bool has_stats_ = false;
    Path stats_root_;
    std::vector<DuplicateGroup> groups_;
    std::vector<DupFileRef> dup_files_; // flattened file rows of groups_
    std::vector<int> dup_row_map_;      // visual row -> dup_files_ index or -1

    SortKey sort_key_ = SortKey::Name;
    bool sort_descending_ = false;

    std::set<std::size_t> selected_;
    std::size_t focused_ = 0;
    bool has_focus_ = false;
    std::size_t anchor_ = 0;

    D2D1_RECT_F rect_ = D2D1::RectF(0, 0, 0, 0);
    float scroll_y_ = 0.0f;
    bool scrollbar_dragging_ = false;
    float scrollbar_drag_offset_ = 0.0f;

    // Statistics dashboard link rectangles (rebuilt at each render).
    struct StatLink {
        D2D1_RECT_F box;
        Path path;
    };
    std::vector<StatLink> stat_links_;
};

} // namespace fep::ui

#endif // _WIN32
