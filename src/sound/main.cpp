// ox62-sound: recordings, messages, beeps, and what plays where.
#include "service.hpp"

int main() {
    ox::Loop loop;
    ox::Bus bus(loop);
    ox::SoundService sound(bus);
    sound.start();
    return loop.run();
}
