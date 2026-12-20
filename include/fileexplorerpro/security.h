#pragma once

#include "fileexplorerpro/types.h"

#include <string>

namespace fep {

bool is_valid_path(const Path& path, std::string& error);
bool is_protected_system_path(const Path& path);
bool can_write(const Path& path, std::string& error);
Path local_application_data();
Path user_data_directory();

} // namespace fep
