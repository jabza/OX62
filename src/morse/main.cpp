// ox62-morse: reading, sending and practising Morse.
#include "service.hpp"

int main() {
    ox::Loop loop;
    ox::Bus bus(loop);
    ox::morse::Morse morse(bus);
    return loop.run();
}
