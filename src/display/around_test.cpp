// What can be decided without a screen: the app that belongs to a frequency, and when the screen rests.
#include "check.hpp"
#include "left_alone.hpp"
#include "moment.hpp"
#include "screens/app_here.hpp"

using namespace ox;

namespace {
constexpr int europe = 1, americas = 2;

json called(const char* kind, const char* name, const char* detail = "") {
    return {{"kind", kind}, {"name", name}, {"detail", detail}};
}
json spots(std::initializer_list<std::pair<const char*, int64_t>> all) {
    json out = json::array();
    for (const auto& [name, hz] : all) out.push_back({{"name", name}, {"hz", hz}, {"kind", "digital"}});
    return out;
}

void the_app_for_a_frequency() {
    const auto here = [](int64_t hz, const char* mode, const json& station = nullptr,
                         const json& near = nullptr, int region = europe) {
        const AppPlace out = app_here(hz, mode, region, station, near);
        return out.at.empty() ? out.app : out.app + " " + out.at;
    };
    const json ft8 = spots({{"FT8", 14'074'000}});

    // One for each line of the design.
    CHECK_EQ(here(27'185'000, "fm", called("cb", "CB 19")), "cb CB 19");
    CHECK_EQ(here(14'074'000, "usb-d", nullptr, ft8), "digital ft8");
    CHECK_EQ(here(7'078'000, "usb", nullptr, spots({{"JS8 calling", 7'078'000}})), "digital js8");
    CHECK_EQ(here(4'610'000, "usb", called("utility", "Northwood", "Weather charts")), "weather charts");
    CHECK_EQ(here(518'000, "usb"), "weather navtex");
    CHECK_EQ(here(5'505'000, "usb", called("volmet", "Shannon Volmet")), "weather volmet");
    CHECK_EQ(here(5'616'000, "usb", called("aircraft", "Shannon")), "broadcasts aircraft");
    CHECK_EQ(here(4'625'000, "usb", called("special", "The Buzzer")), "broadcasts special");
    CHECK_EQ(here(198'000, "am", called("local", "BBC Radio 4")), "broadcasts local");
    CHECK_EQ(here(9'420'000, "am", called("broadcast", "Voice of Greece")), "broadcasts global");
    CHECK_EQ(here(6'070'000, "am"), "broadcasts local");
    CHECK_EQ(here(98'500'000, "wfm"), "broadcasts local");
    CHECK_EQ(here(121'500'000, "am"), "flights");
    CHECK_EQ(here(14'020'000, "usb"), "morse chat");
    CHECK_EQ(here(14'200'000, "cw"), "morse chat");
    CHECK_EQ(here(14'200'000, "usb"), "logbook new");
    CHECK_EQ(here(145'500'000, "fm"), "");
    CHECK_EQ(here(29'600'000, "fm"), "logbook new");
    CHECK_EQ(here(3'615'000, "am"), "logbook new");
    CHECK_EQ(here(14'200'000, "usb-d"), "");
    CHECK_EQ(here(30'000'000, "usb"), "");

    // Where two of them fit the first one wins.
    CHECK_EQ(here(27'185'000, "fm", called("cb", "CB 19"), spots({{"FT8", 27'185'000}})), "cb CB 19");
    CHECK_EQ(here(3'573'000, "cw", nullptr, spots({{"FT8", 3'573'000}})), "digital ft8");
    CHECK_EQ(here(7'200'000, "am", called("broadcast", "Radio Romania")), "broadcasts global");
    CHECK_EQ(here(10'130'000, "usb", called("utility", "DWD"), spots({{"FT8", 10'136'000}})), "digital ft8");
    // The nearest of several.
    CHECK_EQ(here(14'078'500, "usb", nullptr,
                  spots({{"FT8", 14'074'000}, {"JS8", 14'078'000}, {"FT4", 14'080'000}})),
             "digital js8");
    // The edges of a band, which aren't the same everywhere.
    CHECK_EQ(here(7'199'999, "lsb"), "logbook new");
    CHECK_EQ(here(7'150'000, "lsb", called("broadcast", "Radio Romania")), "logbook new");
    CHECK_EQ(here(7'150'000, "am", called("broadcast", "Radio Romania")), "broadcasts global");
    CHECK_EQ(here(7'200'000, "lsb"), "broadcasts local");
    CHECK_EQ(here(7'200'000, "lsb", nullptr, nullptr, americas), "logbook new");
    // What makes no sense finds nothing, and stops nothing.
    CHECK_EQ(here(-5, "", json("x"), json("y")), "");
    CHECK_EQ(here(14'200'000, "usb", {{"kind", 7}, {"name", {}}}, nullptr), "logbook new");
}

Press press(Key key, How how = How::press) {
    return Press::by_hand(key, how);
}

void left_alone() {
    using Shows = LeftAlone::Shows;
    stand_still();
    LeftAlone screen;
    const LeftAlone::Wishes wishes{
        .rain_min = 5, .dim_min = 2, .dark_min = 10, .slow = 1, .light = 70, .dim_to = 20};
    const auto after = [&](uint32_t seconds, bool busy = false) {
        pass(seconds * 1000);
        screen.tick(wishes, busy);
        return std::pair(screen.shows(), screen.light());
    };
    const auto is = [](Shows shows, int light) { return std::pair(shows, light); };

    CHECK(after(0) == is(Shows::screen, 70));
    CHECK(after(119) == is(Shows::screen, 70));
    CHECK(after(1) == is(Shows::screen, 20));
    CHECK(after(179) == is(Shows::screen, 20));
    CHECK(after(1) == is(Shows::rain, 20));
    CHECK(after(299) == is(Shows::rain, 20));
    CHECK(after(1) == is(Shows::dark, 0));

    // The first press only wakes it, until that button comes up again.
    CHECK(screen.wakes(press(Key::f1, How::down)));
    CHECK(screen.wakes(press(Key::f1)));
    CHECK(screen.wakes(press(Key::f1, How::up)));
    CHECK(after(0) == is(Shows::screen, 70));
    CHECK(!screen.wakes(press(Key::f1, How::down)));
    CHECK(!screen.wakes(press(Key::f1)));

    // So does a turn, for as long as it goes on.
    CHECK(after(600) == is(Shows::dark, 0));
    CHECK(screen.wakes(Turn{Knob::big, 1}));
    CHECK(screen.wakes(Turn{Knob::big, 4}));
    CHECK(!screen.wakes(Turn{Knob::outer, 1}));
    pass(500);
    CHECK(!screen.wakes(Turn{Knob::big, 1}));

    // Dimmed counts too, but not for the web page, which doesn't see that. A letter wakes it as well.
    CHECK(after(130) == is(Shows::screen, 20));
    CHECK(!screen.wakes(Press::from_page(Key::f1, How::press)));
    CHECK(after(130) == is(Shows::screen, 20));
    CHECK(screen.wakes(press(Key::f1)));
    CHECK(!screen.wakes(press(Key::f1)));
    CHECK(after(300) == is(Shows::rain, 20));
    CHECK(screen.wakes(true));
    CHECK(!screen.wakes(true));

    // Talking and the volume work at once.
    CHECK(after(300) == is(Shows::rain, 20));
    CHECK(!screen.wakes(press(Key::talk, How::down)));
    CHECK(after(0) == is(Shows::screen, 70));
    CHECK(after(300) == is(Shows::rain, 20));
    CHECK(!screen.wakes(Turn{Knob::volume, 1}));
    CHECK(after(0) == is(Shows::screen, 70));

    // What has to be seen ends it, and time begins again after it.
    CHECK(after(300) == is(Shows::rain, 20));
    CHECK(after(0, true) == is(Shows::screen, 70));
    CHECK(after(10'000, true) == is(Shows::screen, 70));
    CHECK(after(299) == is(Shows::screen, 20));
    CHECK(after(1) == is(Shows::rain, 20));

    // Dim to can't make it brighter, and 0 is never.
    LeftAlone other;
    pass(100'000'000);
    other.tick({.dim_min = 1, .light = 10, .dim_to = 50}, false);
    CHECK(other.shows() == Shows::screen && other.light() == 10);
}
}  // namespace

int main() {
    the_app_for_a_frequency();
    left_alone();
    return checks_failed();
}
