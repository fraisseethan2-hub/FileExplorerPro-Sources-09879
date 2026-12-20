#pragma once

#include "fileexplorerpro/types.h"

#include <cstddef>
#include <string>
#include <vector>

namespace fep {

struct Tab {
    std::size_t id = 0;
    std::string title;
    Path path;
    std::vector<Path> history;
    std::size_t history_index = 0;
    ViewMode view_mode = ViewMode::Details;
};

class NavigationManager {
public:
    NavigationManager();

    Tab& current();
    const Tab& current() const;
    Tab& at(std::size_t index);
    const Tab& at(std::size_t index) const;
    std::size_t count() const;
    std::size_t current_index() const;
    void set_current_index(std::size_t index);

    std::size_t add_tab(const Path& path, bool activate = true);
    bool close_tab(std::size_t index);
    std::size_t duplicate_tab(std::size_t index);
    bool rename_tab(std::size_t index, const std::string& title);
    bool move_tab(std::size_t from, std::size_t to);
    bool navigate(const Path& path, bool add_history = true);
    bool back();
    bool forward();
    bool can_go_back() const;
    bool can_go_forward() const;
    void set_view_mode(ViewMode mode);
    ViewMode view_mode() const;
    std::vector<Tab>& tabs();
    const std::vector<Tab>& tabs() const;

private:
    std::vector<Tab> tabs_;
    std::size_t current_ = 0;
    std::size_t next_id_ = 1;
};

} // namespace fep
