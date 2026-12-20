// File Explorer Pro - main content pane: directory listings, search results,
// favorites, statistics dashboard and duplicate groups.

#include "content_pane.h"

#ifdef _WIN32

#include <algorithm>
#include <cmath>

namespace fep::ui {

namespace {

constexpr float kDetailsHeaderHeight = 26.0f;
constexpr float kDetailsRowHeight = 24.0f;
constexpr float kListRowHeight = 22.0f;
constexpr float kCompactRowHeight = 20.0f;
constexpr float kFavoriteRowHeight = 26.0f;
constexpr float kDuplicateRowHeight = 26.0f;
constexpr float kScrollbarWidth = 10.0f;

// Details columns (right side, in DIPs).
constexpr float kSizeColumnWidth = 90.0f;
constexpr float kTypeColumnWidth = 110.0f;
constexpr float kDateColumnWidth = 140.0f;

float name_column_width(float pane_width) {
    const float fixed = kSizeColumnWidth + kTypeColumnWidth + kDateColumnWidth;
    return pane_width > fixed + 120.0f ? pane_width - fixed : 120.0f;
}

void draw_text_v(D2DContext* d2d, ID2D1RenderTarget* rt, float x, float y, float w,
                 float h, const std::wstring& text, float size, D2D1_COLOR_F color,
                 int weight = 400,
                 DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING) {
    const float text_height = size * 1.45f;
    float text_y = y + (h - text_height) / 2.0f;
    if (text_y < y)
        text_y = y;
    d2d->draw_text(rt, D2D1::RectF(x, text_y, x + w, text_y + text_height + 2), text,
                   size, color, weight, align);
}

std::wstring entry_kind_label(const FileEntry& entry) {
    if (entry.is_directory)
        return L"Dossier";
    if (!entry.kind.empty())
        return to_wide(entry.kind);
    if (!entry.extension.empty())
        return L"Fichier " + to_wide(entry.extension);
    return L"Fichier";
}

} // namespace

void ContentPane::bind(D2DContext* d2d, HWND hwnd) {
    d2d_ = d2d;
    hwnd_ = hwnd;
}

void ContentPane::set_callbacks(OpenPathFn open, ChangedFn changed,
                                ContextMenuFn menu, StatusFn status) {
    on_open_path_ = std::move(open);
    on_changed_ = std::move(changed);
    on_context_menu_ = std::move(menu);
    on_status_ = std::move(status);
}

void ContentPane::set_rect(const D2D1_RECT_F& rect) {
    rect_ = rect;
    clamp_scroll();
}

// ---------------------------------------------------------------------------
// Data
// ---------------------------------------------------------------------------

void ContentPane::show_directory(const DirectoryListing& listing, ViewMode mode) {
    kind_ = ContentKind::Directory;
    view_mode_ = mode;
    entries_ = listing.entries;
    sort_entries();
    selected_.clear();
    has_focus_ = false;
    scroll_y_ = 0.0f;
    refresh_status();
}

void ContentPane::show_search_results(const std::vector<FileEntry>& results) {
    kind_ = ContentKind::SearchResults;
    entries_ = results;
    sort_entries();
    selected_.clear();
    has_focus_ = false;
    scroll_y_ = 0.0f;
    refresh_status();
}

void ContentPane::show_favorites(const std::vector<FavoriteItem>& items) {
    kind_ = ContentKind::Favorites;
    favorites_ = items;
    selected_.clear();
    has_focus_ = false;
    scroll_y_ = 0.0f;
    refresh_status();
}

void ContentPane::show_statistics(const StorageStats& stats, const Path& root) {
    kind_ = ContentKind::Statistics;
    stats_ = stats;
    stats_root_ = root;
    has_stats_ = true;
    selected_.clear();
    has_focus_ = false;
    scroll_y_ = 0.0f;
    refresh_status();
}

void ContentPane::show_duplicates(const std::vector<DuplicateGroup>& groups) {
    kind_ = ContentKind::Duplicates;
    groups_ = groups;
    dup_files_.clear();
    dup_row_map_.clear();
    for (std::size_t g = 0; g < groups_.size(); ++g) {
        dup_row_map_.push_back(-static_cast<int>(g) - 1); // group header
        for (std::size_t f = 0; f < groups_[g].files.size(); ++f) {
            dup_files_.push_back(DupFileRef{g, f});
            dup_row_map_.push_back(static_cast<int>(dup_files_.size() - 1));
        }
    }
    selected_.clear();
    has_focus_ = false;
    scroll_y_ = 0.0f;
    refresh_status();
}

void ContentPane::clear() {
    kind_ = ContentKind::Directory;
    entries_.clear();
    favorites_.clear();
    groups_.clear();
    dup_files_.clear();
    dup_row_map_.clear();
    has_stats_ = false;
    selected_.clear();
    has_focus_ = false;
    scroll_y_ = 0.0f;
    refresh_status();
}

void ContentPane::set_view_mode(ViewMode mode) {
    view_mode_ = mode;
    clamp_scroll();
    invalidate();
}

// ---------------------------------------------------------------------------
// Selection
// ---------------------------------------------------------------------------

std::vector<Path> ContentPane::selected_paths() const {
    std::vector<Path> paths;
    switch (kind_) {
        case ContentKind::Directory:
        case ContentKind::SearchResults:
            for (const std::size_t index : selected_) {
                if (index < entries_.size())
                    paths.push_back(entries_[index].path);
            }
            break;
        case ContentKind::Favorites:
            for (const std::size_t index : selected_) {
                if (index < favorites_.size())
                    paths.push_back(utf8_to_path(favorites_[index].path));
            }
            break;
        case ContentKind::Duplicates:
            for (const std::size_t index : selected_) {
                if (index < dup_files_.size()) {
                    const DupFileRef& ref = dup_files_[index];
                    if (ref.group < groups_.size() &&
                        ref.file < groups_[ref.group].files.size()) {
                        paths.push_back(groups_[ref.group].files[ref.file].path);
                    }
                }
            }
            break;
        case ContentKind::Statistics:
            break;
    }
    return paths;
}

std::vector<std::int64_t> ContentPane::selected_favorite_ids() const {
    std::vector<std::int64_t> ids;
    if (kind_ != ContentKind::Favorites)
        return ids;
    for (const std::size_t index : selected_) {
        if (index < favorites_.size())
            ids.push_back(favorites_[index].id);
    }
    return ids;
}

const FileEntry* ContentPane::focused_entry() const {
    if (!has_focus_)
        return nullptr;
    if ((kind_ == ContentKind::Directory || kind_ == ContentKind::SearchResults) &&
        focused_ < entries_.size()) {
        return &entries_[focused_];
    }
    if (kind_ == ContentKind::Duplicates && focused_ < dup_files_.size()) {
        const DupFileRef& ref = dup_files_[focused_];
        if (ref.group < groups_.size() && ref.file < groups_[ref.group].files.size())
            return &groups_[ref.group].files[ref.file];
    }
    return nullptr;
}

const FavoriteItem* ContentPane::focused_favorite() const {
    if (kind_ == ContentKind::Favorites && has_focus_ && focused_ < favorites_.size())
        return &favorites_[focused_];
    return nullptr;
}

void ContentPane::select_all() {
    const int count = row_count();
    if (count <= 0)
        return;
    selected_.clear();
    for (int i = 0; i < count; ++i)
        selected_.insert(static_cast<std::size_t>(i));
    if (!has_focus_) {
        has_focus_ = true;
        focused_ = 0;
        anchor_ = 0;
    }
    notify_changed();
    invalidate();
}

void ContentPane::refresh_status() {
    if (!on_status_)
        return;
    std::wstring text;
    switch (kind_) {
        case ContentKind::Directory: {
            text = format_count(entries_.size(), L"élément", L"éléments");
            if (!selected_.empty()) {
                text += L"  •  " +
                        format_count(selected_.size(), L"sélectionné", L"sélectionnés");
            }
            break;
        }
        case ContentKind::SearchResults:
            text = format_count(entries_.size(), L"résultat", L"résultats");
            if (!selected_.empty()) {
                text += L"  •  " +
                        format_count(selected_.size(), L"sélectionné", L"sélectionnés");
            }
            break;
        case ContentKind::Favorites:
            text = format_count(favorites_.size(), L"favori", L"favoris");
            break;
        case ContentKind::Statistics:
            text = !has_stats_ ? L"Aucune analyse"
                               : (stats_.completed ? L"Analyse terminée"
                                                   : L"Analyse incomplète");
            break;
        case ContentKind::Duplicates:
            text = format_count(groups_.size(), L"groupe de doublons",
                                L"groupes de doublons");
            break;
    }
    on_status_(text);
}

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------

bool ContentPane::is_grid_mode() const {
    return view_mode_ == ViewMode::SmallIcons ||
           view_mode_ == ViewMode::MediumIcons ||
           view_mode_ == ViewMode::LargeIcons || view_mode_ == ViewMode::Gallery;
}

float ContentPane::row_height() const {
    switch (view_mode_) {
        case ViewMode::Details: return kDetailsRowHeight;
        case ViewMode::List: return kListRowHeight;
        case ViewMode::Compact: return kCompactRowHeight;
        default: return tile_height();
    }
}

float ContentPane::header_height() const {
    if ((kind_ == ContentKind::Directory || kind_ == ContentKind::SearchResults) &&
        view_mode_ == ViewMode::Details) {
        return kDetailsHeaderHeight;
    }
    return 0.0f;
}

float ContentPane::tile_width() const {
    switch (view_mode_) {
        case ViewMode::SmallIcons: return 96.0f;
        case ViewMode::MediumIcons: return 112.0f;
        case ViewMode::LargeIcons: return 152.0f;
        case ViewMode::Gallery: return 216.0f;
        default: return 112.0f;
    }
}

float ContentPane::tile_height() const {
    switch (view_mode_) {
        case ViewMode::SmallIcons: return 66.0f;
        case ViewMode::MediumIcons: return 102.0f;
        case ViewMode::LargeIcons: return 136.0f;
        case ViewMode::Gallery: return 190.0f;
        default: return 102.0f;
    }
}

float ContentPane::icon_size() const {
    switch (view_mode_) {
        case ViewMode::SmallIcons: return 24.0f;
        case ViewMode::MediumIcons: return 48.0f;
        case ViewMode::LargeIcons: return 64.0f;
        case ViewMode::Gallery: return 96.0f;
        default: return 48.0f;
    }
}

int ContentPane::grid_columns() const {
    const float width = rect_.right - rect_.left;
    const int columns = static_cast<int>(width / tile_width());
    return columns < 1 ? 1 : columns;
}

float ContentPane::viewport_height() const {
    const float height = rect_.bottom - rect_.top - header_height();
    return height > 0.0f ? height : 0.0f;
}

float ContentPane::content_height() const {
    switch (kind_) {
        case ContentKind::Directory:
        case ContentKind::SearchResults: {
            const std::size_t count = entries_.size();
            if (is_grid_mode()) {
                const int columns = grid_columns();
                const float rows = std::ceil(static_cast<float>(count) / columns);
                return rows * tile_height();
            }
            return static_cast<float>(count) * row_height();
        }
        case ContentKind::Favorites:
            return static_cast<float>(favorites_.size()) * kFavoriteRowHeight;
        case ContentKind::Duplicates:
            return static_cast<float>(dup_row_map_.size()) * kDuplicateRowHeight;
        case ContentKind::Statistics:
            return viewport_height(); // dashboard fits without scrolling
    }
    return 0.0f;
}

float ContentPane::max_scroll() const {
    const float overflow = content_height() - viewport_height();
    return overflow > 0.0f ? overflow : 0.0f;
}

void ContentPane::clamp_scroll() {
    const float max = max_scroll();
    if (scroll_y_ > max)
        scroll_y_ = max;
    if (scroll_y_ < 0.0f)
        scroll_y_ = 0.0f;
}

void ContentPane::ensure_focus_visible() {
    if (!has_focus_)
        return;
    float row_top = 0.0f;
    float row_bottom = 0.0f;
    if (is_grid_mode() &&
        (kind_ == ContentKind::Directory || kind_ == ContentKind::SearchResults)) {
        const int columns = grid_columns();
        const int row = static_cast<int>(focused_) / columns;
        row_top = header_height() + row * tile_height();
        row_bottom = row_top + tile_height();
    } else {
        const float height = kind_ == ContentKind::Duplicates ? kDuplicateRowHeight
                        : kind_ == ContentKind::Favorites ? kFavoriteRowHeight
                                                          : row_height();
        row_top = header_height() + focused_ * height;
        row_bottom = row_top + height;
    }
    const float view_top = scroll_y_;
    const float view_bottom = scroll_y_ + viewport_height();
    if (row_top < view_top)
        scroll_y_ = row_top - header_height();
    else if (row_bottom > view_bottom)
        scroll_y_ = row_bottom - viewport_height();
    clamp_scroll();
}

int ContentPane::row_count() const {
    switch (kind_) {
        case ContentKind::Directory:
        case ContentKind::SearchResults: return static_cast<int>(entries_.size());
        case ContentKind::Favorites: return static_cast<int>(favorites_.size());
        case ContentKind::Duplicates: return static_cast<int>(dup_files_.size());
        case ContentKind::Statistics: return 0;
    }
    return 0;
}

int ContentPane::hit_test(float x, float y) const {
    if (kind_ == ContentKind::Statistics)
        return -1;
    const float lx = x - rect_.left;
    const float ly = y - rect_.top;
    if (lx < 0.0f || ly < 0.0f || ly > rect_.bottom - rect_.top)
        return -1;

    if (kind_ == ContentKind::Directory || kind_ == ContentKind::SearchResults) {
        if (view_mode_ == ViewMode::Details && ly < kDetailsHeaderHeight)
            return -2; // column header
        if (is_grid_mode()) {
            const int columns = grid_columns();
            const int column = static_cast<int>(lx / tile_width());
            const int row =
                static_cast<int>((ly - header_height() + scroll_y_) / tile_height());
            if (column < 0 || column >= columns || row < 0)
                return -1;
            const long long index = static_cast<long long>(row) * columns + column;
            return index < static_cast<long long>(entries_.size())
                       ? static_cast<int>(index)
                       : -1;
        }
        const int row = static_cast<int>(
            (ly - header_height() + scroll_y_) / row_height());
        return row >= 0 && row < static_cast<int>(entries_.size()) ? row : -1;
    }
    if (kind_ == ContentKind::Favorites) {
        const int row = static_cast<int>((ly + scroll_y_) / kFavoriteRowHeight);
        return row >= 0 && row < static_cast<int>(favorites_.size()) ? row : -1;
    }
    // Duplicates: uniform rows, map to flattened file rows.
    const int row = static_cast<int>((ly + scroll_y_) / kDuplicateRowHeight);
    if (row < 0 || row >= static_cast<int>(dup_row_map_.size()))
        return -1;
    const int mapped = dup_row_map_[static_cast<std::size_t>(row)];
    return mapped >= 0 ? mapped : -1; // group headers are not selectable
}

int ContentPane::header_column_at(float x) const {
    const float lx = x - rect_.left;
    const float pane_width = rect_.right - rect_.left;
    const float name_width = name_column_width(pane_width);
    if (lx < 0.0f)
        return -1;
    if (lx < name_width)
        return 0;
    if (lx < name_width + kSizeColumnWidth)
        return 1;
    if (lx < name_width + kSizeColumnWidth + kTypeColumnWidth)
        return 2;
    if (lx < name_width + kSizeColumnWidth + kTypeColumnWidth + kDateColumnWidth)
        return 3;
    return -1;
}

void ContentPane::scrollbar_geometry(D2D1_RECT_F& track, D2D1_RECT_F& thumb) const {
    track = D2D1::RectF(0, 0, 0, 0);
    thumb = D2D1::RectF(0, 0, 0, 0);
    const float view_height = viewport_height();
    const float total = content_height();
    if (total <= view_height || view_height <= 0.0f)
        return;
    track = D2D1::RectF(rect_.right - kScrollbarWidth, rect_.top + header_height(),
                        rect_.right, rect_.bottom);
    float thumb_height = view_height * view_height / total;
    if (thumb_height < 24.0f)
        thumb_height = 24.0f;
    const float max = max_scroll();
    const float ratio = max > 0.0f ? scroll_y_ / max : 0.0f;
    const float thumb_y = track.top + ratio * (view_height - thumb_height);
    thumb = D2D1::RectF(track.left, thumb_y, track.right, thumb_y + thumb_height);
}

// ---------------------------------------------------------------------------
// Model helpers
// ---------------------------------------------------------------------------

void ContentPane::sort_entries() {
    std::stable_sort(entries_.begin(), entries_.end(),
                     [this](const FileEntry& a, const FileEntry& b) {
                         if (a.is_directory != b.is_directory)
                             return a.is_directory > b.is_directory; // folders first
                         int comparison = 0;
                         switch (sort_key_) {
                             case SortKey::Name:
                                 comparison = to_wide(a.name).compare(to_wide(b.name));
                                 break;
                             case SortKey::Size:
                                 comparison =
                                     a.size < b.size ? -1 : (a.size > b.size ? 1 : 0);
                                 break;
                             case SortKey::Type:
                                 comparison =
                                     to_wide(a.kind).compare(to_wide(b.kind));
                                 break;
                             case SortKey::Modified: {
                                 const auto ta =
                                     a.modified.time_since_epoch().count();
                                 const auto tb =
                                     b.modified.time_since_epoch().count();
                                 comparison = ta < tb ? -1 : (ta > tb ? 1 : 0);
                                 break;
                             }
                         }
                         if (comparison == 0)
                             comparison = to_wide(a.name).compare(to_wide(b.name));
                         return sort_descending_ ? comparison > 0 : comparison < 0;
                     });
}

void ContentPane::set_focus(std::size_t index, bool extend, bool ctrl) {
    if (index >= static_cast<std::size_t>(row_count()))
        return;
    if (!has_focus_) {
        has_focus_ = true;
        focused_ = index;
        anchor_ = index;
    }
    if (ctrl) {
        focused_ = index; // move the focus without changing the selection
    } else if (extend) {
        selected_.clear();
        const std::size_t first = anchor_ < index ? anchor_ : index;
        const std::size_t last = anchor_ < index ? index : anchor_;
        for (std::size_t i = first; i <= last; ++i)
            selected_.insert(i);
        focused_ = index;
    } else {
        selected_.clear();
        selected_.insert(index);
        focused_ = index;
        anchor_ = index;
    }
    ensure_focus_visible();
    notify_changed();
    invalidate();
}

void ContentPane::activate_index(int index) {
    if (index < 0 || index >= row_count() || !on_open_path_)
        return;
    switch (kind_) {
        case ContentKind::Directory:
        case ContentKind::SearchResults:
            if (static_cast<std::size_t>(index) < entries_.size())
                on_open_path_(entries_[static_cast<std::size_t>(index)].path);
            break;
        case ContentKind::Favorites:
            if (static_cast<std::size_t>(index) < favorites_.size())
                on_open_path_(utf8_to_path(
                    favorites_[static_cast<std::size_t>(index)].path));
            break;
        case ContentKind::Duplicates: {
            if (static_cast<std::size_t>(index) < dup_files_.size()) {
                const DupFileRef& ref = dup_files_[static_cast<std::size_t>(index)];
                if (ref.group < groups_.size() &&
                    ref.file < groups_[ref.group].files.size()) {
                    on_open_path_(groups_[ref.group].files[ref.file].path);
                }
            }
            break;
        }
        case ContentKind::Statistics:
            break;
    }
}

void ContentPane::notify_changed() {
    refresh_status();
    if (on_changed_)
        on_changed_();
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

void ContentPane::on_left_down(float x, float y, bool shift, bool ctrl,
                               bool double_click) {
    // Statistics dashboard: double-click on file links opens them.
    if (kind_ == ContentKind::Statistics) {
        if (double_click) {
            for (const StatLink& link : stat_links_) {
                if (x >= link.box.left && x <= link.box.right && y >= link.box.top &&
                    y <= link.box.bottom) {
                    if (on_open_path_)
                        on_open_path_(link.path);
                    return;
                }
            }
        }
        return;
    }

    // Scrollbar interaction.
    D2D1_RECT_F track = {};
    D2D1_RECT_F thumb = {};
    scrollbar_geometry(track, thumb);
    if (track.right > track.left) {
        const bool in_thumb = x >= thumb.left && x <= thumb.right && y >= thumb.top &&
                              y <= thumb.bottom;
        const bool in_track = x >= track.left && x <= track.right && y >= track.top &&
                              y <= track.bottom;
        if (in_thumb) {
            scrollbar_dragging_ = true;
            scrollbar_drag_offset_ = y - thumb.top;
            SetCapture(hwnd_);
            return;
        }
        if (in_track) {
            const float page = viewport_height();
            scroll_y_ += (y < thumb.top ? -page : page);
            clamp_scroll();
            invalidate();
            return;
        }
    }

    const int hit = hit_test(x, y);
    if (hit == -2) { // details column header: sort
        const int column = header_column_at(x);
        if (column >= 0) {
            const SortKey key = column == 0 ? SortKey::Name
                                 : column == 1 ? SortKey::Size
                                 : column == 2 ? SortKey::Type
                                               : SortKey::Modified;
            if (sort_key_ == key) {
                sort_descending_ = !sort_descending_;
            } else {
                sort_key_ = key;
                sort_descending_ = false;
            }
            sort_entries();
            invalidate();
        }
        return;
    }
    if (hit < 0) {
        if (!ctrl && !selected_.empty()) {
            selected_.clear();
            has_focus_ = false;
            notify_changed();
            invalidate();
        }
        return;
    }
    if (double_click) {
        activate_index(hit);
        return;
    }
    set_focus(static_cast<std::size_t>(hit), shift, ctrl);
}

void ContentPane::on_right_down(float x, float y) {
    const int hit = hit_test(x, y);
    if (hit >= 0 && selected_.find(static_cast<std::size_t>(hit)) == selected_.end()) {
        set_focus(static_cast<std::size_t>(hit), false, false);
    }
    if (on_context_menu_ && hwnd_ != nullptr) {
        POINT point = {static_cast<LONG>(rect_.left + x),
                       static_cast<LONG>(rect_.top + y)};
        ClientToScreen(hwnd_, &point);
        on_context_menu_(point);
    }
}

void ContentPane::on_mouse_move(float x, float y) {
    if (!scrollbar_dragging_)
        return;
    D2D1_RECT_F track = {};
    D2D1_RECT_F thumb = {};
    scrollbar_geometry(track, thumb);
    const float view_height = viewport_height();
    const float thumb_height = thumb.bottom - thumb.top;
    const float max = max_scroll();
    if (max > 0.0f && view_height - thumb_height > 0.0f) {
        scroll_y_ = (y - track.top - scrollbar_drag_offset_) /
                    (view_height - thumb_height) * max;
        clamp_scroll();
        invalidate();
    }
}

void ContentPane::on_left_up() {
    if (scrollbar_dragging_) {
        scrollbar_dragging_ = false;
        if (hwnd_ != nullptr)
            ReleaseCapture();
    }
}

void ContentPane::on_wheel(float delta) {
    float unit = row_height();
    if (kind_ == ContentKind::Favorites)
        unit = kFavoriteRowHeight;
    else if (kind_ == ContentKind::Duplicates)
        unit = kDuplicateRowHeight;
    scroll_y_ -= delta / 120.0f * 3.0f * unit;
    clamp_scroll();
    invalidate();
}

bool ContentPane::on_key(WPARAM key, bool ctrl, bool shift) {
    const int count = row_count();
    if (count <= 0)
        return false;
    const int columns = is_grid_mode() ? grid_columns() : 1;
    const int current = has_focus_ ? static_cast<int>(focused_) : -1;
    int next = current;
    switch (key) {
        case VK_UP:
        case VK_DOWN:
        case VK_LEFT:
        case VK_RIGHT:
        case VK_HOME:
        case VK_END:
        case VK_PRIOR:
        case VK_NEXT: {
            const int page = static_cast<int>(viewport_height() / row_height());
            switch (key) {
                case VK_UP: next = current < 0 ? 0 : current - columns; break;
                case VK_DOWN: next = current < 0 ? 0 : current + columns; break;
                case VK_LEFT: next = current < 0 ? 0 : current - 1; break;
                case VK_RIGHT: next = current < 0 ? 0 : current + 1; break;
                case VK_HOME: next = 0; break;
                case VK_END: next = count - 1; break;
                case VK_PRIOR: next = current < 0 ? 0 : current - (page > 0 ? page : 1); break;
                case VK_NEXT: next = current < 0 ? 0 : current + (page > 0 ? page : 1); break;
                default: break;
            }
            if (next < 0)
                next = 0;
            if (next > count - 1)
                next = count - 1;
            set_focus(static_cast<std::size_t>(next), shift, ctrl);
            return true;
        }
        case 'A':
            if (ctrl) {
                select_all();
                return true;
            }
            return false;
        case VK_RETURN:
            if (has_focus_) {
                activate_index(static_cast<int>(focused_));
                return true;
            }
            return false;
        case VK_SPACE:
            if (ctrl && has_focus_) {
                const auto it = selected_.find(focused_);
                if (it != selected_.end())
                    selected_.erase(it);
                else
                    selected_.insert(focused_);
                notify_changed();
                invalidate();
                return true;
            }
            return false;
        default:
            return false;
    }
}

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------

void ContentPane::invalidate() {
    if (hwnd_ != nullptr)
        InvalidateRect(hwnd_, nullptr, FALSE);
}

void ContentPane::render(ID2D1RenderTarget* rt) {
    if (d2d_ == nullptr || rt == nullptr || rect_.right <= rect_.left)
        return;
    const Theme& theme = d2d_->theme();
    rt->FillRectangle(rect_, d2d_->brush(theme.background));
    stat_links_.clear();
    switch (kind_) {
        case ContentKind::Directory:
        case ContentKind::SearchResults:
            render_entries(rt);
            break;
        case ContentKind::Favorites:
            render_favorites(rt);
            break;
        case ContentKind::Statistics:
            render_statistics(rt);
            break;
        case ContentKind::Duplicates:
            render_duplicates(rt);
            break;
    }
    render_scrollbar(rt);
}

void ContentPane::render_entries(ID2D1RenderTarget* rt) {
    const Theme& theme = d2d_->theme();
    ID2D1SolidColorBrush* selection_brush = d2d_->brush(theme.selection);
    ID2D1SolidColorBrush* accent_brush = d2d_->brush(theme.accent);
    const float pane_width = rect_.right - rect_.left;
    const float top = rect_.top + header_height();
    const std::size_t count = entries_.size();

    if (count == 0) {
        draw_text_v(d2d_, rt, rect_.left, rect_.top, pane_width,
                    rect_.bottom - rect_.top, L"Dossier vide", 13.0f,
                    theme.text_muted, 400, DWRITE_TEXT_ALIGNMENT_CENTER);
        return;
    }

    if (view_mode_ == ViewMode::Details) {
        // Column header.
        const D2D1_RECT_F header =
            D2D1::RectF(rect_.left, rect_.top, rect_.right, rect_.top + kDetailsHeaderHeight);
        rt->FillRectangle(header, d2d_->brush(theme.surface));
        rt->DrawLine(D2D1::Point2F(rect_.left, header.bottom),
                     D2D1::Point2F(rect_.right, header.bottom),
                     d2d_->brush(theme.border), 1.0f);
        const float name_width = name_column_width(pane_width);
        const wchar_t* labels[] = {L"Nom", L"Taille", L"Type", L"Modifié"};
        const float offsets[] = {0.0f, name_width,
                                 name_width + kSizeColumnWidth,
                                 name_width + kSizeColumnWidth + kTypeColumnWidth};
        const float widths[] = {name_width, kSizeColumnWidth, kTypeColumnWidth,
                                kDateColumnWidth};
        for (int column = 0; column < 4; ++column) {
            std::wstring label = labels[column];
            const bool active =
                (column == 0 && sort_key_ == SortKey::Name) ||
                (column == 1 && sort_key_ == SortKey::Size) ||
                (column == 2 && sort_key_ == SortKey::Type) ||
                (column == 3 && sort_key_ == SortKey::Modified);
            if (active)
                label += sort_descending_ ? L"  ▼" : L"  ▲";
            draw_text_v(d2d_, rt, rect_.left + offsets[column] + 6, rect_.top,
                        widths[column] - 8, kDetailsHeaderHeight, label, 12.0f,
                        theme.text_muted, 600);
        }
    }

    if (is_grid_mode()) {
        const int columns = grid_columns();
        const float tile_w = tile_width();
        const float tile_h = tile_height();
        const float icon = icon_size();
        const int first_row = static_cast<int>(scroll_y_ / tile_h);
        const int last_row =
            static_cast<int>((scroll_y_ + viewport_height()) / tile_h) + 1;
        for (int row = first_row; row <= last_row; ++row) {
            for (int column = 0; column < columns; ++column) {
                const long long index = static_cast<long long>(row) * columns + column;
                if (index >= static_cast<long long>(count))
                    break;
                const std::size_t i = static_cast<std::size_t>(index);
                const float x = rect_.left + column * tile_w;
                const float y = top + row * tile_h - scroll_y_;
                const bool selected =
                    selected_.find(i) != selected_.end();
                const bool focused = has_focus_ && focused_ == i;
                if (selected) {
                    rt->FillRoundedRectangle(
                        D2D1::RoundedRect(D2D1::RectF(x + 2, y + 2, x + tile_w - 2,
                                                      y + tile_h - 2),
                                          4, 4),
                        selection_brush);
                }
                if (focused) {
                    rt->DrawRoundedRectangle(
                        D2D1::RoundedRect(D2D1::RectF(x + 1, y + 1, x + tile_w - 1,
                                                      y + tile_h - 1),
                                          4, 4),
                        accent_brush, 1.5f);
                }
                if (ID2D1Bitmap* bitmap =
                        d2d_->file_icon(entries_[i].path, icon > 32.0f)) {
                    const float ix = x + (tile_w - icon) / 2.0f;
                    const float iy = y + 8.0f;
                    rt->DrawBitmap(bitmap,
                                   D2D1::RectF(ix, iy, ix + icon, iy + icon));
                }
                const D2D1_COLOR_F text_color =
                    selected ? theme.selection_text : theme.text;
                d2d_->draw_text(rt,
                                D2D1::RectF(x + 4, y + 10.0f + icon, x + tile_w - 4,
                                            y + tile_h - 4),
                                to_wide(entries_[i].name), 12.0f, text_color, 400,
                                DWRITE_TEXT_ALIGNMENT_CENTER);
            }
        }
        return;
    }

    // Row modes: Details, List, Compact.
    const float row_h = row_height();
    const int first_row = static_cast<int>(scroll_y_ / row_h);
    const int last_row =
        static_cast<int>((scroll_y_ + viewport_height()) / row_h) + 1;
    const float name_width = name_column_width(pane_width);
    for (int row = first_row; row <= last_row; ++row) {
        if (row < 0 || row >= static_cast<int>(count))
            break;
        const std::size_t i = static_cast<std::size_t>(row);
        const FileEntry& entry = entries_[i];
        const float y = top + row * row_h - scroll_y_;
        const bool selected = selected_.find(i) != selected_.end();
        const bool focused = has_focus_ && focused_ == i;
        if (selected)
            rt->FillRectangle(D2D1::RectF(rect_.left, y, rect_.right, y + row_h),
                              selection_brush);
        const D2D1_COLOR_F text_color =
            selected ? theme.selection_text : theme.text;
        const D2D1_COLOR_F muted_color =
            selected ? theme.selection_text : theme.text_muted;

        if (ID2D1Bitmap* bitmap = d2d_->file_icon(entry.path, false)) {
            rt->DrawBitmap(bitmap,
                           D2D1::RectF(rect_.left + 6, y + (row_h - 16) / 2.0f,
                                       rect_.left + 22, y + (row_h - 16) / 2.0f + 16));
        }
        const float name_x = rect_.left + 28.0f;
        if (view_mode_ == ViewMode::Details) {
            d2d_->draw_text(rt,
                            D2D1::RectF(name_x, y, rect_.left + name_width, y + row_h),
                            to_wide(entry.name), 12.5f, text_color);
            draw_text_v(d2d_, rt, rect_.left + name_width + 6, y, kSizeColumnWidth - 12,
                        row_h,
                        entry.is_directory ? L"" : format_size(entry.size), 12.5f,
                        muted_color);
            draw_text_v(d2d_, rt,
                        rect_.left + name_width + kSizeColumnWidth + 6, y,
                        kTypeColumnWidth - 12, row_h, entry_kind_label(entry), 12.5f,
                        muted_color);
            draw_text_v(d2d_, rt,
                        rect_.left + name_width + kSizeColumnWidth + kTypeColumnWidth +
                            6,
                        y, kDateColumnWidth - 12, row_h, format_date(entry.modified),
                        12.5f, muted_color);
        } else if (view_mode_ == ViewMode::Compact) {
            d2d_->draw_text(rt, D2D1::RectF(name_x, y, rect_.right - 110, y + row_h),
                            to_wide(entry.name), 12.5f, text_color);
            draw_text_v(d2d_, rt, rect_.right - 104, y, 96, row_h,
                        entry.is_directory ? L"" : format_size(entry.size), 12.0f,
                        muted_color, 400, DWRITE_TEXT_ALIGNMENT_TRAILING);
        } else { // List
            d2d_->draw_text(rt, D2D1::RectF(name_x, y, rect_.right - 12, y + row_h),
                            to_wide(entry.name), 12.5f, text_color);
        }
        if (focused) {
            rt->DrawRectangle(D2D1::RectF(rect_.left + 1, y + 1, rect_.right - 1,
                                          y + row_h - 1),
                              accent_brush, 1.0f);
        }
    }
}

void ContentPane::render_favorites(ID2D1RenderTarget* rt) {
    const Theme& theme = d2d_->theme();
    const float pane_width = rect_.right - rect_.left;
    const float row_h = kFavoriteRowHeight;
    const int first_row = static_cast<int>(scroll_y_ / row_h);
    const int last_row =
        static_cast<int>((scroll_y_ + viewport_height()) / row_h) + 1;
    const std::size_t count = favorites_.size();
    if (count == 0) {
        draw_text_v(d2d_, rt, rect_.left, rect_.top, pane_width,
                    rect_.bottom - rect_.top,
                    L"Aucun favori. Ajoutez le dossier actuel avec Ctrl+D.", 12.5f,
                    theme.text_muted, 400, DWRITE_TEXT_ALIGNMENT_CENTER);
        return;
    }
    for (int row = first_row; row <= last_row; ++row) {
        if (row < 0 || row >= static_cast<int>(count))
            break;
        const std::size_t i = static_cast<std::size_t>(row);
        const FavoriteItem& item = favorites_[i];
        const float y = rect_.top + row * row_h - scroll_y_;
        const bool selected = selected_.find(i) != selected_.end();
        const bool focused = has_focus_ && focused_ == i;
        if (selected) {
            rt->FillRectangle(D2D1::RectF(rect_.left, y, rect_.right, y + row_h),
                              d2d_->brush(theme.selection));
        }
        const D2D1_COLOR_F text_color =
            selected ? theme.selection_text : theme.text;
        const D2D1_COLOR_F muted_color =
            selected ? theme.selection_text : theme.text_muted;
        const Path path = utf8_to_path(item.path);
        if (ID2D1Bitmap* bitmap = d2d_->file_icon(path, false)) {
            rt->DrawBitmap(bitmap,
                           D2D1::RectF(rect_.left + 6, y + (row_h - 16) / 2.0f,
                                       rect_.left + 22, y + (row_h - 16) / 2.0f + 16));
        }
        d2d_->draw_text(rt,
                        D2D1::RectF(rect_.left + 28, y, rect_.left + pane_width * 0.45f,
                                    y + row_h),
                        to_wide(item.name), 12.5f, text_color, 600);
        d2d_->draw_text(rt,
                        D2D1::RectF(rect_.left + pane_width * 0.45f, y,
                                    rect_.right - 8, y + row_h),
                        to_wide(item.path), 11.5f, muted_color);
        if (focused) {
            rt->DrawRectangle(D2D1::RectF(rect_.left + 1, y + 1, rect_.right - 1,
                                          y + row_h - 1),
                              d2d_->brush(theme.accent), 1.0f);
        }
    }
}

void ContentPane::render_statistics(ID2D1RenderTarget* rt) {
    const Theme& theme = d2d_->theme();
    const float pane_width = rect_.right - rect_.left;
    if (!has_stats_) {
        draw_text_v(d2d_, rt, rect_.left, rect_.top, pane_width,
                    rect_.bottom - rect_.top,
                    L"Aucune analyse. Utilisez le menu Outils > Tableau de bord.",
                    13.0f, theme.text_muted, 400, DWRITE_TEXT_ALIGNMENT_CENTER);
        return;
    }
    float x = rect_.left + 16.0f;
    float y = rect_.top + 16.0f;
    const float right = rect_.right - 16.0f;
    const float width = right - x;

    d2d_->draw_text(rt, D2D1::RectF(x, y, right, y + 24),
                    L"Analyse de " + stats_root_.wstring(), 14.0f, theme.text, 600);
    y += 30.0f;
    std::wstring summary =
        format_count(stats_.files, L"fichier", L"fichiers") + L"  •  " +
        format_count(stats_.directories, L"dossier", L"dossiers") + L"  •  " +
        format_size(stats_.total_bytes);
    d2d_->draw_text(rt, D2D1::RectF(x, y, right, y + 20), summary, 12.5f,
                    theme.text_muted);
    y += 30.0f;

    // Bytes by extension (top 8).
    d2d_->draw_text(rt, D2D1::RectF(x, y, right, y + 20), L"Répartition par extension",
                    13.0f, theme.text, 600);
    y += 24.0f;
    std::vector<std::pair<std::string, std::uintmax_t>> by_extension(
        stats_.bytes_by_extension.begin(), stats_.bytes_by_extension.end());
    std::sort(by_extension.begin(), by_extension.end(),
              [](const auto& a, const auto& b) { return a.second > b.second; });
    const std::size_t extension_count =
        by_extension.size() < 8 ? by_extension.size() : 8;
    for (std::size_t i = 0; i < extension_count; ++i) {
        const std::wstring label =
            (by_extension[i].first.empty() ? L"(sans extension)"
                                           : to_wide(by_extension[i].first)) +
            L" : " + format_size(by_extension[i].second);
        d2d_->draw_text(rt, D2D1::RectF(x + 8, y, right, y + 18), label, 12.0f,
                        theme.text_muted);
        y += 18.0f;
    }
    y += 12.0f;

    const auto draw_file_section = [&](const wchar_t* title,
                                       const std::vector<FileEntry>& files,
                                       std::size_t maximum) {
        d2d_->draw_text(rt, D2D1::RectF(x, y, right, y + 20), title, 13.0f,
                        theme.text, 600);
        y += 24.0f;
        const std::size_t count = files.size() < maximum ? files.size() : maximum;
        for (std::size_t i = 0; i < count; ++i) {
            const FileEntry& entry = files[i];
            const D2D1_RECT_F row_box = D2D1::RectF(x, y, right, y + 22.0f);
            if (ID2D1Bitmap* bitmap = d2d_->file_icon(entry.path, false)) {
                rt->DrawBitmap(bitmap,
                               D2D1::RectF(x + 2, y + 3, x + 18, y + 19));
            }
            d2d_->draw_text(rt, D2D1::RectF(x + 24, y, x + width * 0.6f, y + 22),
                            to_wide(entry.name), 12.0f, theme.text);
            d2d_->draw_text(rt,
                            D2D1::RectF(x + width * 0.6f, y, right - 90, y + 22),
                            entry.path.wstring(), 11.0f, theme.text_muted);
            d2d_->draw_text(rt, D2D1::RectF(right - 88, y, right, y + 22),
                            format_size(entry.size), 11.5f, theme.text_muted, 400,
                            DWRITE_TEXT_ALIGNMENT_TRAILING);
            stat_links_.push_back(StatLink{row_box, entry.path});
            y += 22.0f;
        }
        y += 12.0f;
    };

    draw_file_section(L"Plus grands fichiers", stats_.largest_files, 10);
    draw_file_section(L"Fichiers récents", stats_.recent_files, 10);
}

void ContentPane::render_duplicates(ID2D1RenderTarget* rt) {
    const Theme& theme = d2d_->theme();
    const float pane_width = rect_.right - rect_.left;
    const float row_h = kDuplicateRowHeight;
    const std::size_t total_rows = dup_row_map_.size();
    if (total_rows == 0) {
        draw_text_v(d2d_, rt, rect_.left, rect_.top, pane_width,
                    rect_.bottom - rect_.top,
                    L"Aucun doublon. Lancez une analyse avec le menu Outils > Doublons.",
                    13.0f, theme.text_muted, 400, DWRITE_TEXT_ALIGNMENT_CENTER);
        return;
    }
    const int first_row = static_cast<int>(scroll_y_ / row_h);
    const int last_row =
        static_cast<int>((scroll_y_ + viewport_height()) / row_h) + 1;
    for (int row = first_row; row <= last_row; ++row) {
        if (row < 0 || row >= static_cast<int>(total_rows))
            break;
        const int mapped = dup_row_map_[static_cast<std::size_t>(row)];
        const float y = rect_.top + row * row_h - scroll_y_;
        if (mapped < 0) {
            // Group header: encoded as -(group + 1).
            const std::size_t group = static_cast<std::size_t>(-mapped - 1);
            if (group >= groups_.size())
                continue;
            rt->FillRectangle(D2D1::RectF(rect_.left, y, rect_.right, y + row_h),
                              d2d_->brush(theme.surface_alt));
            const DuplicateGroup& g = groups_[group];
            std::wstring hash = to_wide(g.hash);
            if (hash.size() > 12)
                hash = hash.substr(0, 12);
            const std::wstring label =
                L"Empreinte " + hash + L"  •  " + format_size(g.size) + L"  •  " +
                format_count(g.files.size(), L"fichier", L"fichiers");
            draw_text_v(d2d_, rt, rect_.left + 8, y, pane_width - 16, row_h, label,
                        12.0f, theme.text, 600);
            continue;
        }
        const std::size_t file_index = static_cast<std::size_t>(mapped);
        if (file_index >= dup_files_.size())
            continue;
        const DupFileRef& ref = dup_files_[file_index];
        if (ref.group >= groups_.size() ||
            ref.file >= groups_[ref.group].files.size()) {
            continue;
        }
        const FileEntry& entry = groups_[ref.group].files[ref.file];
        const bool selected = selected_.find(file_index) != selected_.end();
        const bool focused = has_focus_ && focused_ == file_index;
        if (selected) {
            rt->FillRectangle(D2D1::RectF(rect_.left, y, rect_.right, y + row_h),
                              d2d_->brush(theme.selection));
        }
        const D2D1_COLOR_F text_color =
            selected ? theme.selection_text : theme.text;
        const D2D1_COLOR_F muted_color =
            selected ? theme.selection_text : theme.text_muted;
        if (ID2D1Bitmap* bitmap = d2d_->file_icon(entry.path, false)) {
            rt->DrawBitmap(bitmap,
                           D2D1::RectF(rect_.left + 30, y + (row_h - 16) / 2.0f,
                                       rect_.left + 46, y + (row_h - 16) / 2.0f + 16));
        }
        d2d_->draw_text(rt,
                        D2D1::RectF(rect_.left + 52, y, rect_.left + pane_width * 0.5f,
                                    y + row_h),
                        to_wide(entry.name), 12.5f, text_color);
        d2d_->draw_text(rt,
                        D2D1::RectF(rect_.left + pane_width * 0.5f, y,
                                    rect_.right - 8, y + row_h),
                        entry.path.wstring(), 11.5f, muted_color);
        if (focused) {
            rt->DrawRectangle(D2D1::RectF(rect_.left + 1, y + 1, rect_.right - 1,
                                          y + row_h - 1),
                              d2d_->brush(theme.accent), 1.0f);
        }
    }
}

void ContentPane::render_scrollbar(ID2D1RenderTarget* rt) {
    D2D1_RECT_F track = {};
    D2D1_RECT_F thumb = {};
    scrollbar_geometry(track, thumb);
    if (track.right <= track.left)
        return;
    const Theme& theme = d2d_->theme();
    rt->FillRectangle(track, d2d_->brush(theme.surface));
    rt->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(thumb.left + 2, thumb.top, thumb.right - 2,
                                      thumb.bottom),
                          3, 3),
        d2d_->brush(scale_color(theme.text_muted, 0.85f)));
}

} // namespace fep::ui

#endif // _WIN32
