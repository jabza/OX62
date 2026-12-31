#include "health.hpp"

#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>

#include <cmath>
#include <cstdlib>
#include <filesystem>

#include "common/paths.hpp"
#include "files.hpp"

namespace ox::system {
namespace {
constexpr int64_t nearly_full = 500'000'000;

int64_t free_bytes(int64_t* total = nullptr) {
    struct statvfs s {};
    if (statvfs(paths::data("").c_str(), &s)) return 0;
    if (total) *total = int64_t(s.f_blocks) * int64_t(s.f_frsize);
    return int64_t(s.f_bavail) * int64_t(s.f_frsize);
}

enum class Count { all, sound, pictures };
int64_t bytes_in(const std::string& folder, Count what = Count::all) {
    int64_t sum = 0;
    std::error_code e;
    using Files = std::filesystem::recursive_directory_iterator;
    for (Files it(paths::data(folder), e), end; !e && it != end; it.increment(e)) {
        std::error_code gone;
        const std::string kind = it->path().extension();
        const bool picture = kind == ".png" || kind == ".jpg";
        if (what != Count::all && picture != (what == Count::pictures)) continue;
        if (it->is_regular_file(gone)) sum += int64_t(it->file_size(gone));
    }
    return sum;
}
}  // namespace

json temperature() {
    const std::string text = read_line(place("/sys/class/thermal/thermal_zone0/temp"));
    return {{"celsius", text.empty() ? json() : json(int(std::lround(std::atof(text.c_str()) / 1000)))}};
}

json card() {
    int64_t total = 0;
    const int64_t left = free_bytes(&total);
    return {{"free_bytes", left},
            {"total_bytes", total},
            {"recordings_bytes", bytes_in("recordings", Count::sound)},
            {"pictures_bytes", bytes_in("recordings", Count::pictures)},
            {"lists_bytes", bytes_in("stations")},
            {"backups_bytes", bytes_in("backups")},
            {"faults_bytes", bytes_in("faults")},
            {"low", left < nearly_full}};
}

json versions() {
    utsname linux{};
    uname(&linux);
    struct stat program {};
    const bool known = stat("/proc/self/exe", &program) == 0;
    return {{"ox62", OX62_VERSION},
            {"built", known ? json(int64_t(program.st_mtime)) : json()},
            {"linux", linux.release}};
}

CardWarning::CardWarning(Loop& loop, Screen& screen) {
    loop.after(Millis(60'000), [&screen] {
        if (free_bytes() < nearly_full)
            screen.tell("The card is nearly full. Delete some recordings.", "warn");
    });
}
}  // namespace ox::system
