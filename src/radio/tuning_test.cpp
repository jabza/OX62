// Where the radio is tuned: what a person does, and what a borrower lays over it.
#include "tuning.hpp"

#include "check.hpp"
#include "common/bus.hpp"

using namespace ox;
using namespace ox::radio;
using namespace std::chrono_literals;
using Who = Tuning::Who;

static const auto zero = std::chrono::steady_clock::time_point(1000s);

struct Radio {
    Options options;
    Tuning t{options};
    void tune(int64_t hz, std::optional<Mode> mode = {}) { t.tune(Who::person, hz, mode); }
    std::string mode() const { return mode_name(t.mode()); }
    void set(const std::string& name, const json& value) { options.values[name] = value; }
};

template <class Fn>
static bool refuses(Fn fn) {
    try {
        fn();
    } catch (const Refused&) {
        return true;
    }
    return false;
}

static void the_usual_mode() {
    Radio r;
    r.tune(14'020'000);
    CHECK_EQ(r.mode(), "cw");
    r.tune(14'250'000);
    CHECK_EQ(r.mode(), "usb");
    r.t.set_mode(Who::person, Mode::am);
    r.tune(14'260'000);
    CHECK_EQ(r.mode(), "am");  // yours stays until the next part
    r.tune(14'020'000);
    CHECK_EQ(r.mode(), "cw");
    r.tune(7'150'000);
    CHECK_EQ(r.mode(), "lsb");
    r.tune(98'500'000);
    CHECK_EQ(r.mode(), "wfm");
    r.tune(121'500'000);
    CHECK_EQ(r.mode(), "am");
    r.tune(14'250'000, Mode::cw);
    CHECK_EQ(r.mode(), "cw");
    r.tune(14'251'000);
    CHECK_EQ(r.mode(), "cw");
    // FM radio's mode doesn't work anywhere else.
    CHECK(refuses([&] { r.tune(14'250'000, Mode::wfm); }));
    CHECK(refuses([&] { r.t.set_mode(Who::person, Mode::wfm); }));
}

static void what_it_cant_tune() {
    Radio r;
    r.tune(14'200'000);
    for (const int64_t hz : {int64_t{-1}, int64_t{0}, int64_t{99'999}, int64_t{55'000'001},
                             int64_t{87'499'999}, int64_t{137'000'001}, int64_t{10'000'000'000'000}})
        CHECK(refuses([&] { r.tune(hz); }));
    CHECK_EQ(r.t.hz(), 14'200'000);
    for (const int64_t hz : {100'000, 55'000'000, 87'500'000, 137'000'000}) r.tune(hz);
    CHECK_EQ(r.t.hz(), 137'000'000);
}

static void the_big_knob() {
    Radio r;
    r.set("radio.step_voice_hz", 1000);
    r.tune(14'212'345);
    r.t.nudge(Who::person, 1, false, zero);
    CHECK_EQ(r.t.hz(), 14'213'000);  // the next whole step
    r.tune(14'212'345);
    r.t.nudge(Who::person, -1, false, zero);
    CHECK_EQ(r.t.hz(), 14'212'000);
    r.t.nudge(Who::person, -3, false, zero);
    CHECK_EQ(r.t.hz(), 14'209'000);
    // Slowly turned a click is a step, also when it may go faster. Quickly turned it's more, and never too
    // many.
    r.t.nudge(Who::person, 1, true, zero + 1s);
    CHECK_EQ(r.t.hz(), 14'210'000);
    r.t.nudge(Who::person, 1, true, zero + 1005ms);
    CHECK(r.t.hz() > 14'211'000 && r.t.hz() <= 14'216'000);
    const int64_t before = r.t.hz();
    r.set("radio.speed_up", "off");
    r.t.nudge(Who::person, 1, true, zero + 1010ms);
    CHECK_EQ(r.t.hz(), before + 1000);
    r.t.nudge(Who::person, 0, true, zero + 1015ms);
    CHECK_EQ(r.t.hz(), before + 1000);
}

static void the_ends_and_the_gap() {
    Radio r;
    r.tune(54'999'000, Mode::usb);
    r.t.nudge(Who::person, 3, false, zero);
    CHECK_EQ(r.t.hz(), 87'500'000);
    r.t.nudge(Who::person, -1, false, zero);
    CHECK_EQ(r.t.hz(), 55'000'000);
    r.tune(100'000, Mode::am);
    r.t.nudge(Who::person, -5, false, zero);
    CHECK_EQ(r.t.hz(), 100'000);
    r.tune(137'000'000, Mode::am);
    r.t.nudge(Who::person, std::numeric_limits<int>::max(), true, zero);
    CHECK_EQ(r.t.hz(), 137'000'000);
}

static void steps() {
    Radio r;
    r.set("radio.step_voice_hz", 1000);
    r.set("radio.step_morse_hz", 10);
    r.tune(14'200'000);
    CHECK_EQ(r.t.step_hz(), 1000);
    CHECK_EQ(r.t.step_name(), "radio.step_voice_hz");
    CHECK_EQ(r.t.next_step(1), 5000);
    CHECK_EQ(r.t.next_step(-1), 500);
    r.tune(14'020'000);
    CHECK_EQ(r.t.step_hz(), 10);
    CHECK_EQ(r.t.next_step(-1), 100'000);  // and round
    r.tune(121'500'000);
    CHECK_EQ(r.t.step_name(), "radio.step_airband_hz");
}

static void bands_remember() {
    Radio r;
    r.t.go_to_band(Who::person, "20m");
    r.tune(14'205'000);
    r.t.set_mode(Who::person, Mode::am);
    r.t.next_band(Who::person, 1);
    CHECK_EQ(r.t.band()->name, "17m");
    r.tune(18'130'000);
    r.t.next_band(Who::person, -1);
    CHECK_EQ(r.t.hz(), 14'205'000);
    CHECK_EQ(r.mode(), "am");
    // Leaving a VFO counts as well.
    r.t.tune(Who::person, 7'150'000, Mode::lsb, 1);
    r.t.use_vfo(Who::person, 1);
    r.t.use_vfo(Who::person, 0);
    r.t.go_to_band(Who::person, "40m");
    CHECK_EQ(r.t.hz(), 7'150'000);
    CHECK(refuses([&] { r.t.go_to_band(Who::person, "19 bananas"); }));

    // All the way round, both ways, on both kinds of buttons, without standing still.
    for (const char* kind : {"ham", "all"}) {
        r.set("radio.band_buttons", kind);
        for (const int by : {1, -1}) {
            r.t.go_to_band(Who::person, "20m");
            size_t stops = 0;
            do {
                const Band* before = r.t.band();
                r.t.next_band(Who::person, by);
                CHECK(r.t.band() != before);
            } while (r.t.band() && r.t.band()->key() != "20m" && ++stops < 100);
            CHECK(stops >= 9 && stops < 100);
        }
    }
}

static void rit_is_for_one_station() {
    Radio r;
    r.tune(14'200'000);
    r.t.rit(-120);
    CHECK_EQ(r.t.rit_hz(), -120);
    r.tune(14'200'000);
    CHECK_EQ(r.t.rit_hz(), -120);
    r.t.nudge(Who::person, 1, false, zero);
    CHECK_EQ(r.t.rit_hz(), 0);
    r.t.rit(99'999);
    CHECK_EQ(r.t.rit_hz(), 1500);
}

static void filters() {
    Radio r;
    r.tune(14'200'000);
    r.t.set_edges(Who::person, {300, 2200});
    CHECK_EQ(r.t.preset(), 0);
    r.t.set_mode(Who::person, Mode::cw);
    CHECK_EQ(r.t.preset(), 1);
    CHECK((r.t.edges() == Edges{-250, 250}));
    CHECK((chip_edges(r.t.edges(), Group::morse, 700) == Edges{450, 950}));
    r.t.set_mode(Who::person, Mode::lsb);  // the same group as USB
    CHECK((r.t.edges() == Edges{300, 2200}));
    r.set("filter.voice.2.low_hz", 150);
    r.set("filter.voice.2.high_hz", 2850);
    r.t.set_preset(Who::person, 2);
    CHECK((r.t.edges() == Edges{150, 2850}));
    CHECK(refuses([&] { r.t.set_preset(Who::person, 4); }));
    CHECK(refuses([&] { r.t.set_edges(Who::person, {2000, 300}); }));
    // Whatever is asked, it's a filter the chip has.
    const int big = std::numeric_limits<int>::max(), small = std::numeric_limits<int>::min();
    for (const Mode m : {Mode::usb, Mode::cw, Mode::am, Mode::fm, Mode::usb_d}) {
        r.t.set_mode(Who::person, m);
        r.t.set_edges(Who::person, {small, big});
        CHECK(r.t.edges().high_hz - r.t.edges().low_hz <= 16'000);
        r.t.set_edges(Who::person, {big - 1, big});
        CHECK(r.t.edges().high_hz - r.t.edges().low_hz >= 50);
        CHECK(r.t.edges().high_hz <= 8000);
    }
}

// ---- Borrowing

static void giving_back() {
    Radio r;
    r.tune(14'205'000, Mode::usb);
    r.t.rit(50);
    r.t.set_edges(Who::person, {300, 2200});
    const Place mine = r.t.place;
    r.t.lend({});
    CHECK_EQ(r.t.hz(), 14'205'000);
    r.t.tune(Who::borrower, 9'650'000, Mode::am);
    r.t.set_preset(Who::borrower, 3);
    CHECK_EQ(r.t.hz(), 9'650'000);
    CHECK(r.t.moved_by_borrower());
    CHECK_EQ(r.t.rit_hz(), 0);
    CHECK(refuses([&] { r.t.rit(10); }));
    CHECK(r.t.place == mine);  // so nothing of it is ever kept
    r.t.give_back(false);
    CHECK_EQ(r.t.hz(), 14'205'000);
    CHECK_EQ(r.mode(), "usb");
    CHECK_EQ(r.t.rit_hz(), 50);
    CHECK((r.t.edges() == Edges{300, 2200}));
}

static void on_the_other_vfo() {
    Radio r;
    r.tune(14'205'000);
    r.t.tune(Who::person, 7'100'000, Mode::lsb, 1);
    r.t.lend(1);
    CHECK_EQ(r.t.vfo(), 1);
    r.t.tune(Who::borrower, 5'505'000);
    CHECK(refuses([&] { r.t.tune(Who::borrower, 5'505'000, {}, 0); }));
    r.t.give_back(false);
    CHECK_EQ(r.t.vfo(), 0);
    CHECK_EQ(r.t.hz(), 14'205'000);
    CHECK_EQ(r.t.place.vfos[1].hz, 7'100'000);
    // Staying is on the person's own VFO.
    r.t.lend(1);
    r.t.tune(Who::borrower, 9'650'000, Mode::am);
    r.t.give_back(true);
    CHECK_EQ(r.t.vfo(), 0);
    CHECK_EQ(r.t.hz(), 9'650'000);
    CHECK_EQ(r.t.place.vfos[1].hz, 7'100'000);
}

// A person who tunes while an app has the radio: from then on it's the person's place.
static void a_person_meanwhile() {
    Radio r;
    r.tune(14'205'000);
    r.t.lend({});
    r.t.tune(Who::borrower, 14'074'000, Mode::usb_d);
    r.t.nudge(Who::person, 1, false, zero);
    const int64_t there = r.t.hz();
    CHECK(there > 14'074'000);
    r.t.give_back(false);
    CHECK_EQ(r.t.hz(), there);
}

static void transverters() {
    Radio r;
    r.set("transverter.1.on", true);
    r.set("transverter.1.from_hz", 144'000'000);
    r.set("transverter.1.to_hz", 146'000'000);
    r.set("transverter.1.shift_hz", 116'000'000);
    r.set("transverter.1.max_watts", 0.5);
    r.tune(144'300'000);
    CHECK_EQ(r.t.hz(), 144'300'000);
    CHECK_EQ(r.t.chip_hz(r.t.hz()), 28'300'000);
    CHECK_EQ(r.t.transverter(r.t.hz())->max_watts, 0.5);
    r.set("transverter.1.shift_hz", 50'000'000);  // which would need 94 MHz
    CHECK(refuses([&] { r.tune(144'400'000); }));
    r.set("transverter.1.on", false);
    CHECK(refuses([&] { r.tune(144'400'000); }));
}

// ---- What Settings keeps

static void kept() {
    Radio r;
    r.tune(14'205'000);
    r.t.tune(Who::person, 7'100'000, Mode::cw_r, 1);
    r.t.set_edges(Who::person, {300, 2200});
    r.t.next_band(Who::person, 1);
    r.t.place.atu[568] = 0x10305;
    r.t.place.chip_bands = chip::BandSwitches{1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0};
    CHECK(place_from(json::parse(to_json(r.t.place).dump())) == r.t.place);
    CHECK(place_from(to_json(Place{})) == Place{});

    // A card can hold anything.
    for (const char* text :
         {"null", "[]", "\"x\"", "{}", "{\"vfo\":3,\"vfos\":[],\"bands\":7,\"filters\":null,\"atu\":[1,2]}",
          "{\"vfos\":{\"A\":{\"hz\":-5,\"mode\":\"usb\"},\"B\":{\"hz\":7100000,\"mode\":\"nothing\"}}}",
          "{\"vfos\":{\"A\":{\"hz\":1e300,\"mode\":\"usb\"}},\"chip_bands\":[1,2,3]}",
          "{\"atu\":{\"99999999999999999999999\":1,\"x\":2,\"\":3},\"filters\":{\"voice\":{\"preset\":9}}"
          "}"}) {
        const Place p = place_from(json::parse(text));
        CHECK_EQ(p.vfos[0].hz, 14'200'000);
        CHECK(p.filters.empty() && !p.chip_bands);
    }
}

// ---- With a WR12

static void with_a_wr12() {
    Radio r;
    CHECK(refuses([&] { r.tune(145'500'000); }));
    CHECK(refuses([&] { r.tune(70'000'000); }));
    r.t.next_band(Who::person, 1);
    r.tune(14'200'000);
    r.t.wr12 = true;
    r.tune(145'500'000);
    CHECK_EQ(r.mode(), "fm");
    CHECK_EQ(r.t.chip_hz(r.t.hz()), 5'060'000);
    CHECK(r.t.on_wr12(r.t.hz()) && r.t.band()->name == "2m");
    CHECK(refuses([&] { r.tune(1'000'000'001); }));
    // What the radio hears by itself stays its own.
    for (const int64_t hz : {54'500'000, 98'000'000, 121'500'000}) {
        r.tune(hz);
        CHECK(!r.t.on_wr12(hz) && r.t.chip_hz(hz) == hz);
    }
    r.tune(1'000'000'000);
    r.t.nudge(Who::person, 1, false, zero);
    CHECK_EQ(r.t.hz(), 1'000'000'000);
    // Nothing to jump over any more.
    r.tune(54'999'000);
    r.set("radio.step_fm_hz", 12'500);
    r.t.set_mode(Who::person, Mode::fm);
    r.t.nudge(Who::person, 1, false, zero + 1s);
    CHECK_EQ(r.t.hz(), 55'000'000);
    r.t.nudge(Who::person, 1, false, zero + 2s);
    CHECK_EQ(r.t.hz(), 55'012'500);
    // FM radio is for its own band.
    CHECK(refuses([&] { r.tune(145'500'000, Mode::wfm); }));
    r.tune(98'000'000);
    r.tune(150'000'000);
    CHECK_EQ(r.mode(), "fm");

    // BAND goes there in order of frequency, and comes round.
    r.tune(50'150'000);
    std::string seen;
    for (int i = 0; i < 7; ++i) {
        r.t.next_band(Who::person, 1);
        seen += r.t.band()->name + " ";
    }
    CHECK_EQ(seen, "4m fm airband 2m 70cm 160m 80m ");
    r.t.go_to_band(Who::person, "70cm");
    CHECK_EQ(r.t.hz(), 433'500'000);
}

static void the_wr12_goes() {
    Radio r;
    r.t.wr12 = true;
    r.tune(14'205'000);
    r.tune(145'500'000);
    r.tune(433'500'000);
    r.t.tune(Who::person, 7'090'000, Mode::lsb, 1);
    // What is kept says it too, so that switching off up there doesn't lose it.
    CHECK(place_from(json::parse(to_json(r.t.place).dump())) == r.t.place);
    r.t.wr12 = false;
    r.t.leave_wr12();
    CHECK_EQ(r.t.hz(), 14'205'000);
    CHECK_EQ(r.mode(), "usb");
    CHECK_EQ(r.t.place.vfos[1].hz, 7'090'000);
    CHECK(refuses([&] { r.t.go_to_band(Who::person, "2m"); }));

    // Both VFOs, one from the other.
    r.t.wr12 = true;
    r.tune(145'500'000);
    r.t.copy_vfo();
    r.t.leave_wr12();
    CHECK_EQ(r.t.hz(), 14'205'000);
    CHECK_EQ(r.t.place.vfos[1].hz, 7'090'000);

    // A borrower is put back on the person's own place, and that one stays.
    r.t.lend(0);
    r.t.tune(Who::borrower, 145'500'000);
    CHECK(r.t.on_wr12(r.t.hz()));
    r.t.leave_wr12();
    CHECK_EQ(r.t.hz(), 14'205'000);
    r.t.give_back(false);
    CHECK_EQ(r.t.hz(), 14'205'000);
}

// Who has a box for 2 m sends with it as well, so that one goes first.
static void a_wr12_and_a_transverter() {
    Radio r;
    r.t.wr12 = true;
    r.set("transverter.1.on", true);
    r.set("transverter.1.from_hz", 144'000'000);
    r.set("transverter.1.to_hz", 146'000'000);
    r.set("transverter.1.shift_hz", 116'000'000);
    r.tune(144'300'000);
    CHECK_EQ(r.t.ranges().size(), 1u);
    r.t.wr12 = false;
    CHECK(r.t.ranges() ==
          (std::vector<Range>{{100'000, 55'000'000}, {87'500'000, 137'000'000}, {144'000'000, 146'000'000}}));
    r.t.wr12 = true;
    CHECK(!r.t.on_wr12(144'300'000));
    CHECK_EQ(r.t.chip_hz(144'300'000), 28'300'000);
    CHECK(r.t.on_wr12(433'500'000));
}

int main() {
    the_usual_mode();
    what_it_cant_tune();
    the_big_knob();
    the_ends_and_the_gap();
    steps();
    bands_remember();
    rit_is_for_one_station();
    filters();
    giving_back();
    on_the_other_vfo();
    a_person_meanwhile();
    transverters();
    kept();
    with_a_wr12();
    the_wr12_goes();
    a_wr12_and_a_transverter();
    return checks_failed();
}
