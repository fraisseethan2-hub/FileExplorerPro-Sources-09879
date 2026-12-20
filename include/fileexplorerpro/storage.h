#pragma once

#include "fileexplorerpro/types.h"

#include <string>
#include <vector>

namespace fep {

enum class DriveType {
    Unknown,
    Removable,
    Fixed,
    Remote,
    CdRom,
    Ram,
    Network
};

struct DriveInfo {
    std::string letter;
    std::string name;
    std::string file_system;
    DriveType type = DriveType::Unknown;
    std::uintmax_t total_bytes = 0;
    std::uintmax_t free_bytes = 0;
    bool available = false;
};

std::vector<DriveInfo> enumerate_drives();
std::string drive_type_name(DriveType type);

} // namespace fep
