#include "stick.hpp"

#include <fcntl.h>
#include <sys/mount.h>
#include <unistd.h>

#include <cstdlib>
#include <filesystem>

#include "files.hpp"

namespace ox::system {
namespace {
constexpr const char* here = "/run/ox62-stick";
// Looking what's on it and writing to it are done by two threads. A stick can only be open in one way.
std::mutex one_at_a_time;
}  // namespace

std::string Stick::plugged_in() {
    std::string found;
    std::error_code e;
    // The radio's own card is never one of these: it isn't on USB.
    for (const auto& entry : std::filesystem::directory_iterator(place("/sys/class/block"), e)) {
        const std::string name = entry.path().filename();
        if (!name.starts_with("sd")) continue;
        // The first part of the stick, or all of it when it has no parts.
        const bool part = std::filesystem::exists(entry.path() / "partition");
        const bool in_parts = std::filesystem::exists(entry.path() / (name + "1"));
        if ((part || !in_parts) && (found.empty() || name < found)) found = name;
    }
    return found;
}

Stick::Stick(bool to_write) : mine_(one_at_a_time) {
    if (std::getenv("OX62_ROOT")) {
        if (std::filesystem::is_directory(place("/stick"))) folder_ = place("/stick");
        return;
    }
    const std::string name = plugged_in();
    std::error_code e;
    if (name.empty() || (std::filesystem::create_directories(here, e), e)) return;
    unsigned long how = MS_NOSUID | MS_NODEV | MS_NOEXEC | MS_NOATIME;
    if (!to_write) how |= MS_RDONLY;
    for (const char* kind : {"vfat", "exfat", "ext4"})
        if (mount(("/dev/" + name).c_str(), here, kind, how, nullptr) == 0) {
            folder_ = here;
            ours_ = true;
            return;
        }
}

Stick::~Stick() {
    if (!ours_) return;
    const int fd = open(here, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd >= 0) {
        syncfs(fd);
        close(fd);
    }
    umount2(here, MNT_DETACH);
}
}  // namespace ox::system
