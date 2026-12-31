#include "common/log.hpp"
#include "stations.hpp"

int main() try {
    ox::Loop loop;
    ox::Bus bus(loop);
    ox::stations::Stations stations(bus);
    return loop.run();
} catch (const std::exception& e) {
    ox::log_error(e.what());
    return 1;
}
