#include "kept.hpp"

#include <filesystem>

#include "common/log.hpp"
#include "common/paths.hpp"
#include "files.hpp"

namespace ox::system {
Kept::Kept() : path_(paths::data("system/kept.json")) {
    all_ = json::parse(read_file(path_), nullptr, false);
    if (!all_.is_object()) all_ = json::object();
}

json Kept::get(const std::string& name, const json& otherwise) const {
    const auto it = all_.find(name);
    const bool there = it != all_.end() && (otherwise.is_null() || it->type() == otherwise.type());
    return there ? *it : otherwise;
}

void Kept::set(const std::string& name, const json& value) {
    if (all_.value(name, json()) == value) return;
    if (value.is_null())
        all_.erase(name);
    else
        all_[name] = value;
    try {
        std::filesystem::create_directories(std::filesystem::path(path_).parent_path());
        write_file(path_, all_.dump(), 0600);
    } catch (const std::exception& e) {
        log_warning(e.what());
    }
}
}  // namespace ox::system
