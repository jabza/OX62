#pragma once
// The files the station lists come in: the ones of the system, and a newer stations.db when one was
// downloaded.
#include <memory>
#include <string>

#include "database.hpp"

namespace ox::stations {
struct ListFile {
    std::unique_ptr<Database> db;  // null when there's none that can be used
    std::string made;              // "2026-12-31"
    bool downloaded = false;
};

// Opens a list and looks through all of it. Throws BadFile.
ListFile open_list(const std::string& path);
// The newer one of the two that can be used.
ListFile open_newest(const std::string& of_the_system, const std::string& downloaded);
// towns.db, or null when there's none.
std::unique_ptr<Database> open_towns(const std::string& path);

std::string info(const Database& db, const std::string& key);
}  // namespace ox::stations
