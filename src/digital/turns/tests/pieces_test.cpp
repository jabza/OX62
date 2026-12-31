// The small parts that need no decoder: cutting turns, sound at another speed, a free place, who is on the
// mark, the beacon's turns and its message, where the modes are used.
#include <cmath>
#include <map>

#include "check.hpp"
#include "until.hpp"
#include "digital/turns/beacon.hpp"
#include "digital/turns/neighbours.hpp"
#include "digital/turns/places.hpp"
#include "digital/turns/quiet.hpp"
#include "digital/turns/stretch.hpp"
#include "digital/turns/turn_cutter.hpp"

using namespace ox::digital;
using ox::Loop;

namespace {
constexpr double day = 20'820 * 86400.0;

std::vector<float> tone(double hz, double from_s, double s, double level = 0.1) {
    std::vector<float> t(static_cast<size_t>(std::lround(s * rate)));
    for (size_t i = 0; i < t.size(); ++i)
        t[i] = static_cast<float>(level * std::sin(2 * M_PI * hz * (from_s + static_cast<double>(i) / rate)));
    return t;
}

// ---- Cutting

struct Cut {
    std::vector<std::string> said;
    std::vector<float> sound;
    TurnCutter cutter{15, 14.4,
                      {[this](const Turn& t) {
                           sound.clear();
                           said.push_back("begins " + std::to_string(std::lround(t.begins - day)));
                       },
                       [this](std::span<const float> s) { sound.insert(sound.end(), s.begin(), s.end()); },
                       [this] { said.push_back("ends " + std::to_string(sound.size())); }}};
    // The samples count on from the beginning of the day.
    void hear(double from_s, double s, bool anew = false, double wavers = 0) {
        std::vector<float> piece(240);
        for (double at = from_s; at < from_s + s - 0.001; at += 0.02) {
            for (size_t i = 0; i < piece.size(); ++i)
                piece[i] = static_cast<float>(std::lround(at * rate) + static_cast<long>(i));
            cutter.hear({day + at + wavers, anew, piece});
            anew = false;
            wavers = -wavers;
        }
    }
};
using Said = std::vector<std::string>;

void test_cutting() {
    Cut c;
    c.hear(12, 20.4, true);
    // Twelve seconds late, the first turn is of no use. The second one is whole: every sample and no other.
    CHECK(c.said == Said({"begins 15", "ends 172800", "begins 30"}));
    c.hear(32.4, 12);
    CHECK(c.said.back() == "ends 172800");
    bool whole = true;
    for (size_t i = 0; i < c.sound.size(); ++i) whole = whole && c.sound[i] == static_cast<float>(30 * rate + i);
    CHECK(whole);

    // What is missing at the beginning is silence, when it's little.
    c.hear(46, 14, true);
    CHECK(c.said.back() == "ends 172800");
    CHECK_EQ(c.sound[11'999], 0.0f);
    CHECK_EQ(c.sound[12'000], static_cast<float>(46 * rate));

    // The time of a piece wavers by a sample and more, and no turn comes twice or gets another length.
    Cut w;
    w.hear(0, 45, true, 1.6 / rate);
    CHECK(w.said == Said({"begins 0", "ends 172800", "begins 15", "ends 172800", "begins 30", "ends 172800"}));

    // On another frequency: this turn doesn't end, the next one does.
    Cut m;
    m.hear(0, 10, true);
    m.cutter.moved();
    m.hear(10, 20);
    CHECK(m.said == Said({"begins 0", "begins 15", "ends 172800"}));
    m.cutter.moved();
    m.cutter.moved();

    // One piece as long as three turns, and one that is empty.
    Cut l;
    l.cutter.hear({day, true, {}});
    l.cutter.hear({day, true, std::vector<float>(45 * rate)});
    CHECK(l.said == Said({"begins 0", "ends 172800", "begins 15", "ends 172800", "begins 30", "ends 172800"}));
}

// ---- Another speed

double level_at(std::span<const float> s, double hz, double samples_a_second) {
    double c = 0, d = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        c += s[i] * std::cos(2 * M_PI * hz * static_cast<double>(i) / samples_a_second);
        d += s[i] * std::sin(2 * M_PI * hz * static_cast<double>(i) / samples_a_second);
    }
    return 2 * std::hypot(c, d) / static_cast<double>(s.size());
}

void test_stretch() {
    for (const double hz : {100.0, 500.0, 1500.0, 2500.0, 3000.0}) {
        const auto t = tone(hz, 0, 1, 0.5);
        Stretch s;
        const auto twice = s.twice(t);
        CHECK_EQ(twice.size(), t.size() * 2);
        const double there = level_at(twice, hz / 2, rate), mirrored = level_at(twice, rate - hz, 2 * rate);
        if (!CHECK(std::abs(there - 0.5) < 0.02 && mirrored < 0.02))
            std::fprintf(stderr, "%g Hz: %g, and %g where it doesn't belong\n", hz, there, mirrored);
    }
    // In pieces it's the same as in one go, also pieces shorter than it looks back.
    const auto t = tone(777, 0, 0.5);
    Stretch one, many;
    const auto whole = one.twice(t);
    std::vector<float> joined;
    for (size_t at = 0, n = 1; at < t.size(); at += n, n = n % 37 + 1) {
        const auto part = many.twice(std::span(t).subspan(at, std::min(n, t.size() - at)));
        joined.insert(joined.end(), part.begin(), part.end());
    }
    CHECK(joined == whole);
    // Every second sample of it is the sound itself, a little later.
    const auto back = half(whole);
    CHECK(std::equal(t.begin(), t.end() - 8, back.begin() + 8));
}

// ---- A free place

void hear(Quiet& quiet, double from_s, const std::vector<float>& sound, bool anew = false) {
    for (size_t at = 0; at < sound.size(); at += 240)
        quiet.hear({day + from_s + static_cast<double>(at) / rate, anew && at == 0,
                    std::span(sound).subspan(at, std::min<size_t>(240, sound.size() - at))});
}

std::vector<float> band(double s, const std::vector<double>& tones, unsigned seed) {
    std::vector<float> b(static_cast<size_t>(s * rate));
    for (float& v : b) {
        seed = seed * 1'103'515'245 + 12345;
        v = (static_cast<float>(seed >> 16 & 0x7fff) / 16384 - 1) * 0.01f;
    }
    for (const double hz : tones)
        for (size_t i = 0; const float v : tone(hz, 0, s, 0.02)) b[i++] += v;
    return b;
}

void test_quiet() {
    Quiet quiet;
    quiet.follow(15);
    CHECK(!quiet.place(50, 300, 2700));
    // In the even turns everything below 1,500 Hz is full, and in the odd ones everything above 1,700.
    std::vector<double> low, high;
    for (double hz = 200; hz < 1500; hz += 40) low.push_back(hz);
    for (double hz = 1700; hz < 2900; hz += 40) high.push_back(hz);
    hear(quiet, 0, band(15, low, 1), true);
    const auto one = quiet.place(50, 300, 2700);
    CHECK(one && *one > 1490);
    CHECK(!quiet.certain());
    hear(quiet, 15, band(14.9, high, 2));
    const auto both = quiet.place(50, 300, 2700);
    if (!CHECK(both && *both >= 1490 && *both <= 1655)) std::fprintf(stderr, "%g\n", both.value_or(0));
    CHECK(quiet.certain());
    // Never outside, however quiet it is there.
    const auto inside = quiet.place(50, 2000, 2700);
    CHECK(inside && *inside >= 2000 && *inside <= 2700);
    quiet.moved();
    CHECK(!quiet.place(50, 300, 2700));
}

// ---- Who is on the mark

Row row(double turn, float hz, const std::string& text) {
    Row r;
    r.time = day + turn * 15;
    r.hz = hz;
    r.text = text;
    return r;
}

void test_neighbours() {
    Neighbours n;
    n.follow(50, 15, "Q0ABC");
    n.read(row(0, 1000, "CQ Q9XYZ IO91"));
    CHECK(n.on(1000, day + 15));
    CHECK(n.on(1049, day + 15));
    CHECK(n.on(951, day + 30));  // two turns ago
    CHECK(!n.on(1050, day + 15));
    CHECK(!n.on(950, day + 15));
    CHECK(!n.on(1000, day + 45));  // long gone
    // Whoever calls us does it on our mark, and so may whoever we talk to.
    n.read(row(3, 1500, "Q0ABC Q9XYZ -10"));
    n.read(row(3, 1800, "<Q0ABC> Q9XYZ/P"));
    n.read(row(3, 2100, "Q1AAA Q9XYZ 73"));
    CHECK(!n.on(1500, day + 60));
    CHECK(!n.on(1800, day + 60));
    CHECK(n.on(2100, day + 60));
    n.talking_to("Q9XYZ");
    CHECK(!n.on(2100, day + 60));
    n.talking_to("");
    CHECK(n.on(2100, day + 60));
    // What may be wrong isn't somebody.
    Row unsure = row(3, 700, "CQ Q1AAA");
    unsure.sure = false;
    n.read(unsure);
    CHECK(!n.on(700, day + 60));
    n.moved();
    CHECK(!n.on(2100, day + 60));
}

// ---- The beacon

void test_beacon_text() {
    CHECK_EQ(beacon_text("Q0ABC", "IO91WM", 0.2, false), "Q0ABC IO91 23");
    CHECK_EQ(beacon_text("Q0ABC", "IO91WM", 0.2, true), "Q0ABC IO91 23");
    CHECK_EQ(beacon_text("Q0ABC/P", "IO91WM", 0.5, false), "Q0ABC/P 27");
    CHECK_EQ(beacon_text("Q0ABC/P", "IO91WM", 0.5, true), "<Q0ABC/P> IO91WM 27");
    CHECK_EQ(beacon_text("Q0ABC/P", "IO91", 0.5, true), "Q0ABC/P 27");
    const std::map<double, std::string> powers = {{0.1, "20"}, {0.2, "23"}, {0.5, "27"}, {1, "30"},
                                                  {2, "33"},   {5, "37"},   {8, "40"},   {0.15, "23"}};
    for (const auto& [watts, dbm] : powers) CHECK_EQ(beacon_text("Q0ABC", "IO91", watts, false), "Q0ABC IO91 " + dbm);
}

void test_beacon() {
    Loop loop;
    double utc = day + 5;
    const Clock clock([&] { return utc; });
    std::vector<double> asked;
    Beacon b(loop, clock, [&](const Turn& t) { asked.push_back(t.begins); });
    CHECK(!b.next_time());
    b.sent();
    b.cut();
    b.turn({day, 120});
    CHECK(!b.next_time());

    for (const int every : {2, 3, 5, 10}) {
        b.start(every, {day, 120});
        CHECK_EQ(b.next_time().value_or(0), day + 120);  // the next turn is the first
        std::map<int, int> gaps;
        double sum = 0;
        for (int i = 0; i < 4000; ++i) {
            const double before = *b.next_time();
            b.sent();
            const double gap = (*b.next_time() - before) / 120;
            ++gaps[static_cast<int>(gap)];
            sum += gap;
        }
        CHECK(gaps.begin()->first >= 2);  // never two in a row
        CHECK(std::abs(sum / 4000 - every) < 0.25);
        CHECK(every == 2 || gaps.size() > 2);
        b.stop();
        CHECK(!b.next_time());
        CHECK_EQ(b.every(), 0);
    }

    // It asks ten seconds before, and not sooner.
    b.start(5, {day, 120});
    ox::wait_for(loop, 60);
    CHECK(asked.empty());
    b.stop();
    utc = day + 109.95;
    b.start(5, {day, 120});
    CHECK(ox::wait_for(loop, 1000, [&] { return !asked.empty(); }));
    CHECK(asked == std::vector<double>{day + 120});

    // Another frequency before its turn began: once more. After that, not at once.
    b.cut();
    CHECK(ox::wait_for(loop, 1000, [&] { return asked.size() == 2; }));
    CHECK_EQ(asked.back(), day + 120);
    utc = day + 150;
    b.cut();
    CHECK(*b.next_time() >= day + 360);
    // While it waits for its turn, another frequency changes nothing.
    const double waits_for = *b.next_time();
    b.cut();
    CHECK_EQ(*b.next_time(), waits_for);

    b.missed({day + 120, 120});
    CHECK_EQ(*b.next_time(), day + 240);
    // The clock is set by an hour, back and forth.
    b.turn({day - 3600, 120});
    CHECK_EQ(*b.next_time(), day - 3600 + 120);
    b.turn({day + 7200, 120});
    CHECK_EQ(*b.next_time(), day + 7200 + 120);
    b.turn({day + 7320, 120});  // its own turn has begun
    CHECK_EQ(*b.next_time(), day + 7200 + 120);
}

void test_places() {
    for (const std::string mode : {"ft8", "ft4", "ft2", "js8", "wspr"}) {
        const auto places = places_of(mode);
        CHECK(places.size() >= 9);
        for (size_t i = 1; i < places.size(); ++i) CHECK(places[i - 1].hz < places[i].hz);
        const auto twenty = std::find_if(places.begin(), places.end(), [](auto& p) { return p.band == "20m"; });
        CHECK(twenty != places.end() && twenty->hz > 14'070'000 && twenty->hz < 14'100'000);
    }
}
}  // namespace

int main() {
    test_cutting();
    test_stretch();
    test_quiet();
    test_neighbours();
    test_beacon_text();
    test_beacon();
    test_places();
    return checks_failed();
}
