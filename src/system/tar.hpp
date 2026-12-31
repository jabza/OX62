#pragma once
// Tar files, the simple kind that every computer can open: files with a name, one after the other.
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace ox::system {
using TarFile = std::pair<std::string, std::string>;  // name, content

std::string make_tar(const std::vector<TarFile>& files);
// The files in it, in their order. Empty when it's damaged anywhere. With `first_only`, just the first one.
std::vector<TarFile> read_tar(const std::string& tar, bool first_only = false);
}  // namespace ox::system
