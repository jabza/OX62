// ox62-digital: every mode that isn't voice or Morse, read and sent.
#include "digital.hpp"

#ifdef OX62_TEST_MODE
#include <cstdlib>

#include "tests/tone.hpp"
#endif

int main() {
    ox::Loop loop;
    ox::Bus bus(loop);
    ox::digital::Digital digital(bus);
#ifdef OX62_TEST_MODE
    // Only where the tests are built, which is never on a radio, and only when a test asks for it.
    if (std::getenv("OX62_DIGITAL_TEST_MODE")) digital.add(ox::digital::tone_part(digital));
#endif
    return loop.run();
}
