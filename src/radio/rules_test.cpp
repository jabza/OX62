// Whether the radio may transmit, where, how much and how long. Each rule alone.
#include "rules.hpp"

#include <cmath>

#include "check.hpp"
#include "chip/fake_chip.hpp"

using namespace ox;
using namespace ox::radio;

// On 14.2 MHz with sending allowed.
static Situation fine(int64_t hz = 14'200'000, Mode mode = Mode::usb) {
    Situation s;
    s.rx_only = false;
    s.hz = s.chip_hz = hz;
    s.mode = mode;
    return s;
}
static Situation anywhere(int64_t hz, Mode mode = Mode::usb) {
    Situation s = fine(hz, mode);
    s.anywhere = true;
    return s;
}

static bool refused(const Situation& s) {
    return why_not(s).has_value();
}

static void where() {
    CHECK(!refused(fine()));
    CHECK(refused(Situation{}));  // what nobody has said anything about is RX only
    Situation rx = anywhere(14'200'000);
    rx.rx_only = true;
    CHECK(refused(rx));
    Situation other = anywhere(14'200'000);
    other.other_radio = true;
    CHECK(refused(other));
    Power five;
    five.wanted = 5;
    CHECK_EQ(watts(other, five), 0.0);
    for (const char* ours : {"1.0.8", "1.0.10", ""}) CHECK(!of_another_radio(ours));
    for (const char* theirs : {"1.1.9", "1.10.1", "2.0"}) CHECK(of_another_radio(theirs));
    for (const int64_t hz : {1'800'000, 7'000'000, 14'350'000, 5'270'000, 50'100'000})
        CHECK(!refused(fine(hz)));
    for (const int64_t hz : {6'999'999, 14'350'001, 9'650'000, 27'555'000, 100'000}) {
        CHECK(refused(fine(hz)));
        CHECK(!refused(anywhere(hz)));
    }
    // Never, whatever is set.
    for (const int64_t hz :
         {87'500'000, 98'000'000, 108'000'000, 121'500'000, 137'000'000, 55'000'001, 99'999})
        CHECK(refused(anywhere(hz)));
    CHECK(refused(anywhere(14'200'000, Mode::wfm)));
}

static void only_listening() {
    Situation s = anywhere(14'200'000);
    s.receive_only = true;
    CHECK(refused(s));
    CHECK(!s.tone_only());  // that is only about the key
    s.mode = Mode::cw;
    CHECK(s.tone_only());
    Situation trainer = fine(14'020'000, Mode::cw);
    CHECK(!trainer.tone_only());
    trainer.trainer = true;
    CHECK(trainer.tone_only() && refused(trainer));
    trainer.mode = Mode::usb;
    CHECK(!refused(trainer));  // the trainer is about Morse only
}

static void with_a_transverter() {
    Situation s = fine(144'300'000);
    s.chip_hz = 28'300'000;
    CHECK(refused(s));
    s.transverter = true;
    CHECK(!refused(s));
    s.chip_hz = 60'000'000;  // its shift is wrong
    CHECK(refused(s));
    s.chip_hz = 28'300'000;
    s.rx_only = true;
    CHECK(refused(s));
}

// The chip's own table is all that stops the hand microphone and the key.
static void the_chips_table() {
    chip::BandSwitches factory;
    factory.fill(1);
    factory[3] = 0;  // this one came without 30 m
    const auto ranges = chip::ranges_of(chip::a_block());
    const auto table = [&](const Situation& s) { return band_table(s, factory, ranges); };
    const chip::BandTable as_it_came{false, factory};

    Situation rx = anywhere(5'270'000);
    rx.rx_only = true;
    CHECK(table(rx) == chip::BandTable{});
    CHECK(table(fine()) == as_it_came);
    CHECK(table(fine(9'650'000)) == as_it_came);
    CHECK(table(fine(5'270'000)).open);   // a ham band the chip doesn't have
    CHECK(table(fine(10'120'000)).open);  // and one that is off in it
    CHECK(table(anywhere(9'650'000)).open);
    // Open would let the hand microphone send there.
    for (const int64_t hz : {98'000'000, 125'000'000}) CHECK(table(anywhere(hz)) == as_it_came);
    Situation practice = anywhere(9'650'000, Mode::cw);
    practice.receive_only = true;
    CHECK(table(practice) == as_it_came);
    Situation x6100 = anywhere(9'650'000);
    x6100.other_radio = true;
    CHECK(table(x6100) == as_it_came);
    Situation box = fine(144'300'000);
    box.transverter = true;
    box.chip_hz = 30'300'000;
    CHECK(table(box).open);
}

static void how_much() {
    Power p;
    p.wanted = 5;
    CHECK_EQ(watts(fine(), p), 5.0);
    p.wanted = 100;
    CHECK_EQ(watts(fine(), p), 8.0);
    p.on_battery = true;
    CHECK_EQ(watts(fine(), p), 5.0);
    p.max = 3;
    CHECK_EQ(watts(fine(), p), 3.0);
    p.digital_max = 2;
    CHECK_EQ(watts(fine(), p), 3.0);
    p.digital = true;
    CHECK_EQ(watts(fine(), p), 2.0);
    p.transverter = 0.5;
    CHECK_EQ(watts(fine(), p), 0.5);
    p.transverter.reset();
    p.protection = 0.7;
    CHECK_EQ(watts(fine(), p), 0.7);
    // Where nothing may be sent there is no power either, for whatever the chip keys by itself.
    CHECK_EQ(watts(fine(9'650'000), p), 0.0);
    CHECK_EQ(watts(Situation{}, p), 0.0);
    Situation practice = fine(14'020'000, Mode::cw);
    practice.receive_only = true;
    CHECK_EQ(watts(practice, p), 0.0);
    for (const double wrong : {-5.0, std::nan(""), -std::numeric_limits<double>::infinity()}) {
        Power q;
        q.wanted = wrong;
        const double w = watts(fine(), q);
        CHECK(w >= 0 && w <= 8);
    }
}

static void how_long() {
    using std::chrono::seconds;
    const auto at_radio = limits(false, false, 0, 0);
    CHECK(at_radio.hold == Millis(1000) && !at_radio.most);
    // Whoever hangs is off the air within a second, whatever it asked for.
    for (const int hold_ms : {-5, 1000, 5000, 1'000'000})
        CHECK(limits(false, false, hold_ms, 30).hold == Millis(1000));
    CHECK(limits(false, false, 500, 30).hold == Millis(500));
    CHECK(limits(false, false, 1, 30).hold == Millis(100));
    CHECK(limits(false, false, 1000, 30).most == seconds(30));
    // The page has to hold, within a second, and never longer than 3 minutes, whatever it asks for.
    for (const int hold_ms : {0, -5, 5000, 1'000'000})
        CHECK(*limits(true, true, hold_ms, 0).hold < seconds(1));
    CHECK(limits(true, true, 300, 0).hold == Millis(300));
    for (const double s : {0.0, -1.0, 181.0, 1e300}) CHECK(limits(true, true, 0, s).most == seconds(180));
    CHECK(limits(true, true, 0, 20).most == seconds(20));
    // A message for the page is held by the service that plays it.
    CHECK(limits(true, false, 0, 0).hold == Millis(1000));
    CHECK(limits(true, false, 0, 0).most == seconds(180));
    CHECK(same_band(28'000'000, 29'700'000));
    CHECK(same_band(14'349'000, 14'351'000));  // with TX allowed anywhere, nothing changes at the edge
    CHECK(!same_band(14'200'000, 7'100'000));
    CHECK(!same_band(28'300'000, 144'300'000));
    CHECK(!same_band(9'650'000, 11'900'000));

    // The tuner ends by itself, but one that is broken may not go on for ever.
    CHECK(limits(false, false, 0, 0, true).most == seconds(20));
    CHECK(limits(false, false, 0, 5, true).most == seconds(5));
    CHECK(limits(true, true, 0, 0, true).most == seconds(20));
    CHECK(!limits(false, false, 0, 0, true).hold);
    CHECK(limits(true, true, 0, 0, true).hold < seconds(1));
}

// With one in the antenna line that may not have let go, every road is shut, and also those Linux isn't asked
// on.
static void with_a_wr12() {
    const chip::BandSwitches factory{1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0};
    const auto table = [&](const Situation& s) { return band_table(s, factory, {}); };
    Power p;
    p.wanted = 8;
    for (const auto& ok : {fine(), fine(5'270'000), anywhere(9'650'000), fine(14'020'000, Mode::cw)}) {
        Situation s = ok;
        CHECK(!refused(s) && !s.shut() && table(s) != chip::BandTable{});
        s.wr12 = "Because.";
        CHECK(s.shut() && refused(s));
        CHECK_EQ(why_not(s).value_or(""), "Because.");
        CHECK(table(s) == chip::BandTable{});
        CHECK_EQ(watts(s, p), 0.0);
        s.trainer = true;
        CHECK(table(s) == chip::BandTable{});
    }
    // And up there it isn't for sending even if nobody said anything about a WR12.
    for (const int64_t hz : {70'450'000, 145'500'000, 433'500'000, 1'000'000'000}) {
        CHECK(refused(anywhere(hz, Mode::fm)));
        CHECK_EQ(watts(anywhere(hz, Mode::fm), p), 0.0);
    }
}

int main() {
    where();
    only_listening();
    with_a_transverter();
    the_chips_table();
    how_much();
    how_long();
    with_a_wr12();
    return checks_failed();
}
