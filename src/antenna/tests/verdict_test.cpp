// What a sweep says about an antenna: a good one, a short or open one, one that is too long or too short.
#include "antenna/verdict.hpp"

#include <cmath>

#include "check.hpp"

using namespace ox::antenna;
using nlohmann::json;

namespace {
// 50 readings over 14.000 to 14.350 MHz, or 16.
template <class Fn>
Sweep sweep(Fn reading, bool smooth = true, bool whole = true) {
    Sweep s{1'800'000'000, 1, whole, smooth, {}};
    const int count = smooth ? 50 : 16;
    for (int i = 0; i < count; ++i) {
        const int64_t hz = 14'000'500 + 349'000LL * i / (count - 1);
        s.readings.push_back({hz, reading(hz)});
    }
    return s;
}
std::optional<double> v_shape(int64_t hz, int64_t best, double at_best, double per_100_khz) {
    return std::round((at_best + per_100_khz * std::abs(double(hz - best)) / 1e5) * 100) / 100;
}
bool near(const std::optional<int64_t>& hz, int64_t want, int64_t by) {
    return hz && std::abs(*hz - want) <= by;
}

void a_good_one() {
    const Verdict v = judge(sweep([](int64_t hz) { return v_shape(hz, 14'180'000, 1.0, 0.6); }));
    CHECK_EQ(v.best_word, "good");
    CHECK(near(v.best_hz, 14'180'000, 8'000));
    // 1.3 is 50 kHz to each side, and a little less as the line is smooth at its lowest.
    CHECK(near(v.good_from_hz, 14'130'000, 3'000));
    CHECK(near(v.good_to_hz, 14'230'000, 3'000));
    CHECK_EQ(v.advice, "good_part");

    const Verdict everywhere = judge(sweep([](int64_t) { return 1.1; }));
    CHECK_EQ(everywhere.advice, "good_all");
    CHECK_EQ(everywhere.good_from_hz.value_or(0), 14'000'500);
    CHECK_EQ(everywhere.good_to_hz.value_or(0), 14'349'500);
    CHECK(near(everywhere.best_hz, 14'175'000, 4'000));  // flat, so its middle
}

void a_bad_one() {
    for (const double swr : {3.0, 9.9, 25.5}) {
        const Verdict v = judge(sweep([swr](int64_t) { return swr; }));
        CHECK_EQ(v.advice, "no_match");
        CHECK_EQ(v.best_word, "poor");
        CHECK(!v.good_from_hz && !v.good_to_hz);
    }
    CHECK_EQ(judge(sweep([](int64_t) { return 2.9; })).advice, "poor");
    CHECK_EQ(judge(sweep([](int64_t hz) { return v_shape(hz, 14'180'000, 1.6, 1); })).advice, "usable");
}

// The limits themselves, where a mistake of a hundredth would show.
void the_limits() {
    const auto word = [](double swr) { return judge(sweep([swr](int64_t) { return swr; })).best_word; };
    CHECK_EQ(word(1.3), "good");
    CHECK_EQ(word(1.31), "fair");
    CHECK_EQ(word(2.2), "fair");
    CHECK_EQ(word(2.21), "poor");
}

void the_edges() {
    const auto falls = [](int64_t hz) { return v_shape(hz, 13'900'000, 1.5, 0.4); };
    const auto rises = [](int64_t hz) { return v_shape(hz, 14'500'000, 1.5, 0.4); };
    for (const bool smooth : {true, false}) {
        CHECK_EQ(judge(sweep(falls, smooth)).advice, "too_long");
        CHECK_EQ(judge(sweep(rises, smooth)).advice, "too_short");
    }
    // In a part of the band the edge is only where we stopped.
    CHECK_EQ(judge(sweep(falls, true, false)).advice, "usable");
    CHECK_EQ(judge(sweep(rises, true, false)).advice, "usable");
    // Good at the edge is good.
    CHECK_EQ(judge(sweep([](int64_t hz) { return v_shape(hz, 14'000'000, 1.0, 1); })).advice, "good_part");
    // The best is above the band, but no match at all comes first.
    CHECK_EQ(judge(sweep([](int64_t hz) { return v_shape(hz, 14'500'000, 3.0, 2); })).advice, "no_match");
}

// The line: smooth for many readings, and as they are for a few.
void the_line() {
    Sweep s = sweep([](int64_t) { return 2.0; });
    s.readings[10].reading = 5.0;
    auto l = line(s);
    CHECK_EQ(l[9].value_or(0), 3.0);
    CHECK_EQ(l[10].value_or(0), 3.0);
    CHECK_EQ(l[12].value_or(0), 2.0);
    s.smooth = false;
    l = line(s);
    CHECK_EQ(l[9].value_or(0), 2.0);
    CHECK_EQ(l[10].value_or(0), 5.0);

    // One reading that is too good to be true doesn't make a good antenna.
    Sweep lucky = sweep([](int64_t) { return 2.1; });
    lucky.readings[20].reading = 1.0;
    CHECK_EQ(judge(lucky).best_word, "fair");
}

void gaps() {
    CHECK_EQ(judge({}).advice, "none");
    const Sweep none = sweep([](int64_t) { return std::optional<double>(); }, false);
    CHECK_EQ(judge(none).best_word, "none");
    CHECK(!judge(none).best_hz);
    // Good on both sides of a gap is good only up to it.
    Sweep s = sweep([](int64_t) { return 1.1; }, false);
    s.readings[5].reading.reset();
    s.readings[9].reading = 1.0;
    const Verdict v = judge(s);
    CHECK_EQ(v.good_from_hz.value_or(0), s.readings[6].hz);
    CHECK_EQ(v.advice, "good_part");
    CHECK(!line(s)[5]);
}

void as_json() {
    const Sweep s = sweep([](int64_t hz) { return v_shape(hz, 14'180'000, 1.0, 0.6); });
    const auto back = kept_from(json::parse(kept_as(s).dump()));
    CHECK(back && back->readings.size() == 50);
    if (back) CHECK_EQ(shown_as(*back), shown_as(s));
    const json shown = shown_as(s);
    CHECK_EQ(shown["readings"][0]["hz"], 14'000'500);
    CHECK_EQ(shown["best_word"], "good");
    CHECK(shown_as(sweep([](int64_t) { return std::optional<double>(); }))["readings"][3]["line"].is_null());

    // What a backup can bring.
    json j = kept_as(s);
    for (const char* name : {"swept", "watts", "whole", "smooth", "readings"}) {
        json without = j, other = j;
        without.erase(name);
        other[name] = "x";
        CHECK(!kept_from(without));
        CHECK(!kept_from(other));
    }
    for (const json& readings :
         {json::array(), json{1, 2}, json{{"a", 1}}, json{{1, 1.0}, {1, 1.0}}, json{{2, 1.0}, {1, 1.0}}}) {
        j["readings"] = readings;
        CHECK(!kept_from(j));
    }
    for (const json& odd : {json(), json(3), json("x"), json::array()}) CHECK(!kept_from(odd));
}
}  // namespace

int main() {
    a_good_one();
    a_bad_one();
    the_limits();
    the_edges();
    the_line();
    gaps();
    as_json();
    return checks_failed();
}
