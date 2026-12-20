// File Explorer Pro - main window rendering and hit testing.
// All coordinates are DIPs relative to the window client area.

#include "main_window.h"

#ifdef _WIN32

namespace fep::ui {

namespace {

const wchar_t* view_mode_label(ViewMode mode) {
    switch (mode) {
        case ViewMode::LargeIcons: return L"Grandes icônes";
        case ViewMode::MediumIcons: return L"Icônes moyennes";
        case ViewMode::SmallIcons: return L"Petites icônes";
        case ViewMode::List: return L"Liste";
        case ViewMode::Details: return L"Détails";
        case ViewMode::Compact: return L"Compact";
        case ViewMode::Gallery: return L"Galerie";
    }
    return L"Détails";
}

} // namespace

void MainWindow::render_toolbar(ID2D1RenderTarget* rt) {
    const Theme& theme = d2d_.theme();
    rt->FillRectangle(toolbar_rect_, d2d_.brush(theme.surface));
    rt->DrawLine(D2D1::Point2F(toolbar_rect_.left, toolbar_rect_.bottom),
                 D2D1::Point2F(toolbar_rect_.right, toolbar_rect_.bottom),
                 d2d_.brush(theme.border), 1.0f);

    const Path current = nav_.current().path;
    const Path parent = current.parent_path();
    const bool can_up = !parent.empty() && parent != current;

    struct Button {
        ToolButton id;
        D2D1_RECT_F box;
        const wchar_t* glyph;
        bool enabled;
    };
    const Button buttons[] = {
        {ToolBack, D2D1::RectF(6, 8, 34, 36), L"←", nav_.can_go_back()},
        {ToolForward, D2D1::RectF(38, 8, 66, 36), L"→", nav_.can_go_forward()},
        {ToolUp, D2D1::RectF(70, 8, 98, 36), L"↑", can_up},
    };
    for (const Button& button : buttons) {
        const bool hover = hover_toolbar_ == button.id;
        if (hover && button.enabled) {
            rt->FillRoundedRectangle(D2D1::RoundedRect(button.box, 4, 4),
                                     d2d_.brush(theme.surface_alt));
        }
        const D2D1_COLOR_F color = !button.enabled
                                       ? theme.text_muted
                                       : (hover ? theme.accent : theme.text);
        d2d_.draw_text(rt, button.box, button.glyph, 15.0f, color, 400,
                       DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    rt->DrawLine(D2D1::Point2F(102, 10), D2D1::Point2F(102, 34),
                 d2d_.brush(theme.border), 1.0f);
}

D2D1_RECT_F MainWindow::tab_rect(int index) const {
    const float count = static_cast<float>(nav_.count());
    if (count <= 0.0f)
        return D2D1::RectF(0, 0, 0, 0);
    const float width = tabs_rect_.right - tabs_rect_.left;
    float tab_width = (width - 40.0f) / count;
    if (tab_width > 180.0f)
        tab_width = 180.0f;
    if (tab_width < 110.0f)
        tab_width = 110.0f;
    const float x = tabs_rect_.left + 4.0f + index * tab_width;
    return D2D1::RectF(x, tabs_rect_.top + 4.0f, x + tab_width - 4.0f,
                       tabs_rect_.bottom - 4.0f);
}

D2D1_RECT_F MainWindow::tab_close_rect(int index) const {
    const D2D1_RECT_F tab = tab_rect(index);
    const float height = tab.bottom - tab.top;
    const float y = tab.top + (height - 16.0f) / 2.0f;
    return D2D1::RectF(tab.right - 22.0f, y, tab.right - 6.0f, y + 16.0f);
}

D2D1_RECT_F MainWindow::plus_rect() const {
    const float count = static_cast<float>(nav_.count());
    float tab_width = 0.0f;
    if (count > 0.0f) {
        const float width = tabs_rect_.right - tabs_rect_.left;
        tab_width = (width - 40.0f) / count;
        if (tab_width > 180.0f)
            tab_width = 180.0f;
        if (tab_width < 110.0f)
            tab_width = 110.0f;
    }
    const float x = tabs_rect_.left + 4.0f + count * tab_width + 4.0f;
    return D2D1::RectF(x, tabs_rect_.top + 8.0f, x + 24.0f,
                       tabs_rect_.bottom - 8.0f);
}

void MainWindow::render_tabs(ID2D1RenderTarget* rt) {
    const Theme& theme = d2d_.theme();
    rt->FillRectangle(tabs_rect_, d2d_.brush(theme.surface));
    rt->DrawLine(D2D1::Point2F(tabs_rect_.left, tabs_rect_.bottom),
                 D2D1::Point2F(tabs_rect_.right, tabs_rect_.bottom),
                 d2d_.brush(theme.border), 1.0f);

    const std::size_t count = nav_.count();
    for (std::size_t i = 0; i < count; ++i) {
        const int index = static_cast<int>(i);
        const D2D1_RECT_F box = tab_rect(index);
        const bool active = i == nav_.current_index();
        const bool hover = hover_tab_ == index && !hover_tab_close_;
        if (active) {
            rt->FillRectangle(box, d2d_.brush(theme.background));
            rt->FillRectangle(
                D2D1::RectF(box.left, box.top, box.right, box.top + 2.5f),
                d2d_.brush(theme.accent));
        } else if (hover) {
            rt->FillRectangle(box, d2d_.brush(theme.surface_alt));
        }
        const D2D1_COLOR_F text_color = active ? theme.text : theme.text_muted;
        d2d_.draw_text(rt,
                       D2D1::RectF(box.left + 8, box.top, box.right - 24,
                                   box.bottom),
                       to_wide(nav_.tabs()[i].title), 12.0f, text_color,
                       active ? 600 : 400);
        const D2D1_RECT_F close_box = tab_close_rect(index);
        const bool close_hover = hover_tab_ == index && hover_tab_close_;
        if (close_hover) {
            rt->FillRoundedRectangle(D2D1::RoundedRect(close_box, 3, 3),
                                     d2d_.brush(theme.surface_alt));
        }
        d2d_.draw_text(rt, close_box, L"×", 12.0f,
                       close_hover ? theme.text : theme.text_muted, 400,
                       DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    const D2D1_RECT_F plus = plus_rect();
    if (hover_plus_) {
        rt->FillRoundedRectangle(D2D1::RoundedRect(plus, 4, 4),
                                 d2d_.brush(theme.surface_alt));
    }
    d2d_.draw_text(rt, plus, L"+", 14.0f,
                   hover_plus_ ? theme.accent : theme.text_muted, 400,
                   DWRITE_TEXT_ALIGNMENT_CENTER);
}

void MainWindow::render_favorites_panel(ID2D1RenderTarget* rt) {
    const Theme& theme = d2d_.theme();
    fav_rows_.clear();
    rt->FillRectangle(favorites_rect_, d2d_.brush(theme.surface));
    rt->DrawLine(D2D1::Point2F(favorites_rect_.right, favorites_rect_.top),
                 D2D1::Point2F(favorites_rect_.right, favorites_rect_.bottom),
                 d2d_.brush(theme.border), 1.0f);

    const float left = favorites_rect_.left;
    const float right = favorites_rect_.right;
    d2d_.draw_text(rt,
                   D2D1::RectF(left + 10, favorites_rect_.top, right - 34,
                               favorites_rect_.top + kFavoritePanelHeader),
                   L"Favoris", 12.5f, theme.text, 600);
    const D2D1_RECT_F add_box =
        D2D1::RectF(right - 28, favorites_rect_.top + 5, right - 8,
                    favorites_rect_.top + 25);
    d2d_.draw_text(rt, add_box, L"+", 14.0f, theme.text_muted, 400,
                   DWRITE_TEXT_ALIGNMENT_CENTER);

    const float scroll_top = favorites_rect_.top + kFavoritePanelHeader;
    float y = scroll_top - fav_scroll_;

    d2d_.draw_text(rt, D2D1::RectF(left + 10, y, right - 8, y + 20), L"Ce PC",
                   11.0f, theme.text_muted, 600);
    y += 20.0f;
    for (std::size_t i = 0; i < drives_.size(); ++i) {
        const DriveInfo& drive = drives_[i];
        if (!drive.available)
            continue;
        const D2D1_RECT_F row =
            D2D1::RectF(left, y, right, y + kFavoriteRowHeight);
        fav_rows_.push_back(FavRow{row, true, static_cast<int>(i)});
        if (hover_fav_row_ == static_cast<int>(fav_rows_.size() - 1))
            rt->FillRectangle(row, d2d_.brush(theme.surface_alt));
        const std::wstring label =
            to_wide(drive.letter) + L":\\  " + to_wide(drive.name);
        d2d_.draw_text(
            rt, D2D1::RectF(left + 10, y, left + 110, y + kFavoriteRowHeight),
            label, 12.0f, theme.text);
        d2d_.draw_text(rt,
                       D2D1::RectF(left + 110, y, right - 8,
                                   y + kFavoriteRowHeight),
                       format_size(drive.free_bytes) + L" libres", 11.0f,
                       theme.text_muted, 400, DWRITE_TEXT_ALIGNMENT_TRAILING);
        y += kFavoriteRowHeight;
    }
    y += 4.0f;
    d2d_.draw_text(rt, D2D1::RectF(left + 10, y, right - 8, y + 20), L"Favoris",
                   11.0f, theme.text_muted, 600);
    y += 20.0f;
    const std::vector<FavoriteItem>& items = favorites_->items();
    for (std::size_t i = 0; i < items.size(); ++i) {
        const D2D1_RECT_F row =
            D2D1::RectF(left, y, right, y + kFavoriteRowHeight);
        const int row_index = static_cast<int>(fav_rows_.size());
        fav_rows_.push_back(FavRow{row, false, static_cast<int>(i)});
        const bool selected = fav_selected_ == static_cast<int>(i);
        if (selected)
            rt->FillRectangle(row, d2d_.brush(theme.selection));
        else if (hover_fav_row_ == row_index)
            rt->FillRectangle(row, d2d_.brush(theme.surface_alt));
        const D2D1_COLOR_F text_color =
            selected ? theme.selection_text : theme.text;
        const Path path = utf8_to_path(items[i].path);
        if (ID2D1Bitmap* bitmap = d2d_.file_icon(path, false)) {
            rt->DrawBitmap(bitmap,
                           D2D1::RectF(left + 8, y + 5, left + 24, y + 21));
        }
        d2d_.draw_text(rt,
                       D2D1::RectF(left + 28, y, right - 8,
                                   y + kFavoriteRowHeight),
                       to_wide(items[i].name), 12.0f, text_color);
        y += kFavoriteRowHeight;
    }
}

void MainWindow::render_preview_panel(ID2D1RenderTarget* rt) {
    const Theme& theme = d2d_.theme();
    rt->FillRectangle(preview_rect_, d2d_.brush(theme.surface));
    rt->DrawLine(D2D1::Point2F(preview_rect_.left, preview_rect_.top),
                 D2D1::Point2F(preview_rect_.left, preview_rect_.bottom),
                 d2d_.brush(theme.border), 1.0f);

    const float left = preview_rect_.left + 14.0f;
    const float right = preview_rect_.right - 14.0f;
    float y = preview_rect_.top + 14.0f;

    if (!preview_valid_) {
        d2d_.draw_text(rt, D2D1::RectF(left, y, right, preview_rect_.bottom),
                       L"Sélectionnez un fichier pour voir un aperçu.", 12.0f,
                       theme.text_muted);
        return;
    }

    if (ID2D1Bitmap* bitmap = d2d_.file_icon(preview_entry_.path, true)) {
        rt->DrawBitmap(bitmap, D2D1::RectF(left, y, left + 48, y + 48));
        y += 56.0f;
    }
    d2d_.draw_text(rt, D2D1::RectF(left, y, right, y + 40),
                   to_wide(preview_entry_.name), 13.0f, theme.text, 600);
    y += 42.0f;
    const std::wstring info =
        entry_type_label(preview_entry_) + L"  •  " +
        (preview_entry_.is_directory ? L"" : format_size(preview_entry_.size));
    d2d_.draw_text(rt, D2D1::RectF(left, y, right, y + 18), info, 11.5f,
                   theme.text_muted);
    y += 22.0f;
    d2d_.draw_text(rt, D2D1::RectF(left, y, right, y + 18),
                   L"Modifié : " + format_date(preview_entry_.modified), 11.5f,
                   theme.text_muted);
    y += 20.0f;
    rt->DrawLine(D2D1::Point2F(left, y), D2D1::Point2F(right, y),
                 d2d_.brush(theme.border), 1.0f);
    y += 10.0f;

    if (preview_thumb_ != nullptr) {
        const D2D1_SIZE_F size = preview_thumb_->GetSize();
        const float max_width = right - left;
        const float max_height = 240.0f;
        float scale = max_width / size.width;
        if (size.height * scale > max_height)
            scale = max_height / size.height;
        const float w = size.width * scale;
        const float h = size.height * scale;
        rt->DrawBitmap(preview_thumb_, D2D1::RectF(left, y, left + w, y + h));
        y += h + 10.0f;
    } else if (preview_data_.is_text && !preview_data_.text.empty()) {
        const std::wstring text =
            to_wide(preview_data_.text.substr(0, 4000));
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout = d2d_.make_text_layout(
            text, 11.5f, 400, right - left, preview_rect_.bottom - y - 10.0f);
        if (layout.Get() != nullptr) {
            rt->DrawTextLayout(D2D1::Point2F(left, y), layout.Get(),
                               d2d_.brush(theme.text_muted));
        }
        y = preview_rect_.bottom - 10.0f;
    } else if (preview_data_.is_image) {
        d2d_.draw_text(rt, D2D1::RectF(left, y, right, y + 18),
                       L"Image : " +
                           std::to_wstring(preview_data_.image_width) + L" × " +
                           std::to_wstring(preview_data_.image_height),
                       11.5f, theme.text_muted);
        y += 22.0f;
    }
    if (!preview_data_.metadata.empty() && y < preview_rect_.bottom - 40.0f) {
        const std::wstring metadata = to_wide(preview_data_.metadata);
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout = d2d_.make_text_layout(
            metadata, 11.0f, 400, right - left, preview_rect_.bottom - y - 8.0f);
        if (layout.Get() != nullptr) {
            rt->DrawTextLayout(D2D1::Point2F(left, y), layout.Get(),
                               d2d_.brush(theme.text_muted));
        }
    }
}

void MainWindow::render_status_bar(ID2D1RenderTarget* rt) {
    const Theme& theme = d2d_.theme();
    rt->FillRectangle(status_rect_, d2d_.brush(theme.surface));
    rt->DrawLine(D2D1::Point2F(status_rect_.left, status_rect_.top),
                 D2D1::Point2F(status_rect_.right, status_rect_.top),
                 d2d_.brush(theme.border), 1.0f);
    d2d_.draw_text(rt,
                   D2D1::RectF(status_rect_.left + 8, status_rect_.top,
                               status_rect_.right - 240, status_rect_.bottom),
                   status_left_, 11.5f, theme.text_muted);
    const std::wstring right_text =
        std::wstring(view_mode_label(content_.view_mode())) + L"  •  " +
        theme_name(theme);
    d2d_.draw_text(rt,
                   D2D1::RectF(status_rect_.right - 236, status_rect_.top,
                               status_rect_.right - 8, status_rect_.bottom),
                   right_text, 11.5f, theme.text_muted, 400,
                   DWRITE_TEXT_ALIGNMENT_TRAILING);
}

// ---------------------------------------------------------------------------
// Hit testing
// ---------------------------------------------------------------------------

MainWindow::ToolButton MainWindow::toolbar_button_at(float x, float y) const {
    if (y < 8.0f || y > 36.0f)
        return ToolNone;
    if (x >= 6.0f && x <= 34.0f)
        return ToolBack;
    if (x >= 38.0f && x <= 66.0f)
        return ToolForward;
    if (x >= 70.0f && x <= 98.0f)
        return ToolUp;
    return ToolNone;
}

int MainWindow::tab_at(float x, float y, bool* close_box) const {
    if (close_box != nullptr)
        *close_box = false;
    if (y < tabs_rect_.top || y > tabs_rect_.bottom)
        return -1;
    const int count = static_cast<int>(nav_.count());
    for (int i = 0; i < count; ++i) {
        const D2D1_RECT_F box = tab_rect(i);
        if (x >= box.left && x <= box.right) {
            const D2D1_RECT_F close = tab_close_rect(i);
            if (close_box != nullptr && x >= close.left && x <= close.right &&
                y >= close.top && y <= close.bottom) {
                *close_box = true;
            }
            return i;
        }
    }
    return -1;
}

bool MainWindow::plus_button_at(float x, float y) const {
    const D2D1_RECT_F plus = plus_rect();
    return x >= plus.left && x <= plus.right && y >= plus.top && y <= plus.bottom;
}

int MainWindow::favorites_row_at(float x, float y) const {
    for (std::size_t i = 0; i < fav_rows_.size(); ++i) {
        const D2D1_RECT_F& box = fav_rows_[i].box;
        if (x >= box.left && x <= box.right && y >= box.top && y <= box.bottom)
            return static_cast<int>(i);
    }
    return -1;
}

} // namespace fep::ui

#endif // _WIN32
