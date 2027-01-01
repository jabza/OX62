// The time of day, and that no part of OX62 takes it from C++'s own clock.
#include "clock.hpp"

#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "check.hpp"

static void goes_on() {
    const std::time_t before = std::time(nullptr);
    const int64_t first = ox::utc_us(), second = ox::utc_us();
    CHECK(first / 1'000'000 >= before - 1 && first / 1'000'000 <= std::time(nullptr) + 1);
    CHECK(second >= first && second - first < 1'000'000);
}

static void no_other_clock() {
    namespace fs = std::filesystem;
    // Put together here, so that it isn't found in this file.
    const std::string other = std::string("system") + "_clock";
    int files = 0;
    for (const auto& entry : fs::recursive_directory_iterator(OX62_SOURCE)) {
        const auto kind = entry.path().extension();
        if (kind != ".cpp" && kind != ".hpp" && kind != ".h" && kind != ".c") continue;
        ++files;
        std::ifstream in(entry.path());
        const std::string text((std::istreambuf_iterator<char>(in)), {});
        const std::string file = fs::relative(entry.path(), OX62_SOURCE);
        if (!CHECK(text.find(other) == text.npos)) std::fprintf(stderr, "^ %s\n", file.c_str());
    }
    CHECK(files > 200);
}

int main() {
    goes_on();
    no_other_clock();
    return checks_failed();
}
