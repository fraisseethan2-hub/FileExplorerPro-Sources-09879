#include "fileexplorerpro/preview.h"

#include "fileexplorerpro/filesystem.h"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <fstream>
#include <set>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#if __has_include(<wincodecs.h>)
#define FEP_HAS_WIC 1
#include <wincodecs.h>
#include <objbase.h>
#endif
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#endif

namespace fep {

namespace {

std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string extension_of(const Path& p) {
    std::string ext = p.extension().string();
    if (!ext.empty() && ext[0] == '.') {
        ext.erase(ext.begin());
    }
    return to_lower(ext);
}

const std::set<std::string>& text_extensions() {
    static const std::set<std::string> exts = {
        "txt", "md", "log", "csv", "json", "xml", "html", "htm",
        "css", "js", "ts", "cpp", "c", "h", "hpp", "cs", "java",
        "py", "rb", "go", "rs", "swift", "kt", "php", "sh", "bash",
        "ps1", "bat", "cmd", "sql", "yaml", "yml", "toml", "ini",
        "cfg", "conf", "env", "gitignore", "gitattributes", "editorconfig",
        "sln", "vcxproj", "cmake", "makefile", "dockerfile", "r",
        "m", "mm", "scala", "lua", "r", "pl", "pm", "tcl", "asm",
        "s", "tex", "bib", "rst", "adoc", "org", "texinfo"
    };
    return exts;
}

const std::set<std::string>& image_extensions() {
    static const std::set<std::string> exts = {
        "png", "jpg", "jpeg", "gif", "bmp", "tiff", "tif", "webp",
        "ico", "svg", "heic", "heif", "raw", "cr2", "nef", "arw",
        "dng", "orf", "rw2", "pef", "srw"
    };
    return exts;
}

bool looks_like_text(const std::string& data) {
    if (data.empty()) return true;
    std::size_t suspicious = 0;
    const std::size_t check_len = std::min<std::size_t>(data.size(), 8192);
    for (std::size_t i = 0; i < check_len; ++i) {
        unsigned char c = static_cast<unsigned char>(data[i]);
        if (c == 0) return false; // NUL byte strongly suggests binary
        if (c < 0x08 || (c > 0x0D && c < 0x20)) {
            ++suspicious;
        }
    }
    return suspicious * 100 < static_cast<std::size_t>(check_len) * 5; // <5% suspicious
}

std::string format_file_size(std::uintmax_t size) {
    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    int unit = 0;
    double s = static_cast<double>(size);
    while (s >= 1024.0 && unit < 4) {
        s /= 1024.0;
        ++unit;
    }
    std::ostringstream oss;
    oss.precision(2);
    oss << std::fixed << s << " " << units[unit];
    return oss.str();
}

std::string time_to_string(const Clock::time_point& tp) {
    if (tp == Clock::time_point{}) return "N/A";
    std::time_t t = Clock::to_time_t(tp);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[64];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm);
    return buf;
}

} // namespace

bool PreviewService::is_text_extension(const std::string& extension) {
    return text_extensions().count(to_lower(extension)) > 0;
}

bool PreviewService::is_image_extension(const std::string& extension) {
    return image_extensions().count(to_lower(extension)) > 0;
}

PreviewData PreviewService::inspect(const Path& path, std::size_t maximum_text_bytes) const {
    PreviewData data;
    data.entry = entry_from_path(path);

    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || ec) {
        data.error = "Path does not exist: " + wide_to_utf8(path);
        return data;
    }

    if (std::filesystem::is_directory(path, ec)) {
        data.error = "Cannot preview a directory";
        return data;
    }

    const std::string ext = extension_of(path);
    data.is_text = is_text_extension(ext);
    data.is_image = is_image_extension(ext);

    // Build metadata string
    std::ostringstream meta;
    meta << "Name: " << data.entry.name << "\n";
    meta << "Path: " << wide_to_utf8(path) << "\n";
    meta << "Size: " << format_file_size(data.entry.size) << " (" << data.entry.size << " bytes)\n";
    meta << "Created: " << time_to_string(data.entry.created) << "\n";
    meta << "Modified: " << time_to_string(data.entry.modified) << "\n";
    meta << "Accessed: " << time_to_string(data.entry.accessed) << "\n";
    if (!ext.empty()) meta << "Extension: ." << ext << "\n";
    meta << "Type: " << (data.entry.is_directory ? "Directory" : "File") << "\n";

#ifdef FEP_HAS_WIC
    if (data.is_image) {
        // Use WIC to get image dimensions
        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        if (SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE) {
            IWICImagingFactory* pFactory = nullptr;
            hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                 IID_PPV_ARGS(&pFactory));
            if (SUCCEEDED(hr) && pFactory) {
                IWICBitmapDecoder* pDecoder = nullptr;
                hr = pFactory->CreateDecoderFromFilename(path.c_str(), nullptr,
                                                          GENERIC_READ,
                                                          WICDecodeMetadataCacheOnLoad,
                                                          &pDecoder);
                if (SUCCEEDED(hr) && pDecoder) {
                    IWICBitmapFrameDecode* pFrame = nullptr;
                    hr = pDecoder->GetFrame(0, &pFrame);
                    if (SUCCEEDED(hr) && pFrame) {
                        UINT w = 0, h = 0;
                        pFrame->GetSize(&w, &h);
                        data.image_width = w;
                        data.image_height = h;
                        meta << "Dimensions: " << w << " x " << h << "\n";
                        pFrame->Release();
                    }
                    pDecoder->Release();
                }
                pFactory->Release();
            }
            if (SUCCEEDED(hr)) CoUninitialize();
        }
    }
#endif

    data.metadata = meta.str();

    if (data.is_text) {
        std::ifstream file(path, std::ios::binary);
        if (!file) {
            data.error = "Could not open file for reading";
            return data;
        }
        std::string content;
        content.resize(maximum_text_bytes);
        file.read(content.data(), maximum_text_bytes);
        content.resize(static_cast<std::size_t>(file.gcount()));
        if (looks_like_text(content)) {
            data.text = std::move(content);
            if (file.gcount() == static_cast<std::streamsize>(maximum_text_bytes)) {
                // Check if there's more
                if (file.peek() != std::ifstream::traits_type::eof()) {
                    data.text += "\n\n...[ truncated ]...";
                }
            }
        } else {
            data.is_text = false;
            data.metadata += "Note: File content appears to be binary despite text extension\n";
        }
    }

    return data;
}

} // namespace fep
