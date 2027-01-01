// When a reading is over, and what it says. Numbers in, numbers out, with a clock of our own.
//
// From OpenX6X00 (LGPL 2.1 or later), tools/swrscan_test.c, which names no author: as_in_openx6x00().
#include "antenna/reading.hpp"

#include <cmath>

#include "check.hpp"

using namespace ox::antenna;
using ox::Millis;

namespace {
const Reading::Time zero{};

Reading::Time at(int ms) {
    return zero + Millis(ms);
}

// A late power rise delays the first of three readings. A dropout spoils that mean, and the climb has to
// settle again.
void as_in_openx6x00() {
    Reading r({}, at(10000));
    CHECK(!r.meter(at(10000), 0.2, 1.0));
    CHECK(!r.meter(at(10800), 0.7, 1.0));
    CHECK(!r.meter(at(11099), 0.7, 1.5));
    CHECK(!r.meter(at(11100), 0.7, 1.5));
    CHECK(!r.meter(at(11135), 0.0, 1.0));
    CHECK(!r.meter(at(11170), 0.9, 1.0));
    CHECK(!r.meter(at(11984), 0.9, 1.0));
    CHECK(!r.meter(at(11985), 0.9, 1.9));
    CHECK(!r.meter(at(12020), 1.0, 2.0));
    CHECK(r.meter(at(12055), 1.1, 2.1));
    CHECK_EQ(r.swr().value_or(0), 2.0);

    Reading none({}, at(10000));
    CHECK(!none.meter(at(12999), 0, 1.0));
    CHECK(none.meter(at(13000), 0, 1.0));
    CHECK(!none.swr());

    // A packet every 35 ms, with all of the power from the start.
    Reading quick({}, at(0));
    int ms = 0;
    while (!quick.meter(at(ms), 1.0, 1.0)) ms += 35;
    CHECK_EQ(ms, 945);
}

// The power needs its time after a move, and the SWR reads low until it's there.
void while_it_climbs() {
    for (const int climbs_ms : {0, 600, 1300, 2000}) {
        Reading r({}, at(0));
        int ms = 0;
        for (;; ms += 110) {
            const double part = climbs_ms ? std::min(1.0, double(ms) / climbs_ms) : 1;
            if (r.meter(at(ms), std::round(10 * part) / 10, 1 + 3 * part) || ms > 5000) break;
        }
        CHECK_EQ(r.swr().value_or(0), 4.0);
        CHECK(ms >= 850 && ms >= climbs_ms + 190 && ms <= std::max(climbs_ms, 850) + 700);
    }
}

// It never stays for ever, whatever the meter does.
void it_always_ends() {
    Reading climbs({}, at(0)), flickers({}, at(0)), odd({}, at(0));
    int a = 0, b = 0, c = 0;
    while (!climbs.meter(at(a), 0.2 * (a / 110 + 1), 2.0) && a < 9000) a += 110;
    while (!flickers.meter(at(b), b / 110 % 2 ? 1.0 : 0.0, 2.0) && b < 9000) b += 110;
    while (!odd.meter(at(c), 1.0, 0.0) && c < 9000) c += 110;  // power, and no word of the SWR
    CHECK(a <= 3330);
    CHECK_EQ(climbs.swr().value_or(0), 2.0);
    CHECK(b <= 3330);
    CHECK(!flickers.swr());
    CHECK(c <= 3330);
    CHECK(!odd.swr());
}

// The mean of three, in hundredths.
void the_mean() {
    Reading r({}, at(0));
    for (const int ms : {0, 300, 600}) CHECK(!r.meter(at(ms), 1.0, 9.9));
    CHECK(!r.meter(at(900), 1.0, 1.3));
    CHECK(!r.meter(at(1000), 1.0, 1.4));
    CHECK(r.meter(at(1100), 1.0, 1.4));
    CHECK_EQ(r.swr().value_or(0), 1.37);
}
}  // namespace

int main() {
    as_in_openx6x00();
    while_it_climbs();
    it_always_ends();
    the_mean();
    return checks_failed();
}
