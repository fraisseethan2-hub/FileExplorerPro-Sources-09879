// File Explorer Pro - Direct2D / DirectWrite / WIC device resources.

#pragma once

#ifdef _WIN32

#include "theme.h"
#include "ui_common.h"

#include <map>
#include <string>

namespace fep::ui {

class D2DContext {
public:
    D2DContext() = default;
    ~D2DContext();
    D2DContext(const D2DContext&) = delete;
    D2DContext& operator=(const D2DContext&) = delete;

    bool initialize();
    bool create_render_target(HWND hwnd, const D2D1_SIZE_U& pixel_size);
    void discard_render_target();
    bool has_render_target() const { return render_target_.Get() != nullptr; }

    void begin_draw();
    // Returns false when the device was lost and the target must be recreated.
    bool end_draw();
    void resize(const D2D1_SIZE_U& pixel_size);

    ID2D1RenderTarget* target() const { return render_target_.Get(); }
    IDWriteFactory* write_factory() const { return write_factory_.Get(); }

    void set_theme(const Theme& theme);
    const Theme& theme() const { return theme_; }

    ID2D1SolidColorBrush* brush(D2D1_COLOR_F color);
    IDWriteTextFormat* text_format(float size, int weight = 400);

    // Single-line text with ellipsis, aligned in the given box (DIPs).
    void draw_text(ID2D1RenderTarget* rt, const D2D1_RECT_F& box,
                   const std::wstring& text, float size, D2D1_COLOR_F color,
                   int weight = 400,
                   DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING);
    // Multi-line wrapped text layout (no trimming).
    Microsoft::WRL::ComPtr<IDWriteTextLayout> make_text_layout(
        const std::wstring& text, float size, int weight, float max_width,
        float max_height);

    // Shell icons (16/32 px), cached per path. May return nullptr on failure.
    ID2D1Bitmap* file_icon(const Path& path, bool large);
    // WIC thumbnail (premultiplied), cached per path. May return nullptr.
    ID2D1Bitmap* thumbnail(const Path& path, UINT max_size);
    // Drops device-dependent bitmaps (render target recreation).
    void clear_bitmaps();

private:
    ID2D1Bitmap* bitmap_from_hicon(HICON icon, UINT size);
    ID2D1Bitmap* bitmap_from_wic(IWICBitmapSource* source);

    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
    // HWND render target: Resize() lives on ID2D1HwndRenderTarget, not on the
    // ID2D1RenderTarget base interface.
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> render_target_;
    Microsoft::WRL::ComPtr<IDWriteFactory> write_factory_;
    Microsoft::WRL::ComPtr<IWICImagingFactory> wic_factory_;
    Theme theme_ = dark_theme();

    std::map<std::uint32_t, Microsoft::WRL::ComPtr<ID2D1SolidColorBrush>> brushes_;
    std::map<std::pair<float, int>, Microsoft::WRL::ComPtr<IDWriteTextFormat>> formats_;

    struct IconKey {
        std::wstring path;
        bool large = false;
        bool operator<(const IconKey& other) const {
            return path < other.path || (path == other.path && large < other.large);
        }
    };
    std::map<IconKey, Microsoft::WRL::ComPtr<ID2D1Bitmap>> icons_;
    std::map<std::wstring, Microsoft::WRL::ComPtr<ID2D1Bitmap>> thumbnails_;
};

} // namespace fep::ui

#endif // _WIN32
