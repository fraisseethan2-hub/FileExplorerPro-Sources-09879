#pragma once

#include "fileexplorerpro/types.h"

#include <cstdint>
#include <string>

namespace fep {

struct PreviewData {
    FileEntry entry;
    bool is_text = false;
    bool is_image = false;
    std::string text;
    std::uint32_t image_width = 0;
    std::uint32_t image_height = 0;
    std::string metadata;
    std::string error;
};

class PreviewService {
public:
    PreviewData inspect(const Path& path, std::size_t maximum_text_bytes = 262144) const;
    static bool is_text_extension(const std::string& extension);
    static bool is_image_extension(const std::string& extension);
};

} // namespace fep
