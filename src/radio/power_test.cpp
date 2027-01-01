// The antenna protection, the battery and the signal meter: numbers in, numbers out, with a clock of our own.
#include <cmath>
#include <optional>

#include "battery.hpp"
#include "check.hpp"
#include "guard.hpp"
#include "meter.hpp"

using namespace ox;
using namespace ox::radio;
using namespace std::chrono_literals;
using Time = std::chrono::steady_clock::time_point;

static const Time zero = Time(1000s);

// ---- The antenna

// A packet comes every 35 ms. Gives the time of the first change, or nothing.
static std::optional<std::chrono::milliseconds> changes(AntennaGuard& g, Time from,
                                                        std::chrono::milliseconds time, bool sending,
                                                        double watts, double swr, double set_watts) {
    for (auto at = 0ms; at < time; at += 35ms)
        if (g.reading(from + at, sending, watts, swr, set_watts)) return at;
    return {};
}

static void a_bad_antenna() {
    AntennaGuard g;
    // At first the chip can still say what it read last time, and then it jumps.
    const auto first = changes(g, zero, 2s, true, 5, 9, 5);
    if (!CHECK(first.has_value())) return;
    CHECK(*first >= 780ms && *first <= 850ms);
    CHECK_EQ(*g.most(), 2.5);
    const auto second = changes(g, zero + *first + 35ms, 2s, true, 2.5, 9, 2.5);
    CHECK(second && *second >= 250ms && *second <= 300ms);
    CHECK_EQ(*g.most(), 1.25);
    for (int i = 0; i < 100; ++i) g.reading(zero + 1500ms + i * 35ms, true, 1, 9, 1.25);
    CHECK_EQ(*g.most(), 0.5);
    CHECK(g.hopeless());  // 3.5 s, and nothing helped
    // It stays low as long as this one lasts, also when the antenna is fine at half a watt, and over a pause.
    CHECK(!g.reading(zero + 5s, true, 0.5, 1.2, 0.5));
    CHECK(!changes(g, zero + 5s, 950ms, false, 0, 0, 0.5));
    CHECK(g.most().has_value());
    CHECK(changes(g, zero + 5950ms, 100ms, false, 0, 0, 0.5).has_value());
    CHECK(!g.most() && !g.hopeless());
}

// Only one that stays very bad ends it, and nobody waits long for that.
static void no_antenna_at_all() {
    AntennaGuard none, poor, mended;
    std::optional<std::chrono::milliseconds> ended;
    for (auto at = 0ms; at < 20s; at += 35ms) {
        none.reading(zero + at, true, 1, 9, 5);
        poor.reading(zero + at, true, 1, 2.8, 5);
        mended.reading(zero + at, true, 1, at % 2s < 100ms ? 1.5 : 9, 5);
        if (none.hopeless() && !ended) ended = at;
    }
    CHECK(ended && *ended > 2500ms && *ended < 4500ms);
    CHECK_EQ(*poor.most(), 0.5);
    CHECK(!poor.hopeless());
    CHECK(!mended.hopeless());
}

static void a_good_antenna() {
    AntennaGuard g;
    for (int i = 0; i < 50; ++i) CHECK(!g.reading(zero + i * 35ms, true, 5, 2.0, 5));
    // Bad for a moment, again and again, is not bad for 300 ms.
    for (int i = 0; i < 50; ++i) CHECK(!g.reading(zero + 2s + i * 100ms, true, 5, i % 3 ? 5 : 1.5, 5));
    // Without power there is nothing to measure.
    for (int i = 0; i < 50; ++i) CHECK(!g.reading(zero + 8s + i * 35ms, true, 0, 9, 5));
}

// Dashes and dots at 18 words a minute, with nothing in between, where the chip says either that it sends 0 W
// or that it receives.
static void the_antenna_in_morse() {
    for (const bool stays_on : {true, false}) {
        AntennaGuard bad, good;
        std::optional<std::chrono::milliseconds> lowered;
        bool was_down = false;
        for (auto at = 0ms; at < 6s; at += 35ms) {
            const auto in_letter = at % 536ms;  // -. and the space after it
            const bool down = in_letter < 201ms || (in_letter >= 268ms && in_letter < 335ms);
            if (bad.reading(zero + at, down || stays_on, down ? 5 : 0, down ? 5 : 0, 5)) {
                if (!lowered) lowered = at;
                CHECK(bad.most().has_value());  // never up again between letters
            }
            // Each time the key goes up the chip reads something high for one packet.
            const bool spike = was_down && !down;
            was_down = down;
            CHECK(!good.reading(zero + at, down || spike || stays_on, down || spike ? 5 : 0,
                                spike  ? 9
                                : down ? 1.2
                                       : 0,
                                5));
        }
        CHECK(lowered && *lowered <= 1500ms);
        CHECK_EQ(*bad.most(), 0.5);
        CHECK(!good.hopeless());
    }
}

// ---- The battery

struct Bench {
    Battery b;
    Time now = zero;
    chip::Packet p;

    void run(std::chrono::seconds time, double volts, int percent, double supply = 0) {
        p.battery_volts = volts;
        p.battery_percent = percent;
        p.supply_volts = supply;
        p.external_power = supply > 9;
        for (const Time end = now + time; now < end; now += 500ms) b.reading(p, true, now);
    }
};

static void running_down() {
    Bench t;
    t.run(5s, 8.0, 80);
    CHECK(!t.b.state().steady);
    CHECK(!t.b.state().minutes_left);
    t.run(15s, 8.0, 80);
    CHECK(t.b.state().steady && t.b.state().there);
    CHECK_EQ(t.b.state().percent.value_or(-1), 80);
    const int full = t.b.state().minutes_left.value_or(-1);
    CHECK(full > 60 && full < 400);
    t.run(600s, 7.6, 40);
    CHECK(t.b.state().minutes_left.value_or(999) < full);
    CHECK(!t.b.empty());
}

// After charging with the radio off, the chip can say 0 % with a full battery.
static void stuck_at_nothing() {
    Bench t;
    t.run(20s, 8.2, 0);
    CHECK(t.b.state().percent.value_or(0) > 60);
    t.run(20s, 8.2, 2);
    CHECK(t.b.state().percent.value_or(0) > 60);
}

static void empty() {
    Bench t;
    t.run(20s, 7.5, 20);
    t.run(1s, 7.0, 5);
    CHECK(!t.b.empty());  // once can be a mistake
    t.run(2s, 7.0, 5);
    CHECK(t.b.empty());
    CHECK(t.b.state().percent.value_or(100) <= 3);
    t.run(2s, 7.1, 5);
    CHECK(t.b.empty());
    t.run(1s, 7.2, 5);
    CHECK(!t.b.empty());
    // Not at the start, where no value can be trusted, and not without a battery.
    Bench start;
    start.run(10s, 6.9, 0);
    CHECK(!start.b.empty());
    Bench none;
    none.p.no_battery = true;
    none.run(30s, 0, 0, 13.8);
    CHECK(!none.b.empty() && !none.b.state().there && !none.b.state().percent);
}

static void chargers() {
    Bench good;
    good.run(20s, 6.9, 0, 13.8);
    CHECK(!good.b.empty());  // it holds the radio up by itself
    CHECK(good.b.state().plugged_in && good.b.state().charging);
    CHECK(!good.b.state().minutes_left);
    CHECK(!good.b.runs_on_it());
    // Xiegu's own small one lets the battery run down although it is plugged in.
    Bench weak;
    weak.run(20s, 7.5, 20, 11.7);
    CHECK(!weak.b.empty());
    weak.run(5s, 6.9, 0, 11.7);
    CHECK(weak.b.empty() && weak.b.weak_charger());
    // Pulled out: at once. Put in: once it has stayed in.
    good.run(1s, 7.5, 40);
    CHECK(good.b.runs_on_it());
    good.run(2s, 7.5, 40, 13.8);
    CHECK(good.b.runs_on_it());
    good.run(5s, 7.5, 40, 13.8);
    CHECK(!good.b.runs_on_it());
    // Before anything is known the radio counts as on battery, because that is the lower limit.
    CHECK(Battery().runs_on_it());
}

static void sending_pulls_it_down() {
    Bench t;
    t.run(20s, 7.8, 60);
    const int before = t.b.state().percent.value_or(-1);
    t.p.sending = true;
    t.run(20s, 7.3, 60);
    CHECK_EQ(t.b.state().percent.value_or(-1), before);
    t.p.sending = false;
    t.run(20s, 7.4, 60);
    CHECK_EQ(t.b.state().percent.value_or(-1), before);  // it takes a while to come back
}

// Lithium cells may be warm, but not while they charge.
static void a_warm_battery() {
    Bench t;
    const auto charges_at = [&t](int celsius) {
        t.p.battery_celsius = celsius;
        t.run(1s, 7.8, 60, 13.8);
        return t.b.state().charging;
    };
    CHECK(charges_at(25));
    CHECK(charges_at(44));
    CHECK(!charges_at(45));
    CHECK(t.b.state().too_warm);
    CHECK(!charges_at(43));  // or it would go on and off all the time
    CHECK(charges_at(42));
    CHECK(charges_at(-5));
    // What the chip says itself counts as well.
    t.p.battery_too_hot = true;
    CHECK(!charges_at(43));
}

// ---- The meter and the picture

static void what_is_in_front() {
    CHECK_EQ(front_end_db({false, false, false, 100, 14'000'000}), 0.0);
    CHECK_EQ(front_end_db({true, false, false, 100, 14'000'000}), -16.0);
    CHECK_EQ(front_end_db({false, true, false, 100, 14'000'000}), 16.0);
    CHECK_EQ(front_end_db({false, true, true, 100, 14'000'000}), 28.0);
    CHECK_EQ(front_end_db({false, true, true, 100, 3'600'000}), 34.0);
    CHECK_EQ(front_end_db({false, true, true, 100, 1'900'000}), 59.0);
    CHECK_EQ(front_end_db({false, false, false, 50, 14'000'000}), 30.0);
}

static void the_meter() {
    Meter m;
    chip::Packet p;
    p.dbm = -51;                     // less the 22 every radio begins with: S9
    auto r = m.reading(p, 0, zero);  // the first at once, and then every third
    if (!CHECK(r.has_value())) return;
    CHECK_EQ(r->dbm, -73.0);
    CHECK(!m.reading(p, 0, zero));
    CHECK(!m.reading(p, 0, zero));
    CHECK(m.reading(p, 0, zero).has_value());
    const auto three = [&](Time at) {
        m.reading(p, 0, at);
        m.reading(p, 0, at);
        return *m.reading(p, 0, at);
    };
    p.dbm = -81;
    CHECK_EQ(three(zero + 100ms).peak_dbm, -73.0);
    CHECK_EQ(three(zero + 100ms).dbm, -103.0);
    CHECK_EQ(three(zero + 1600ms).peak_dbm, -103.0);
    // On another frequency the old peak says nothing.
    p.dbm = -21;
    three(zero + 2s);
    p.dbm = -81;
    m.moved();
    CHECK_EQ(m.reading(p, 0, zero + 2100ms)->peak_dbm, -103.0);
    CHECK_EQ(three(zero + 2100ms).peak_dbm, -103.0);
}

// A signal stays where it is and as strong as it is, at every zoom.
static void the_picture() {
    for (const int zoom : {1, 2, 4, 8, 16, 32}) {
        chip::Packet p;
        p.spectrum.fill(0);
        const double width = 384'000.0 / (1 << chip_span(zoom)) / 512;
        p.spectrum[256 + 6] = 126 - 73;  // 6 points above the dial
        const Picture pic = picture(p, 14'200'000, zoom, 0);
        size_t top = 0;
        for (size_t i = 0; i < pic.db.size(); ++i)
            if (pic.db[i] > pic.db[top]) top = i;
        const double at = pic.centre_hz - pic.span_hz / 2 + static_cast<double>(top) * pic.span_hz / 511;
        CHECK(std::abs(at - (14'200'000 + 6 * width)) <= width);
        CHECK(std::abs(pic.span_hz - 384'000.0 / zoom) < 384'000.0 / zoom / 100);
    }
}

static void a_hot_transmitter() {
    HeatGuard g;
    CHECK(!g.reading(zero, false) && !g.hot());
    CHECK(g.reading(zero + 1s, true) && g.hot());
    // Ten times a second on and off, for a minute, is one warning.
    for (auto at = 1100ms; at < 61s; at += 100ms) CHECK(!g.reading(zero + at, at % 200ms == 0ms));
    CHECK(g.hot());
    CHECK(!g.reading(zero + 90s, false) && g.hot());
    CHECK(g.reading(zero + 91s, false) && !g.hot());
    CHECK(!g.reading(zero + 92s, false));
    CHECK(g.reading(zero + 93s, true) && g.hot());
}

int main() {
    a_hot_transmitter();
    a_bad_antenna();
    a_good_antenna();
    no_antenna_at_all();
    the_antenna_in_morse();
    running_down();
    stuck_at_nothing();
    empty();
    chargers();
    sending_pulls_it_down();
    a_warm_battery();
    what_is_in_front();
    the_meter();
    the_picture();
    return checks_failed();
}
