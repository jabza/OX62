// ox62-scanner: everything that listens by going from one frequency to the next.
#include "scanner.hpp"

int main() {
    ox::Loop loop;
    ox::Bus bus(loop);
    ox::scanner::Scanner scanner(bus);
    return loop.run();
}
