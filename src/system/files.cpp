#include "files.hpp"

#include <fcntl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace ox::system {
std::string place(const std::string& path) {
    const char* root = std::getenv("OX62_ROOT");
    return (root ? root : "") + path;
}

std::string read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

std::string read_line(const std::string& path) {
    std::string text = read_file(path);
    return text.substr(0, text.find('\n'));
}

void write_file(const std::string& path, const std::string& text, unsigned mode) {
    const auto fail = [&](const std::string& what) {
        throw std::system_error(errno, std::generic_category(), what);
    };
    const std::string part = path + ".part";
    const int fd = open(part.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, mode);
    if (fd < 0) fail(part);
    const bool written = fchmod(fd, mode) == 0 &&
                         write(fd, text.data(), text.size()) == static_cast<ssize_t>(text.size()) &&
                         fsync(fd) == 0;
    const int error = errno;
    close(fd);
    errno = error;
    if (!written || std::rename(part.c_str(), path.c_str())) {
        const int why = errno;
        unlink(part.c_str());
        errno = why;
        fail(path);
    }
    const int folder =
        open(std::filesystem::path(path).parent_path().c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (folder >= 0) {
        fsync(folder);
        close(folder);
    }
}

bool tell_kernel(const std::string& path, const std::string& text) {
    const int fd = open(path.c_str(), O_WRONLY | O_CLOEXEC);
    if (fd < 0) return false;
    const bool ok = write(fd, text.data(), text.size()) == static_cast<ssize_t>(text.size());
    close(fd);
    return ok;
}

std::string random_word(size_t size, const std::string& letters) {
    const size_t count = letters.size();
    std::string out;
    while (out.size() < size) {
        unsigned char byte;
        if (getrandom(&byte, 1, 0) != 1) continue;
        // The last few of the 256 values would make the first letters come up more often.
        if (byte < 256 / count * count) out += letters[byte % count];
    }
    return out;
}
}  // namespace ox::system
