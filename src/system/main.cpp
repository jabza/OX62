#include <cstdlib>
#include <string>

#include "common/log.hpp"
#include "common/releases.hpp"
#include "faults.hpp"
#include "reset.hpp"
#include "system.hpp"

int main(int argc, char** argv) try {
    const std::string what = argc > 1 ? argv[1] : "";
    if (what == "--fault-report" && argc > 2) return ox::system::report_fault(argv[2]);
    if (what == "--factory-reset") {
        ox::system::reset_files();
        return 0;
    }
    ox::Loop loop;
    ox::Bus bus(loop);
    // Only the tests look for updates elsewhere.
    const char* elsewhere = std::getenv("OX62_RELEASES");
    ox::system::System system(bus, elsewhere ? elsewhere : ox::release_list());
    system.start();
    return loop.run();
} catch (const std::exception& e) {
    ox::log_error(e.what());
    return 1;
}
