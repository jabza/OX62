// Where a sweep goes, and above all where it never does.
#include "antenna/places.hpp"

#include <algorithm>

#include "check.hpp"

using namespace ox::antenna;

namespace {
Stretch here(int64_t hz, int width = 0, const Allowed& a = {}) {
    return around(hz, width, a).value_or(Stretch{"nowhere", 0, 0, false, 0});
}
std::string names(const std::vector<Stretch>& all) {
    std::string s;
    for (const Stretch& one : all) s += one.band + " ";
    return s;
}

// The edges are those of the part of the world.
void a_band() {
    CHECK(here(14'200'000) == (Stretch{"20m", 14'000'000, 14'350'000, true, 0}));
    CHECK(here(7'090'000) == (Stretch{"40m", 7'000'000, 7'200'000, true, 0}));
    CHECK(here(7'250'000, 0, {2, false, {}}) == (Stretch{"40m", 7'000'000, 7'300'000, true, 0}));
    CHECK(here(3'850'000) == (Stretch{"80m", 3'500'000, 3'800'000, true, 0}));
    CHECK(here(1'850'000) == (Stretch{"160m", 1'810'000, 2'000'000, true, 0}));
    CHECK(here(5'300'000) == (Stretch{"60m", 5'351'500, 5'366'500, true, 0}));
    CHECK(here(50'150'000) == (Stretch{"6m", 50'000'000, 52'000'000, true, 0}));
    CHECK(here(50'150'000, 0, {3, false, {}}) == (Stretch{"6m", 50'000'000, 54'000'000, true, 0}));
    // These two are in no plan, so the worldwide list counts.
    CHECK(here(475'000) == (Stretch{"630m", 472'000, 479'000, true, 0}));
    CHECK(here(40'680'000) == (Stretch{"8m", 40'000'000, 45'000'000, true, 0}));
}

void part_of_a_band() {
    CHECK(widths(14'200'000, {}) == (std::vector{200'000, 100'000, 50'000, 20'000}));
    CHECK(widths(10'120'000, {}) == (std::vector{20'000}));  // 30 m is 50 kHz wide
    CHECK(widths(5'360'000, {}).empty());
    CHECK(widths(28'500'000, {}) == (std::vector{500'000, 200'000, 100'000, 50'000, 20'000}));
    CHECK(here(14'200'000, 100'000) == (Stretch{"20m", 14'150'000, 14'250'000, false, 100'000}));
    // Moved inwards at an edge, and never over it.
    CHECK(here(14'010'000, 100'000) == (Stretch{"20m", 14'000'000, 14'100'000, false, 100'000}));
    CHECK(here(14'349'000, 100'000) == (Stretch{"20m", 14'250'000, 14'350'000, false, 100'000}));
    CHECK(here(3'850'000, 100'000) == (Stretch{"80m", 3'700'000, 3'800'000, false, 100'000}));
    // Chosen on a wider band.
    CHECK(here(10'120'000, 200'000) == (Stretch{"30m", 10'100'000, 10'150'000, true, 0}));
}

void where_nobody_may() {
    for (const int64_t hz : {0, 90'000, 1'000'000, 6'000'000, 7'250'000, 14'360'000, 27'000'000})
        CHECK(!around(hz, 0, {}));
    for (const int64_t hz : {55'000'001, 88'000'000, 118'000'000, 144'200'000})
        for (const bool anywhere : {false, true}) CHECK(!around(hz, 0, {1, anywhere, {}}));
    CHECK(widths(6'000'000, {}).empty());
}

void anywhere() {
    const Allowed a{1, true, {}};
    // A ham band stays one.
    CHECK(here(14'200'000, 0, a) == (Stretch{"20m", 14'000'000, 14'350'000, true, 0}));
    CHECK(here(9'000'000, 0, a) == (Stretch{elsewhere, 8'750'000, 9'250'000, false, 0}));
    CHECK(here(9'000'000, 50'000, a) == (Stretch{elsewhere, 8'975'000, 9'025'000, false, 50'000}));
    CHECK(here(150'000, 0, {1, true, {}}) == (Stretch{elsewhere, 100'000, 600'000, false, 0}));
    CHECK(here(54'990'000, 0, a) == (Stretch{elsewhere, 54'500'000, 55'000'000, false, 0}));
    CHECK(widths(9'000'000, a) == (std::vector{200'000, 100'000, 50'000, 20'000}));
}

void the_eleven() {
    for (const int region : {1, 2, 3}) {
        const auto all = all_bands({region, false, {}});
        CHECK_EQ(names(all), "160m 80m 60m 40m 30m 20m 17m 15m 12m 10m 6m ");
        for (const Stretch& s : all) CHECK(s.whole && s.from_hz < s.to_hz);
    }
    CHECK(all_bands({1, false, {}}) == all_bands({1, true, {}}));
}

void evenly_spaced() {
    const Stretch s = here(21'200'000);
    const auto p = points(s, 50, {});
    CHECK_EQ(p.front(), 21'000'500);
    CHECK_EQ(p.back(), 21'449'500);
    CHECK(p.size() >= 49);
    CHECK_EQ(points(here(10'120'000), 16, {}).size(), 16u);
    CHECK(std::is_sorted(p.begin(), p.end()));
}

// For every band, region and width, and for everywhere else: no reading where it must not be.
void never_there() {
    const std::vector<std::pair<int64_t, int64_t>> never{
        {14'099'000, 14'101'000}, {14'097'000, 14'097'300}, {28'190'000, 28'225'000},
        {50'400'000, 50'500'000}, {7'040'000, 7'040'300},   {10'140'100, 10'140'400},
        {2'173'500, 2'190'500},   {4'995'000, 5'005'000},   {13'360'000, 13'410'000},
        {9'995'000, 10'005'000},  {5'677'000, 5'683'000},   {12'574'000, 12'580'000}};
    size_t looked_at = 0;
    for (const int region : {1, 2, 3})
        for (const bool anywhere : {false, true})
            for (int64_t dial = 50'000; dial < 56'000'000; dial += 9'700) {
                const Allowed a{region, anywhere, {}};
                for (const int width : {0, 20'000, 200'000}) {
                    const auto s = around(dial, width, a);
                    if (!s) continue;
                    for (const int count : {16, 50})
                        for (const int64_t hz : points(*s, count, a)) {
                            ++looked_at;
                            bool wrong =
                                hz <= s->from_hz || hz >= s->to_hz || hz < 100'000 || hz > 55'000'000;
                            wrong = wrong || (!anywhere && !ox::in_ham_band(hz)) || steps_over(hz);
                            for (const auto& [from, to] : never) wrong = wrong || (hz >= from && hz <= to);
                            if (wrong) return void(CHECK_EQ(hz, 0));
                        }
                }
            }
    CHECK(looked_at > 1'000'000);
    // Both ends of a part belong to it.
    for (const auto& [from, to] : never) {
        CHECK(steps_over(from) && steps_over(to));
        CHECK(!steps_over(from - 1) || from == 28'190'000);
        CHECK(!steps_over(to + 1));
    }
    // Whatever it's asked to go over.
    for (const int64_t hz : points({"20m", 13'900'000, 14'450'000, false, 0}, 50, {}))
        CHECK(hz >= 14'000'000 && hz <= 14'350'000);
    for (const int64_t hz : points({elsewhere, 54'000'000, 56'000'000, false, 0}, 50, {1, true, {}}))
        CHECK(hz <= 55'000'000);
    // Only beacons here, so there's nothing to send on.
    CHECK(points({"10m", 28'195'000, 28'215'000, false, 20'000}, 50, {}).empty());
}

void a_transverter() {
    Allowed a{1, false, {{50'000'000, 50'600'000}}};
    CHECK(on_transverter(50'150'000, a));
    CHECK(!on_transverter(14'200'000, a));
    for (const int64_t hz : points(here(50'150'000), 50, a)) CHECK(hz > 50'600'000);
    a.transverters = {{50'000'000, 54'000'000}};
    CHECK(points(here(50'150'000), 50, a).empty());
}
}  // namespace

int main() {
    a_band();
    part_of_a_band();
    where_nobody_may();
    anywhere();
    the_eleven();
    evenly_spaced();
    never_there();
    a_transverter();
    return checks_failed();
}
