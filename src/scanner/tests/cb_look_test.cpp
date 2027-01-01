// The bars of the CB channels, made from a made-up spectrum.
#include "scanner/cb_look.hpp"

#include <algorithm>

#include "check.hpp"
#include "scanner/tests/air.hpp"

using namespace ox::scanner;

namespace {
// The usual 40, without the gaps in their numbers.
std::vector<Place> forty() {
    std::vector<Place> all;
    for (int i = 0; i < 40; ++i) all.push_back({26'965'000 + i * 11'282, "fm", "", i + 1});
    return all;
}

void two_looks_see_all() {
    CbLook look;
    look.start(forty());
    CHECK_EQ(look.places().size(), 2u);
    CHECK(!look.quiet());
    air::Maker radio({.carriers = {{static_cast<double>(forty()[18].hz), -80}}});
    for (const int64_t hz : look.places()) look.picture(1000, radio.look(static_cast<double>(hz)));
    for (const auto& b : look.bars()) CHECK(b.dbm.has_value());

    // Germany's 80 need three.
    std::vector<Place> eighty = forty();
    for (int i = 0; i < 40; ++i) eighty.push_back({26'565'000 + i * 10'000, "fm", "", 41 + i});
    look.start(eighty);
    CHECK_EQ(look.places().size(), 3u);
    for (const int64_t hz : look.places()) look.picture(1000, radio.look(static_cast<double>(hz)));
    for (const auto& b : look.bars()) CHECK(b.dbm.has_value());
}

void who_is_talking() {
    CbLook look;
    look.start(forty());
    const auto talk = [](double hz, double dbm, size_t channel) {
        return std::abs(hz - static_cast<double>(forty()[channel].hz)) < 2500 ? dbm : -125;
    };
    air::Maker radio(
        {.noise = [&](double hz) { return std::max(talk(hz, -95, 18), talk(hz, -105, 3)); }, .carriers = {}});
    for (int i = 0; i < 2; ++i)
        for (const int64_t hz : look.places()) look.picture(i * 100, radio.look(static_cast<double>(hz)));
    CHECK((look.busy() == std::vector<size_t>{18, 3}));
    CHECK(std::abs(*look.quiet() + 122) < 4);
    const auto quiet = look.quietest(5);
    CHECK_EQ(quiet.size(), 5u);
    for (const size_t i : quiet) CHECK(i != 18 && i != 3);

    // They stop, and the bars go down with the next pictures.
    air::Maker empty(air::Air{});
    for (int i = 0; i < 4; ++i)
        for (const int64_t hz : look.places())
            look.picture(5000 + i * 100, empty.look(static_cast<double>(hz)));
    CHECK(look.busy().empty());
}

void only_what_it_sees() {
    CbLook look;
    look.start(forty());
    air::Maker radio(air::Air{});
    // From 19, as far as 185 kHz on both sides.
    look.picture(7, radio.look(static_cast<double>(forty()[18].hz)));
    CHECK(!look.bars()[0].dbm && look.bars()[3].dbm && look.bars()[34].dbm && !look.bars()[39].dbm);
    CHECK_EQ(look.bars()[3].seen, 7);
    look.picture(8, radio.look(14'000'000));
    CHECK_EQ(look.bars()[3].seen, 7);
}
}  // namespace

int main() {
    two_looks_see_all();
    who_is_talking();
    only_what_it_sees();
    return checks_failed();
}
