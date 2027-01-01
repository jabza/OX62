#include "bands.hpp"

#include "check.hpp"

using namespace ox;

static std::string usual(int64_t hz, int region) {
    const Part* p = part_at(hz, region);
    return p ? mode_name(usual_mode(*p)) : "none";
}

static std::string name_at(int64_t hz, int region) {
    const Band* b = band_at(hz, region);
    return b ? b->name : "none";
}

static void tables() {
    for (int region = 1; region <= 3; ++region) {
        int64_t end = 0;
        for (const Part& p : ham_plan(region)) {
            CHECK(p.from_hz >= end && p.to_hz > p.from_hz);
            CHECK(in_ham_band(p.from_hz) && in_ham_band(p.to_hz - 1));
            // Everything the plan calls ham is shown as a ham band.
            const Band* band = band_at(p.from_hz, region);
            CHECK(band && band->kind == Use::phone && p.to_hz - 1 < band->to_hz);
            end = p.to_hz;
        }
        end = 0;
        for (const Band& b : bands(region)) {
            CHECK(b.from_hz >= end && b.to_hz > b.from_hz);
            CHECK(b.start_hz >= b.from_hz && b.start_hz < b.to_hz);
            CHECK(b.kind != Use::phone || in_ham_band(b.start_hz));
            end = b.to_hz;
        }
    }
}

static void the_transmit_list() {
    CHECK(in_ham_band(14'000'000) && in_ham_band(14'350'000));
    CHECK(!in_ham_band(13'999'999) && !in_ham_band(14'350'001));
    CHECK(!in_ham_band(0) && !in_ham_band(-7'100'000) && !in_ham_band(93'500'000) &&
          !in_ham_band(118'000'000));
    // Channel 9 of CB, a broadcast band and the aircraft emergency frequency.
    CHECK(!in_ham_band(27'065'000) && !in_ham_band(9'500'000) && !in_ham_band(121'500'000));
}

static void usual_modes() {
    CHECK_EQ(usual(7'025'000, 1), "cw");
    CHECK_EQ(usual(7'074'000, 1), "lsb");
    CHECK_EQ(usual(14'074'000, 1), "usb");
    CHECK_EQ(usual(5'360'000, 1), "usb");
    CHECK_EQ(usual(14'100'000, 2), "cw");
    CHECK_EQ(usual(7'250'000, 1), "am");
    CHECK_EQ(usual(7'250'000, 2), "lsb");
    CHECK_EQ(usual(3'950'000, 3), "am");
    CHECK_EQ(usual(93'500'000, 1), "wfm");
    CHECK_EQ(usual(118'000'000, 1), "am");
    CHECK_EQ(usual(1'089'000, 1), "am");
    CHECK_EQ(usual(8'000'000, 1), "none");
}

static void only_at_the_border() {
    UsualMode u;
    u.moved(14'060'000, 1);
    CHECK(!u.tuned(14'069'999, 1));
    CHECK(u.tuned(14'070'000, 1) == Mode::usb);
    CHECK(!u.tuned(14'080'000, 1));
    CHECK(u.tuned(14'069'990, 1) == Mode::cw);

    u.moved(7'010'000, 1);
    CHECK(!u.tuned(6'999'000, 1));  // off the end of the band
    CHECK(!u.tuned(7'000'500, 1));  // and back: a mode picked by hand stays
}

static void names() {
    CHECK_EQ(name_at(14'250'000, 1), "20m");
    CHECK_EQ(name_at(7'250'000, 1), "41m");
    CHECK_EQ(name_at(7'250'000, 2), "40m");
    CHECK_EQ(name_at(3'950'000, 1), "75m");
    CHECK_EQ(name_at(3'950'000, 2), "80m");
    CHECK_EQ(name_at(87'500'000, 1), "fm");
    CHECK_EQ(name_at(136'990'000, 1), "airband");
    CHECK_EQ(name_at(8'000'000, 1), "none");
    CHECK(band_at(18'950'000, 1)->key() != band_at(21'200'000, 1)->key());
    CHECK_EQ(band_title(14'250'000, 1), "20m");
    CHECK_EQ(band_title(198'000, 1), "Long wave");
    CHECK_EQ(band_title(95'000'000, 1), "FM");
    CHECK_EQ(band_title(120'000'000, 1), "Airband");
    CHECK_EQ(band_title(8'000'000, 1), "");
}

static void buttons() {
    std::string ham, all;
    for (const Band& b : bands(1)) {
        if (b.ham_button) ham += b.name + " ";
        if (b.all_button) all += b.name + " ";
    }
    CHECK_EQ(ham, "160m 80m 40m 30m 20m 17m 15m 12m 10m 6m fm airband ");
    CHECK_EQ(
        all,
        "medium_wave 160m 120m 90m 80m 75m 60m 49m 40m 41m 31m 30m 25m 22m 20m 19m 16m 17m 15m 15m 13m 12m "
        "11m 10m 6m fm airband ");
}

// They are only for listening: the list of what the radio may send on knows nothing of them.
static void with_a_wr12() {
    for (int region = 1; region <= 3; ++region) {
        int64_t end = 137'000'000;
        for (const Band& b : wr12_bands(region)) {
            CHECK(b.from_hz >= (b.name == "4m" ? 55'000'000 : end) && b.to_hz <= 1'000'000'001);
            CHECK(b.start_hz >= b.from_hz && b.start_hz < b.to_hz && b.ham_button && b.all_button);
            CHECK(!in_ham_band(b.from_hz) && !in_ham_band(b.start_hz) && !in_ham_band(b.to_hz - 1));
            CHECK_EQ(usual(b.start_hz, region), "fm");
            CHECK_EQ(name_at(b.start_hz, region), b.name);
            if (b.name != "4m") end = b.to_hz;
        }
    }
    CHECK_EQ(usual(156'800'000, 1), "fm");
    CHECK_EQ(usual(54'500'000, 1), "none");
    CHECK_EQ(name_at(222'500'000, 1), "none");
}

int main() {
    for (const char* name : {"lsb", "usb", "lsb-d", "usb-d", "cw", "cw-r", "am", "sam", "fm", "wfm"}) {
        const auto mode = mode_from(name);
        if (CHECK(mode.has_value())) CHECK_EQ(std::string(mode_name(*mode)), name);
    }
    CHECK(!mode_from("USB") && !mode_from(""));
    tables();
    the_transmit_list();
    usual_modes();
    only_at_the_border();
    names();
    buttons();
    with_a_wr12();
    return checks_failed();
}
