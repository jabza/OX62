// What is scanned, in which mode and with which steps.
#include "scanner/lists.hpp"

#include <algorithm>

#include "check.hpp"
#include "scanner/heard.hpp"

using namespace ox::scanner;

namespace {
bool anywhere(int64_t) {
    return true;
}

bool has(const List& l, int64_t hz) {
    return std::any_of(l.places.begin(), l.places.end(), [hz](const Place& p) { return p.hz == hz; });
}

void your_memories() {
    const json all{{{"id", 3}, {"hz", 7'100'000}, {"mode", "lsb"}, {"name", "Evening round"}},
                   {{"id", 1}, {"hz", 145'000'000}, {"mode", "fm"}, {"name", "Too high"}},
                   {{"id", 2}, {"hz", 121'500'000}, {"mode", "am"}, {"name", ""}},
                   {{"id", 4}, {"hz", 7'200'000}, {"mode", "?"}, {"name", "No mode"}}};
    const List l = memories(all, [](int64_t hz) { return hz < 137'000'000; });
    CHECK_EQ(l.places.size(), 2u);
    CHECK_EQ(l.places[0].name, "Evening round");  // in their own order
    CHECK_EQ(l.places[1].hz, 121'500'000);
    CHECK_EQ(l.title, "memories");
    for (const json& strange : {json(), json("x"), json::array()})
        CHECK(memories(strange, anywhere).places.empty());
}

void the_part_you_are_in() {
    List l = this_band(14'250'000, "usb", 1);
    CHECK_EQ(l.title, "20m voice");
    CHECK_EQ(l.to_hz, 14'350'000);
    CHECK_EQ(l.step_hz, 3000);
    CHECK_EQ(l.places.front().hz, l.from_hz);
    CHECK(l.places.back().hz < l.to_hz && l.places.back().hz + 3000 >= l.to_hz);
    CHECK_EQ(l.places[0].mode, "usb");

    l = this_band(7'020'000, "cw", 1);
    CHECK_EQ(l.title, "40m Morse");
    CHECK_EQ(l.step_hz, 500);
    CHECK(has(l, 7'000'000) && has(l, 7'000'500));

    // LSB is below the dial: the first isn't on the edge, and the last is.
    l = this_band(7'150'000, "lsb", 1);
    CHECK_EQ(l.places.front().hz, l.from_hz + 3000);
    CHECK(l.places.back().hz <= 7'200'000 && l.places.back().hz > 7'197'000);

    // In the beacons' own part, the next one up, as people use that.
    l = this_band(14'100'000, "cw", 1);
    CHECK_EQ(l.title, "20m digital");
    CHECK_EQ(l.places[0].mode, "usb");
    CHECK(l.from_hz > 14'100'000);

    CHECK(this_band(19'500'000, "usb", 1).places.empty());

    // With a WR12: the ham band, and nothing between those.
    l = this_band(145'000'000, "fm", 1);
    CHECK_EQ(l.title, "2m");
    CHECK_EQ(l.places.front().hz, 144'000'000);
    CHECK(l.places.back().hz <= 146'000'000);
    CHECK(this_band(200'000'000, "fm", 1).places.empty());
}

void steps_for_am_and_fm() {
    // Medium wave is 9 kHz apart, and 10 in the Americas. Both keep to whole steps.
    List l = this_band(909'000, "am", 1);
    CHECK_EQ(l.title, "medium wave");
    CHECK(has(l, 531'000) && has(l, 909'000) && has(l, 1'602'000));
    l = this_band(880'000, "am", 2);
    CHECK(has(l, 530'000) && has(l, 880'000) && !has(l, 909'000));
    l = this_band(6'070'000, "am", 1);
    CHECK_EQ(l.step_hz, 5000);
    CHECK(has(l, 6'070'000));
    l = this_band(95'000'000, "wfm", 1);
    CHECK_EQ(l.title, "FM radio");
    CHECK_EQ(l.step_hz, 100'000);
    CHECK(has(l, 88'000'000) && has(l, 107'900'000));
    CHECK_EQ(l.places.size(), 205u);

    // Never more than a thousand. Somebody can listen to FM radio's whole band in steps of Morse.
    l = this_band(95'000'000, "cw", 1);
    CHECK(l.places.size() <= longest_list && l.places.size() > longest_list / 2);
    CHECK(l.places.back().hz > 107'900'000);
}

void the_airband() {
    const List l = airband();
    CHECK_EQ(l.places.size(), 760u);
    CHECK_EQ(l.places.front().hz, 118'000'000);
    CHECK_EQ(l.places.back().hz, 136'975'000);
    CHECK(has(l, 121'500'000));
    CHECK(on_airband(127'000'000) && !on_airband(95'000'000));
}

void aircraft_on_hf() {
    const json answer{{"area", "europe"},
                      {"families",
                       {{{"freqs", {{{"hz", 8'864'000}}, {{"hz", 5'598'000}}}}},
                        {{"freqs", {{{"hz", 5'598'000}}, {{"hz", 0}}}}}}}};
    const List l = hf_aircraft(answer);
    CHECK_EQ(l.title, "HF aircraft, Europe");
    CHECK_EQ(l.places.size(), 2u);  // one that two share is there once
    CHECK_EQ(l.places[0].hz, 5'598'000);
    CHECK_EQ(l.places[0].mode, "usb");
    CHECK(hf_aircraft(json()).places.empty());
}

void cb_channels() {
    const json plan{{"plan", "australia"},
                    {"name", "Australia"},
                    {"channels",
                     {{{"n", 1}, {"hz", 26'965'000}, {"mode", "am"}, {"modes", {"am", "usb", "lsb"}}},
                      {{"n", 16}, {"hz", 27'155'000}, {"mode", "lsb"}, {"modes", {"lsb"}}}}}};
    List l = cb(plan, "");
    CHECK_EQ(l.title, "CB, Australia");
    CHECK_EQ(l.places[0].mode, "am");
    CHECK_EQ(l.places[0].name, "CB 1");
    l = cb(plan, "usb");
    CHECK_EQ(l.places[0].mode, "usb");
    CHECK_EQ(l.places[1].mode, "lsb");  // the only one that is allowed there
    CHECK_EQ(l.places[1].channel, 16);
    CHECK_EQ(cb(plan, "fm").places[0].mode, "am");
}

void no_birdies() {
    List l = airband();
    leave_out(l, {120'000'900, 125'001'100, 130'000'000});
    CHECK_EQ(l.places.size(), 758u);
    CHECK(!has(l, 120'000'000) && has(l, 125'000'000) && !has(l, 130'000'000));
}

void who_is_compared() {
    const auto g = [](int64_t hz, const char* mode) { return quiet_group({hz, mode, "", 0}, 1); };
    CHECK_EQ(g(7'100'000, "lsb"), g(7'150'000, "usb"));
    CHECK(g(7'100'000, "lsb") != g(7'010'000, "cw"));  // a narrow filter lets less noise in
    CHECK(g(7'100'000, "lsb") != g(14'250'000, "usb"));
    CHECK_EQ(g(27'185'000, "fm"), g(27'205'000, "fm"));
}

void a_hundred_heard() {
    Heard h;
    h.begin(1, "am", "", -90, 1000);
    h.ignore(1, true);
    for (int i = 2; i <= 150; ++i) h.begin(i, "am", "", -90, 1000 + i);
    CHECK_EQ(h.rows().size(), Heard::most);
    CHECK_EQ(h.rows().front().hz, 150);
    CHECK_EQ(h.rows().back().hz, 1);  // it would be scanned again
    CHECK_EQ(h.rows()[h.rows().size() - 2].hz, 52);

    Heard::Row& row = h.begin(100, "am", "Tower", -70, 2000);
    CHECK_EQ(row.times, 2);
    CHECK_EQ(row.peak_dbm, -70);
    CHECK_EQ(h.rows().size(), Heard::most);
    h.begin(100, "am", "", -80, 2001);
    CHECK_EQ(h.find(100)->name, "Tower");
    CHECK_EQ(h.find(100)->peak_dbm, -70);
    h.ignore(1, false);
    h.begin(200, "am", "", -80, 2002);
    CHECK(!h.find(1));
}
}  // namespace

int main() {
    your_memories();
    the_part_you_are_in();
    steps_for_am_and_fm();
    the_airband();
    aircraft_on_hf();
    cb_channels();
    no_birdies();
    who_is_compared();
    a_hundred_heard();
    return checks_failed();
}
