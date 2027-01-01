// The search for the radio's own signals, in a made-up spectrum.
#include "scanner/birdies.hpp"

#include <algorithm>
#include <map>

#include "check.hpp"
#include "scanner/tests/air.hpp"

using namespace ox::scanner;

namespace {
constexpr double wide = 384'000;

bool has(const std::vector<Birdie>& all, double hz) {
    return std::any_of(all.begin(), all.end(), [hz](const Birdie& b) { return std::abs(b.hz - hz) < 500; });
}

// The whole search, with a radio that needs 300 ms to show another place. ms is how long it took.
std::vector<Birdie> search(air::Maker& radio, std::vector<Stretch> where, Ms* ms = nullptr,
                           const std::function<void(ox::Line&)>& spoil = {}) {
    Ms now = 0;
    BirdieSearch s(std::move(where), wide, now);
    double shows = 0;
    for (Ms arrives = 300; !s.done() && now < 3'600'000; now += 36) {
        if (now >= arrives) shows = static_cast<double>(s.hz());
        ox::Line l = radio.look(shows);
        if (spoil) spoil(l);
        if (s.line(now, l)) arrives = now + 300;
    }
    CHECK(s.done());
    CHECK_EQ(s.percent(), 100);
    if (ms) *ms = now;
    return s.found();
}

void thin_lines_only() {
    air::Maker radio({.noise = [](double hz) { return std::abs(hz - 7'100'000) < 3000 ? -95. : -125.; },
                      .carriers = {{7'050'000, -100}, {7'150'200, -115}}});
    const auto found = peaks(radio.look(7'100'000 + 50'000));
    CHECK_EQ(found.size(), 1u);  // not the voice, not the weak one in the noise, not the spike in the middle
    CHECK(std::abs(found[0].hz - 7'050'000) < 400);
    CHECK(std::abs(found[0].dbm + 100) < 2);
}

void every_part_that_is_used() {
    for (const int region : {1, 2, 3}) {
        const auto all = used_stretches(region);
        for (size_t i = 1; i < all.size(); ++i) CHECK(all[i].from_hz >= all[i - 1].to_hz);
        for (const int64_t hz : {500'000, 2'182'000, 7'150'000, 6'070'000, 8'864'000, 8'291'000, 14'200'000,
                                 27'185'000, 27'991'250, 50'100'000, 95'000'000, 121'500'000})
            CHECK(std::any_of(all.begin(), all.end(),
                              [hz](const Stretch& s) { return hz >= s.from_hz && hz <= s.to_hz; }));
        // Nobody uses this.
        CHECK(std::none_of(all.begin(), all.end(),
                           [](const Stretch& s) { return s.from_hz < 35'000'000 && s.to_hz > 31'000'000; }));
    }
}

void finds_them_all() {
    // One every 311 kHz from end to end: also at the edges of the pictures and under the spike in the middle.
    const Stretch band{"Airband", 118'000'000, 136'991'000};
    air::Air air;
    for (double hz = 118'003'000; hz < 136'991'000; hz += 311'000) air.carriers.push_back({hz, -100});
    air::Maker radio(air);
    const auto found = search(radio, {band});
    CHECK_EQ(found.size(), air.carriers.size());
    for (const auto& c : air.carriers) CHECK(has(found, c.hz));
}

void nothing_where_nothing_is() {
    air::Maker radio(air::Air{});
    Ms ms = 0;
    CHECK(search(radio, used_stretches(1), &ms).empty());
    CHECK(ms < 420'000);  // some minutes, with this pretend radio
    CHECK(ms > 120'000);
}

// A line that moves along with the dial comes from the tuning, and a burst is gone at the second look.
void what_moves_or_goes() {
    air::Maker radio(air::Air{});
    int n = 0;
    const auto spoil = [&](ox::Line& l) {
        l.db[100] = -90;  // always at the same place in the picture
        if (++n % 40 == 0) l.db[300] = -80;
    };
    CHECK(search(radio, {{"20m", 14'000'000, 14'350'000}, {"15m", 21'000'000, 21'450'000}}, nullptr, spoil)
              .empty());
}

void under_the_spike() {
    // Exactly where the first look has its middle.
    BirdieSearch s({{"40m", 7'000'000, 7'200'000}}, wide, 0);
    const auto middle = static_cast<double>(s.hz());
    air::Maker radio({.carriers = {{middle, -100}}});
    const auto found = search(radio, {{"40m", 7'000'000, 7'200'000}});
    CHECK_EQ(found.size(), 1u);
    CHECK(has(found, middle));
}

void stays_inside() {
    // The radio can't tune any higher, and what is outside is none of its business.
    air::Maker radio({.carriers = {{137'050'000, -90}, {136'900'000, -100}}});
    BirdieSearch s({{"Airband", 118'000'000, 136'991'000}}, wide, 0);
    for (Ms now = 0; !s.done(); now += 2000) {
        CHECK(s.hz() >= 118'000'000 && s.hz() <= 136'991'000);
        s.tick(now);
    }
    const auto found = search(radio, {{"Airband", 136'000'000, 136'991'000}});
    CHECK_EQ(found.size(), 1u);
}

void a_radio_that_stops() {
    BirdieSearch s({{"40m", 7'000'000, 7'200'000}, {"20m", 14'000'000, 14'350'000}}, wide, 0);
    CHECK(!s.left_s(0));
    CHECK(!s.tick(1000));
    CHECK(s.tick(1500));
    CHECK_EQ(s.where(), "20m");
    // A picture of somewhere else, or of the radio's own sending, says nothing.
    air::Maker radio({.carriers = {{14'100'000, -90}}});
    for (Ms now = 2000; now < 2900; now += 36) {
        ox::Line l = radio.look(7'000'000);
        CHECK(!s.line(now, l));
        l = radio.look(static_cast<double>(s.hz()));
        l.sending = 1;
        CHECK(!s.line(now, l));
    }
    for (Ms now = 3000; !s.done(); now += 100) s.tick(now);
    CHECK(s.found().empty());
}
}  // namespace

int main() {
    thin_lines_only();
    every_part_that_is_used();
    finds_them_all();
    nothing_where_nothing_is();
    what_moves_or_goes();
    under_the_spike();
    stays_inside();
    a_radio_that_stops();
    return checks_failed();
}
