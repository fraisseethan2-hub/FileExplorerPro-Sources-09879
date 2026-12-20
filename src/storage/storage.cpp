// File Explorer Pro - drive enumeration.
// Windows uses Win32 volume APIs; other platforms fall back to probing
// common mount points with std::filesystem.

#include "fileexplorerpro/storage.h"

#include <system_error>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace fep {

namespace fs = std::filesystem;

std::string drive_type_name(DriveType type) {
    switch (type) {
    case DriveType::Removable:
        return "Removable";
    case DriveType::Fixed:
        return "Fixed";
    case DriveType::Remote:
        return "Remote";
    case DriveType::CdRom:
        return "CD-ROM";
    case DriveType::Ram:
        return "RAM";
    case DriveType::Network:
        return "Network";
    case DriveType::Unknown:
    default:
        return "Unknown";
    }
}

#ifdef _WIN32

namespace {

DriveType map_drive_type(UINT windows_type) {
    switch (windows_type) {
    case DRIVE_REMOVABLE:
        return DriveType::Removable;
    case DRIVE_FIXED:
        return DriveType::Fixed;
    case DRIVE_REMOTE:
        return DriveType::Remote;
    case DRIVE_CDROM:
        return DriveType::CdRom;
#ifdef DRIVE_RAM
    case DRIVE_RAM:
        return DriveType::Ram;
#endif
    default:
        return DriveType::Unknown;
    }
}

} // namespace

std::vector<DriveInfo> enumerate_drives() {
    std::vector<DriveInfo> drives;
    const DWORD mask = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        if ((mask & (1u << i)) == 0)
            continue;
        DriveInfo info;
        info.letter = std::string(1, static_cast<char>('A' + i));
        const std::string root = info.letter + ":\\";
        const UINT windows_type = GetDriveTypeA(root.c_str());
        if (windows_type == DRIVE_NO_ROOT_DIR)
            continue; // drive letter reserved but no media inserted
        info.type = map_drive_type(windows_type);
        info.available = true;

        char volume_name[MAX_PATH + 1] = {};
        char file_system[MAX_PATH + 1] = {};
        if (GetVolumeInformationA(root.c_str(), volume_name, sizeof(volume_name), nullptr,
                                  nullptr, nullptr, file_system, sizeof(file_system))) {
            info.name = volume_name;
            info.file_system = file_system;
        }
        ULARGE_INTEGER free_bytes{};
        ULARGE_INTEGER total_bytes{};
        if (GetDiskFreeSpaceExA(root.c_str(), &free_bytes, &total_bytes, nullptr)) {
            info.free_bytes = free_bytes.QuadPart;
            info.total_bytes = total_bytes.QuadPart;
        }
        drives.push_back(std::move(info));
    }
    return drives;
}

#else // portable fallback

std::vector<DriveInfo> enumerate_drives() {
    std::vector<DriveInfo> drives;
    std::vector<fs::path> candidates;

    std::error_code ec;
    auto add_if_directory = [&](const fs::path& path) {
        const bool is_dir = fs::is_directory(path, ec);
        if (!ec && is_dir)
            candidates.push_back(path);
    };
    // Lists the entries of a mount-point directory, optionally descending
    // one more level (e.g. /media/<user>/<disk>).
    auto scan_mount = [&](const fs::path& mount, bool two_levels) {
        std::error_code mount_ec;
        if (!fs::is_directory(mount, mount_ec) || mount_ec)
            return;
        fs::directory_iterator it(mount, fs::directory_options::skip_permission_denied,
                                  mount_ec);
        const fs::directory_iterator end;
        for (; !mount_ec && it != end; it.increment(mount_ec)) {
            candidates.push_back(it->path());
            if (!two_levels)
                continue;
            std::error_code sub_ec;
            fs::directory_iterator sub(it->path(),
                                       fs::directory_options::skip_permission_denied, sub_ec);
            const fs::directory_iterator sub_end;
            for (; !sub_ec && sub != sub_end; sub.increment(sub_ec))
                candidates.push_back(sub->path());
        }
    };

#ifdef __APPLE__
    add_if_directory("/");
    scan_mount("/Volumes", false);
#else
    add_if_directory("/");
    scan_mount("/mnt", false);
    scan_mount("/media", true);
#endif

    for (const fs::path& candidate : candidates) {
        DriveInfo info;
        info.letter = candidate.string();
        info.name = candidate.filename().string();
        if (info.name.empty())
            info.name = info.letter;
        info.type = (candidate == fs::path("/")) ? DriveType::Fixed : DriveType::Removable;
        std::error_code space_ec;
        const fs::space_info space = fs::space(candidate, space_ec);
        if (!space_ec) {
            info.total_bytes = space.capacity;
            info.free_bytes = space.free;
            info.available = true;
        }
        drives.push_back(std::move(info));
    }
    return drives;
}

#endif // _WIN32

} // namespace fep
