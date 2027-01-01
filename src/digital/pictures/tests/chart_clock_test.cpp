#include "check.hpp"
#include "heard_chart.hpp"

using namespace ox;
using namespace ox::digital;

namespace {
// A chart from a sound card whose clock is far off leans so much that it can't be read.
void clocks_far_off() {
    for (const double ppm : {1800.0, -1800.0, 900.0}) {
        const Chart c = received("Clock " + std::to_string(static_cast<int>(ppm)), {.ppm = ppm});
        CHECK(std::abs(std::abs(c.clock_ppm) - std::abs(ppm)) < 15);
        CHECK(like_the_chart(c.picture) > 0.88);
        CHECK(c.whole_beginning && c.stopped);
        const Chart late = received("The same, joined late", {.ppm = ppm}, 100, 45);
        CHECK(std::abs(std::abs(late.clock_ppm) - std::abs(ppm)) < 15);
        CHECK(!late.whole_beginning && late.stopped);
        CHECK(like_the_chart(late.picture, 40) > 0.85);
    }
}
}  // namespace

int main() {
    clocks_far_off();
    return checks_failed();
}
