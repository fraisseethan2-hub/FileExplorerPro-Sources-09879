// File Explorer Pro - Direct2D / DirectWrite / WIC device resources.

#include "d2d_context.h"

#ifdef _WIN32

#include <cstring>
#include <vector>

namespace fep::ui {

using Microsoft::WRL::ComPtr;

D2DContext::~D2DContext() {
    discard_render_target();
}

bool D2DContext::initialize() {
    // Raw pointer: the D2D1CreateFactory template cannot deduce from a
    // ComPtr address (template argument deduction ignores conversions).
    ID2D1Factory* raw_factory = nullptr;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                                 &raw_factory))) {
        log_win32(L"D2D1CreateFactory", GetLastError());
        return false;
    }
    factory_.Attach(raw_factory);
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
                                   __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(
                                       write_factory_.GetAddressOf())))) {
        log_line("DWriteCreateFactory failed");
        return false;
    }
    // WIC imaging factory for thumbnails (raw pointer: avoids IID_PPV_ARGS
    // on a ComPtr address).
    IWICImagingFactory* raw_wic = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr,
                                   CLSCTX_INPROC_SERVER, IID_IWICImagingFactory,
                                   reinterpret_cast<void**>(&raw_wic)))) {
        wic_factory_.Attach(raw_wic);
    }
    return true;
}

bool D2DContext::create_render_target(HWND hwnd, const D2D1_SIZE_U& pixel_size) {
    discard_render_target();
    if (factory_.Get() == nullptr)
        return false;
    const D2D1_RENDER_TARGET_PROPERTIES props =
        D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                     D2D1::PixelFormat(DXGI_FORMAT_UNKNOWN,
                                                       D2D1_ALPHA_MODE_UNKNOWN));
    const D2D1_HWND_RENDER_TARGET_PROPERTIES hwnd_props = D2D1::HwndRenderTargetProperties(
        hwnd, D2D1::SizeU(pixel_size.width, pixel_size.height));
    // CreateHwndRenderTarget outputs an ID2D1HwndRenderTarget**; attach the
    // raw pointer (implicitly upcast to ID2D1RenderTarget).
    ID2D1HwndRenderTarget* raw_target = nullptr;
    if (FAILED(factory_->CreateHwndRenderTarget(props, hwnd_props, &raw_target))) {
        log_line("CreateHwndRenderTarget failed");
        return false;
    }
    render_target_.Attach(raw_target);
    clear_bitmaps();
    return true;
}

void D2DContext::discard_render_target() {
    clear_bitmaps();
    render_target_.Reset();
}

void D2DContext::resize(const D2D1_SIZE_U& pixel_size) {
    if (render_target_.Get() != nullptr)
        render_target_->Resize(D2D1::SizeU(pixel_size.width, pixel_size.height));
}

void D2DContext::begin_draw() {
    if (render_target_.Get() != nullptr)
        render_target_->BeginDraw();
}

bool D2DContext::end_draw() {
    if (render_target_.Get() == nullptr)
        return false;
    const HRESULT result = render_target_->EndDraw();
    if (result == D2DERR_RECREATE_TARGET) {
        discard_render_target();
        return false;
    }
    if (FAILED(result))
        log_win32(L"EndDraw", static_cast<DWORD>(result));
    return SUCCEEDED(result);
}

void D2DContext::set_theme(const Theme& theme) {
    theme_ = theme;
    brushes_.clear(); // colors changed
}

ID2D1SolidColorBrush* D2DContext::brush(D2D1_COLOR_F color) {
    if (render_target_.Get() == nullptr)
        return nullptr;
    const std::uint32_t key = pack_color(color);
    const auto it = brushes_.find(key);
    if (it != brushes_.end())
        return it->second.Get();
    ComPtr<ID2D1SolidColorBrush> created;
    if (FAILED(render_target_->CreateSolidColorBrush(color, &created)))
        return nullptr;
    ID2D1SolidColorBrush* raw = created.Get();
    brushes_.emplace(key, std::move(created));
    return raw;
}

IDWriteTextFormat* D2DContext::text_format(float size, int weight) {
    if (write_factory_.Get() == nullptr)
        return nullptr;
    const auto key = std::make_pair(size, weight);
    const auto it = formats_.find(key);
    if (it != formats_.end())
        return it->second.Get();

    ComPtr<IDWriteTextFormat> format;
    if (FAILED(write_factory_->CreateTextFormat(
            L"Segoe UI", nullptr,
            static_cast<DWRITE_FONT_WEIGHT>(weight), DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, size, L"fr-FR", &format))) {
        return nullptr;
    }
    // Single-line ellipsis; multi-line layouts are created separately.
    const DWRITE_TEXT_TRIMMING trimming = {
        DWRITE_TEXT_TRIMMING_GRANULARITY_CHARACTER,
        DWRITE_TEXT_TRIMMING_GRANULARITY_NONE,
        DWRITE_TEXT_TRIMMING_OPTIONS_NONE};
    format->SetTrimming(&trimming, nullptr);
    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

    IDWriteTextFormat* raw = format.Get();
    formats_.emplace(key, std::move(format));
    return raw;
}

void D2DContext::draw_text(ID2D1RenderTarget* rt, const D2D1_RECT_F& box,
                           const std::wstring& text, float size, D2D1_COLOR_F color,
                           int weight, DWRITE_TEXT_ALIGNMENT align) {
    if (!rt || text.empty())
        return;
    IDWriteTextFormat* format = text_format(size, weight);
    ID2D1SolidColorBrush* text_brush = brush(color);
    if (!format || !text_brush)
        return;
    format->SetTextAlignment(align);
    rt->DrawTextW(text.c_str(), static_cast<UINT32>(text.size()), format, &box,
                  text_brush);
    format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
}

ComPtr<IDWriteTextLayout> D2DContext::make_text_layout(const std::wstring& text,
                                                       float size, int weight,
                                                       float max_width,
                                                       float max_height) {
    ComPtr<IDWriteTextLayout> layout;
    if (write_factory_.Get() == nullptr || text.empty())
        return layout;
    // Multi-line layouts use their own format (no single-line trimming/no-wrap).
    ComPtr<IDWriteTextFormat> format;
    if (FAILED(write_factory_->CreateTextFormat(
            L"Segoe UI", nullptr, static_cast<DWRITE_FONT_WEIGHT>(weight),
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"fr-FR",
            &format))) {
        return layout;
    }
    write_factory_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()),
                                     format.Get(), max_width, max_height, &layout);
    return layout;
}

// ---------------------------------------------------------------------------
// Icons
// ---------------------------------------------------------------------------

ID2D1Bitmap* D2DContext::file_icon(const Path& path, bool large) {
    if (render_target_.Get() == nullptr)
        return nullptr;
    const IconKey key{path.wstring(), large};
    const auto it = icons_.find(key);
    if (it != icons_.end())
        return it->second.Get();

    ID2D1Bitmap* result = nullptr;
    const std::wstring wide = path.wstring();
    const DWORD attributes = GetFileAttributesW(wide.c_str());
    SHFILEINFOW info = {};
    UINT flags = SHGFI_ICON | (large ? SHGFI_LARGEICON : SHGFI_SMALLICON);
    DWORD icon_attributes = FILE_ATTRIBUTE_NORMAL;
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        flags |= SHGFI_USEFILEATTRIBUTES;
        std::error_code ec;
        if (std::filesystem::is_directory(path, ec))
            icon_attributes = FILE_ATTRIBUTE_DIRECTORY;
    } else if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        icon_attributes = FILE_ATTRIBUTE_DIRECTORY;
    }
    if (SHGetFileInfoW(wide.c_str(), icon_attributes, &info, sizeof(info), flags) != 0 &&
        info.hIcon != nullptr) {
        result = bitmap_from_hicon(info.hIcon, large ? 32 : 16);
        DestroyIcon(info.hIcon);
    }

    if (icons_.size() > 2048)
        icons_.clear();
    ComPtr<ID2D1Bitmap> bitmap;
    bitmap.Attach(result); // take ownership of the single reference
    icons_.emplace(key, bitmap);
    return bitmap.Get();
}

ID2D1Bitmap* D2DContext::bitmap_from_hicon(HICON icon, UINT size) {
    ICONINFO icon_info = {};
    if (!GetIconInfo(icon, &icon_info))
        return nullptr;

    HDC screen_dc = GetDC(nullptr);
    HDC memory_dc = CreateCompatibleDC(screen_dc);
    if (memory_dc == nullptr) {
        ReleaseDC(nullptr, screen_dc);
        return nullptr;
    }

    BITMAPINFO bitmap_info = {};
    bitmap_info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmap_info.bmiHeader.biWidth = static_cast<LONG>(size);
    bitmap_info.bmiHeader.biHeight = -static_cast<LONG>(size); // top-down
    bitmap_info.bmiHeader.biPlanes = 1;
    bitmap_info.bmiHeader.biBitCount = 32;
    bitmap_info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(memory_dc, &bitmap_info, DIB_RGB_COLORS, &bits,
                                   nullptr, 0);
    ID2D1Bitmap* result = nullptr;
    if (dib != nullptr && bits != nullptr) {
        HBITMAP previous = static_cast<HBITMAP>(SelectObject(memory_dc, dib));
        std::memset(bits, 0, static_cast<std::size_t>(size) * size * 4);
        DrawIconEx(memory_dc, 0, 0, icon, static_cast<int>(size), static_cast<int>(size),
                   0, nullptr, DI_NORMAL);
        SelectObject(memory_dc, previous);

        // DrawIconEx leaves the alpha channel unset on 32bpp DIBs; restore a
        // binary alpha so Direct2D does not render the icon fully transparent.
        auto* pixels = static_cast<std::uint32_t*>(bits);
        const std::size_t count = static_cast<std::size_t>(size) * size;
        for (std::size_t i = 0; i < count; ++i) {
            const std::uint32_t pixel = pixels[i];
            const std::uint32_t alpha = (pixel >> 24) & 0xFF;
            if (alpha == 0 && (pixel & 0x00FFFFFF) != 0)
                pixels[i] = pixel | 0xFF000000;
        }

        D2D1_BITMAP_PROPERTIES properties = {};
        properties.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
        properties.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
        ComPtr<ID2D1Bitmap> bitmap;
        if (SUCCEEDED(render_target_->CreateBitmap(
                D2D1::SizeU(size, size), bits, static_cast<UINT32>(size * 4),
                &properties, &bitmap))) {
            result = bitmap.Detach();
        }
    }

    if (dib != nullptr)
        DeleteObject(dib);
    DeleteDC(memory_dc);
    ReleaseDC(nullptr, screen_dc);
    if (icon_info.hbmColor != nullptr)
        DeleteObject(icon_info.hbmColor);
    if (icon_info.hbmMask != nullptr)
        DeleteObject(icon_info.hbmMask);
    return result;
}

// ---------------------------------------------------------------------------
// Thumbnails (WIC)
// ---------------------------------------------------------------------------

ID2D1Bitmap* D2DContext::thumbnail(const Path& path, UINT max_size) {
    if (render_target_.Get() == nullptr || wic_factory_.Get() == nullptr)
        return nullptr;
    const std::wstring key = path.wstring();
    const auto it = thumbnails_.find(key);
    if (it != thumbnails_.end())
        return it->second.Get();

    ID2D1Bitmap* result = nullptr;
    ComPtr<IWICBitmapDecoder> decoder;
    if (SUCCEEDED(wic_factory_->CreateDecoderFromFilename(
            key.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder))) {
        ComPtr<IWICBitmapFrameDecode> frame;
        if (SUCCEEDED(decoder->GetFrame(0, &frame))) {
            UINT width = 0;
            UINT height = 0;
            if (SUCCEEDED(frame->GetSize(&width, &height)) && width > 0 && height > 0) {
                IWICBitmapSource* source = frame.Get();
                const UINT longest = width > height ? width : height;
                if (longest > max_size) {
                    const double ratio = static_cast<double>(max_size) / longest;
                    ComPtr<IWICBitmapScaler> scaler;
                    if (SUCCEEDED(wic_factory_->CreateBitmapScaler(&scaler)) &&
                        SUCCEEDED(scaler->Initialize(
                            frame.Get(), static_cast<UINT>(width * ratio),
                            static_cast<UINT>(height * ratio),
                            WICBitmapInterpolationModeHighQualityCubic))) {
                        source = scaler.Get();
                    }
                }
                ComPtr<IWICFormatConverter> converted;
                if (SUCCEEDED(wic_factory_->CreateFormatConverter(&converted)) &&
                    SUCCEEDED(converted->Initialize(
                        source, GUID_WICPixelFormat32bppPBGRA,
                        WICBitmapDitherTypeNone, nullptr, 0.0,
                        WICBitmapPaletteTypeCustom))) {
                    result = bitmap_from_wic(converted.Get());
                }
            }
        }
    }

    if (thumbnails_.size() > 128)
        thumbnails_.clear();
    ComPtr<ID2D1Bitmap> bitmap;
    bitmap.Attach(result);
    thumbnails_.emplace(key, bitmap);
    return bitmap.Get();
}

ID2D1Bitmap* D2DContext::bitmap_from_wic(IWICBitmapSource* source) {
    UINT width = 0;
    UINT height = 0;
    if (FAILED(source->GetSize(&width, &height)) || width == 0 || height == 0)
        return nullptr;
    std::vector<std::uint8_t> buffer(static_cast<std::size_t>(width) * height * 4);
    if (FAILED(source->CopyPixels(nullptr, width * 4, static_cast<UINT>(buffer.size()),
                                  buffer.data()))) {
        return nullptr;
    }
    D2D1_BITMAP_PROPERTIES properties = {};
    properties.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    properties.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    ComPtr<ID2D1Bitmap> bitmap;
    if (FAILED(render_target_->CreateBitmap(D2D1::SizeU(width, height), buffer.data(),
                                            width * 4, &properties, &bitmap))) {
        return nullptr;
    }
    return bitmap.Detach();
}

void D2DContext::clear_bitmaps() {
    icons_.clear();
    thumbnails_.clear();
}

} // namespace fep::ui

#endif // _WIN32
