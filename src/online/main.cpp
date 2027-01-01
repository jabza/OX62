// ox62-online: everything that comes from the internet, and what belongs to it.
#include "common/log.hpp"
#include "online.hpp"

#ifdef OX62_TEST_MODE
#include <cstdlib>
#endif

namespace {
using namespace ox::online;

#ifdef OX62_TEST_MODE
// Only where the tests are built, which is never on a radio, and only when a test asks for it: a pretend site
// at a port of this computer, a clock that runs so many times faster, and VOACAP from elsewhere.
Around around() {
    Around a = around_the_radio();
    const auto said = [](const char* name) { return std::getenv(name) ? std::getenv(name) : ""; };
    if (const int port = std::atoi(said("OX62_ONLINE_TEST_PORT"))) {
        a.fetch.pretend_port = static_cast<uint16_t>(port);
        a.fetch.sites = Pretend{a.fetch.pretend_port}.sites();
        a.fetch.has_network = [] { return true; };
    }
    if (const double speed = std::atof(said("OX62_ONLINE_TEST_SPEED"))) {
        const auto real = [] { return Clock().now(); };
        a.clock = Clock([real, speed, began = real()] { return began + (real() - began) * speed; }, speed);
    }
    if (*said("OX62_ONLINE_TEST_VOACAP")) a.voacap.program = said("OX62_ONLINE_TEST_VOACAP");
    return a;
}
#else
Around around() {
    return around_the_radio();
}
#endif
}  // namespace

int main() try {
    ox::Loop loop;
    ox::Bus bus(loop);
    Online online(bus, around());
    online.add(activity_part(online));
    online.add(bands_part(online));
    online.add(explore_part(online));
    online.add(psk_part(online));
    online.add(logbook_part(online));
    online.add(flights_part(online));
    online.add(weather_part(online));
    return loop.run();
} catch (const std::exception& e) {
    ox::log_error(e.what());
    return 1;
}
