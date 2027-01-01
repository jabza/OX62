#include "files.hpp"

#include <fcntl.h>
#include <pwd.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

#include "common/log.hpp"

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

void write_file(const std::string& path, const std::string& text, unsigned mode, const char* owner) {
    const auto fail = [&](const std::string& what) {
        throw std::system_error(errno, std::generic_category(), what);
    };
    // Some of these folders belong to a service. System is root, so a link that such a service had put in the
    // way would let it write to any file there is.
    const std::filesystem::path to(path);
    const std::string name = to.filename(), part = name + ".part";
    const int folder = open(to.parent_path().c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (folder < 0) fail(to.parent_path());
    unlinkat(folder, part.c_str(), 0);
    const int fd =
        openat(folder, part.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, S_IRUSR | S_IWUSR);
    bool ok = fd >= 0 && write(fd, text.data(), text.size()) == static_cast<ssize_t>(text.size());
    if (const passwd* p = ok && owner ? getpwnam(owner) : nullptr)
        if (fchown(fd, p->pw_uid, gid_t(-1))) log_warning(path + " couldn't be given to " + owner);
    ok = ok && fchmod(fd, mode) == 0 && fsync(fd) == 0 &&
         renameat(folder, part.c_str(), folder, name.c_str()) == 0;
    const int error = errno;
    if (fd >= 0) close(fd);
    if (ok)
        fsync(folder);
    else
        unlinkat(folder, part.c_str(), 0);
    close(folder);
    errno = error;
    if (!ok) fail(path);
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
