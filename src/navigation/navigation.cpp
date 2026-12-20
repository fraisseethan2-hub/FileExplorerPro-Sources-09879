// File Explorer Pro - tab and history navigation.

#include "fileexplorerpro/navigation.h"

#include <system_error>
#include <utility>

namespace fep {

namespace fs = std::filesystem;

namespace {

std::string title_for_path(const Path& path) {
    std::string name = path.filename().string();
    if (name.empty())
        name = path.string();
    if (name.empty())
        return "Home";
    return name;
}

Tab make_tab(std::size_t id, const Path& path) {
    Tab tab;
    tab.id = id;
    tab.path = path;
    tab.title = title_for_path(path);
    tab.history.push_back(path);
    tab.history_index = 0;
    return tab;
}

} // namespace

NavigationManager::NavigationManager() {
    std::error_code ec;
    Path start = fs::current_path(ec);
    if (ec)
        start = Path();
    tabs_.push_back(make_tab(next_id_++, start));
    current_ = 0;
}

Tab& NavigationManager::current() {
    return tabs_[current_];
}

const Tab& NavigationManager::current() const {
    return tabs_[current_];
}

Tab& NavigationManager::at(std::size_t index) {
    return tabs_.at(index);
}

const Tab& NavigationManager::at(std::size_t index) const {
    return tabs_.at(index);
}

std::size_t NavigationManager::count() const {
    return tabs_.size();
}

std::size_t NavigationManager::current_index() const {
    return current_;
}

void NavigationManager::set_current_index(std::size_t index) {
    if (index < tabs_.size())
        current_ = index;
}

std::size_t NavigationManager::add_tab(const Path& path, bool activate) {
    tabs_.push_back(make_tab(next_id_++, path));
    const std::size_t index = tabs_.size() - 1;
    if (activate)
        current_ = index;
    return index;
}

bool NavigationManager::close_tab(std::size_t index) {
    // Keep at least one tab so the manager always has a current tab.
    if (index >= tabs_.size() || tabs_.size() <= 1)
        return false;
    tabs_.erase(tabs_.begin() + static_cast<std::ptrdiff_t>(index));
    if (index < current_) {
        --current_;
    } else if (index == current_ && current_ >= tabs_.size()) {
        current_ = tabs_.size() - 1;
    }
    return true;
}

std::size_t NavigationManager::duplicate_tab(std::size_t index) {
    if (index >= tabs_.size())
        return static_cast<std::size_t>(-1);
    Tab copy = tabs_[index];
    copy.id = next_id_++;
    tabs_.insert(tabs_.begin() + static_cast<std::ptrdiff_t>(index + 1), std::move(copy));
    if (index < current_)
        ++current_; // keep pointing at the same tab
    return index + 1;
}

bool NavigationManager::rename_tab(std::size_t index, const std::string& title) {
    if (index >= tabs_.size())
        return false;
    tabs_[index].title = title;
    return true;
}

bool NavigationManager::move_tab(std::size_t from, std::size_t to) {
    if (from >= tabs_.size() || to >= tabs_.size() || from == to)
        return false;
    Tab tab = std::move(tabs_[from]);
    tabs_.erase(tabs_.begin() + static_cast<std::ptrdiff_t>(from));
    tabs_.insert(tabs_.begin() + static_cast<std::ptrdiff_t>(to), std::move(tab));
    if (current_ == from) {
        current_ = to;
    } else if (from < current_ && to >= current_) {
        --current_;
    } else if (from > current_ && to <= current_) {
        ++current_;
    }
    return true;
}

bool NavigationManager::navigate(const Path& path, bool add_history) {
    if (path.empty())
        return false;
    Tab& tab = current();
    const Path previous = tab.path;
    tab.path = path;
    // Keep the auto-generated title in sync; respect user-renamed titles.
    if (tab.title == title_for_path(previous))
        tab.title = title_for_path(path);
    if (add_history) {
        // Truncate any forward history before appending.
        if (tab.history_index + 1 < tab.history.size())
            tab.history.erase(tab.history.begin() +
                                  static_cast<std::ptrdiff_t>(tab.history_index + 1),
                              tab.history.end());
        if (tab.history.empty() || tab.history.back() != path)
            tab.history.push_back(path);
        tab.history_index = tab.history.size() - 1;
    } else if (!tab.history.empty()) {
        tab.history[tab.history_index] = path;
    }
    return true;
}

bool NavigationManager::back() {
    Tab& tab = current();
    if (tab.history_index == 0)
        return false;
    --tab.history_index;
    tab.path = tab.history[tab.history_index];
    return true;
}

bool NavigationManager::forward() {
    Tab& tab = current();
    if (tab.history_index + 1 >= tab.history.size())
        return false;
    ++tab.history_index;
    tab.path = tab.history[tab.history_index];
    return true;
}

bool NavigationManager::can_go_back() const {
    return current().history_index > 0;
}

bool NavigationManager::can_go_forward() const {
    const Tab& tab = current();
    return tab.history_index + 1 < tab.history.size();
}

void NavigationManager::set_view_mode(ViewMode mode) {
    current().view_mode = mode;
}

ViewMode NavigationManager::view_mode() const {
    return current().view_mode;
}

std::vector<Tab>& NavigationManager::tabs() {
    return tabs_;
}

const std::vector<Tab>& NavigationManager::tabs() const {
    return tabs_;
}

} // namespace fep
