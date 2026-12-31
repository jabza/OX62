#pragma once
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

#include "check.hpp"
#include "list.hpp"
#include "store.hpp"

namespace ox {
// The sentence something is refused with, or nothing when it isn't.
template <class Fn>
std::string refusal(Fn fn) {
    try {
        fn();
    } catch (const Refused& e) {
        return e.what();
    }
    return "";
}

inline json the_list() {
    std::ifstream file(OX62_LIST);
    return json::parse(file);
}

inline std::string test_folder(const std::string& name) {
    const std::string folder = std::string(std::getenv("OX62_ROOT")) + "/" + name;
    std::filesystem::create_directories(folder);
    return folder + "/";
}

inline std::string contents(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}
}  // namespace ox
