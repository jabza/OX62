#include "places.hpp"

#include <algorithm>
#include <filesystem>
#include <map>
#include <sstream>

#include "files.hpp"

namespace ox::system {
namespace {
const std::string folder = "/usr/share/zoneinfo/";

// Lines of columns with a tab between them. # starts a remark.
std::vector<std::vector<std::string>> table(const std::string& name) {
    std::vector<std::vector<std::string>> out;
    std::istringstream file(read_file(folder + name));
    for (std::string line; std::getline(file, line);) {
        if (line.empty() || line[0] == '#') continue;
        auto& row = out.emplace_back();
        std::istringstream in(line);
        for (std::string cell; std::getline(in, cell, '\t');) row.push_back(cell);
    }
    return out;
}

std::map<std::string, std::string> country_names() {
    std::map<std::string, std::string> out;
    for (const auto& row : table("iso3166.tab"))
        if (row.size() >= 2) out[row[0]] = row[1];
    out["GB"] = "United Kingdom";  // "Britain (UK)" in the file
    return out;
}

json by_label(std::vector<json> rows) {
    std::ranges::sort(rows, std::less(), [](const json& r) { return r["label"].get<std::string>(); });
    return rows;
}
}  // namespace

json countries() {
    std::vector<json> rows;
    for (const auto& [code, name] : country_names()) rows.push_back({{"value", code}, {"label", name}});
    return by_label(std::move(rows));
}

json time_zones() {
    const auto names = country_names();
    std::vector<json> rows;
    for (const auto& row : table("zone.tab")) {
        if (row.size() < 3) continue;
        std::string town = row[2].substr(row[2].rfind('/') + 1);
        std::ranges::replace(town, '_', ' ');
        const auto country = names.find(row[0]);
        if (country != names.end() && country->second != town) town += ", " + country->second;
        rows.push_back({{"value", row[2]}, {"label", town}});
    }
    rows = by_label(std::move(rows));
    rows.insert(rows.begin(), json{{"value", "UTC"}, {"label", "World time (UTC)"}});
    return rows;
}

bool is_time_zone(const std::string& name) {
    return !name.empty() && name[0] != '/' && name.find("..") == std::string::npos &&
           std::filesystem::is_regular_file(folder + name);
}
}  // namespace ox::system
