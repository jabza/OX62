#include "releases.hpp"

namespace ox {
std::string release_file(const std::string& release, const std::string& file) {
    const std::string repository = OX62_REPOSITORY;
    if (repository.empty()) return "";
    return "https://github.com/" + repository + "/releases/download/" + release + "/" + file;
}

std::string release_list() {
    const std::string repository = OX62_REPOSITORY;
    return repository.empty() ? "" : "https://api.github.com/repos/" + repository + "/releases?per_page=30";
}
}  // namespace ox
