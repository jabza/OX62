#include "store.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "common/log.hpp"
#include "hostile.hpp"

namespace fs = std::filesystem;

namespace ox::online {
namespace {
constexpr uintmax_t biggest = 5'000'000;

bool write_all(const std::string& file, const std::string& text) {
    const int fd = open(file.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) return false;
    size_t done = 0;
    while (done < text.size()) {
        const ssize_t n = ::write(fd, text.data() + done, text.size() - done);
        if (n <= 0) break;
        done += static_cast<size_t>(n);
    }
    const bool safe = done == text.size() && fsync(fd) == 0;
    return close(fd) == 0 && safe;
}
}  // namespace

std::optional<Stored> Store::read(const std::string& name) const {
    std::error_code error;
    const uintmax_t size = fs::file_size(path(name), error);
    if (error || size > biggest) return {};
    std::ifstream in(path(name), std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    std::optional<json> read = read_json(text);
    if (!read || !read->is_object() || !read->contains("value")) return {};
    const auto time = number_of(*read, "time");
    if (!time) return {};
    return Stored{*time, std::move((*read)["value"])};
}

bool Store::write(const std::string& name, const Stored& what) const {
    const std::string file = path(name), part = file + ".new";
    std::error_code error;
    fs::create_directories(folder_, error);
    const json all = {{"time", what.time}, {"value", what.value}};
    if (write_all(part, all.dump(-1, ' ', false, json::error_handler_t::replace))) {
        fs::rename(part, file, error);
        if (!error) return true;
    }
    fs::remove(part, error);
    log_warning("This couldn't be kept: " + name);
    return false;
}

void Store::forget(const std::string& name) const {
    std::error_code error;
    fs::remove(path(name), error);
}
}  // namespace ox::online
