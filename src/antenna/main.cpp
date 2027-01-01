// ox62-antenna: Antenna check, the sweep that shows where an antenna works best.
#include "antenna.hpp"

int main() {
    ox::Loop loop;
    ox::Bus bus(loop);
    ox::antenna::Antenna antenna(bus);
    return loop.run();
}
