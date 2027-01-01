// Reports, as the sites write them and as somebody might who means harm.
#include "../read.hpp"

#include "../../hostile.hpp"
#include "../note.hpp"
#include "check.hpp"
#include "common/bands.hpp"
#include "online/tests/hurt.hpp"
#include "samples.hpp"

using namespace ox::online;
using namespace ox::online::activity;

namespace {
constexpr double now = 1798747200;  // 2026-12-31, 20:00 UTC

std::string band_of(int64_t hz) {
    return ox::in_ham_band(hz) ? ox::band_title(hz, 2) : "";
}
const Where anywhere{band_of, 1, ""};

void from_hamqth() {
    const auto all = *read_hamqth(
        hamqth({spot("1Q0ABC", 14020.5, now - 60),
                spot("1Q1ABC/P", 7150, now - 90, "SSB", "POTA DE-0123 tnx"),
                spot("1Q2ABC", 14074, now, "DIGI"), spot("1Q3ABC", 14300, now, nullptr, "QRT now"),
                spot("1Q4ABC", 9500, now), spot("1Q5ABC", 144300, now)}),
        {band_of, 1, "EU"});
    CHECK_EQ(all.size(), 4u);  // not those that the radio can't tune to
    CHECK_EQ(all[0].call, "1Q0ABC");
    CHECK_EQ(all[0].hz, 14'020'500);
    CHECK_EQ(all[0].mode, "cw");
    CHECK_EQ(all[0].band, "20m");
    CHECK_EQ(all[0].when, now - 60);
    CHECK_EQ(all[0].by, "1Q5XYZ");
    CHECK_EQ(all[0].by_continent, "EU");
    CHECK_EQ(all[1].mode, "lsb");
    CHECK_EQ(all[1].kind, "park");
    CHECK_EQ(all[1].reference, "DE-0123");
    CHECK_EQ(all[2].mode, "digital");
    CHECK_EQ(all[3].mode, "usb");
    CHECK(all[3].over);
    CHECK(!read_hamqth("{\"error\": \"limit\"}", anywhere));
    CHECK(!read_hamqth("{\"spots\": {}}", anywhere));
    CHECK_EQ(read_hamqth("{\"spots\": []}", anywhere)->size(), 0u);
}

void from_spothole() {
    json drone = place("1Q0ABC", 14285000, now - 30, "SOTA", "DM/BW-123", "High Hill", 48.1, 8.2);
    drone["qrt"] = true;
    json twice = place("1Q1ABC", 7150000, now, "POTA", "", "Nothing");
    twice["activity_refs"].push_back(json{
        {"activity", "POTA"}, {"id", "DE-0001"}, {"name", "A Park"}, {"latitude", 200}, {"longitude", 5}});
    json bare = place("1Q2ABC", 7150000, now, "POTA", "DE-0002", "B Park");
    bare["activity_refs"] = json::array();
    const auto all = *read_spothole(
        json{drone, twice, bare, place("1Q3ABC", 14061000, now, "WWBOTA", "B/DL-0123", "Bunker")}.dump(),
        anywhere);
    CHECK_EQ(all.size(), 3u);  // without a place it isn't one of these
    CHECK_EQ(all[0].kind, "hill");
    CHECK_EQ(all[0].reference, "DM/BW-123");
    CHECK_EQ(all[0].place, "High Hill");
    CHECK_EQ(all[0].at->lat, 48.1);
    CHECK_EQ(all[0].mode, "usb");
    CHECK(all[0].over);
    CHECK_EQ(all[1].reference, "DE-0001");
    CHECK(!all[1].at);  // no such place on earth
    CHECK_EQ(all[2].kind, "bunker");
    CHECK(!read_spothole("{\"spots\": []}", anywhere));
}

void from_rbn() {
    const auto all = *read_rbn(json{{"spots",
                                     {skimmed("1Q0ABC", 14020, 30), skimmed("1Q1ABC", 14021, -5),
                                      skimmed("1Q2ABC", 14022, 7200), skimmed("no", 14023, 1)}}}
                                   .dump(),
                               band_of, now);
    CHECK_EQ(all.size(), 1u);
    CHECK_EQ(all[0].when, now - 30);
    CHECK_EQ(all[0].band, "20m");
}

void hostile_reports() {
    const auto check = [](const std::string& s) {
        for (const auto& found : {read_hamqth(s, anywhere), read_spothole(s, anywhere)})
            for (const Report& r : found.value_or(std::vector<Report>{})) {
                CHECK(is_callsign(r.call));
                CHECK(!r.band.empty() && ox::in_ham_band(r.hz));
                CHECK(r.note.size() <= 160 && r.place.size() <= 120 && r.reference.size() <= 32);
                CHECK(!r.at || (std::abs(r.at->lat) <= 90 && std::abs(r.at->lon) <= 180));
                CHECK(r.by.empty() || is_callsign(r.by));
                CHECK(std::isfinite(r.when));
            }
        for (const Skimmed& h : read_rbn(s, band_of, now).value_or(std::vector<Skimmed>{}))
            CHECK(is_callsign(h.call) && h.when <= now && h.when >= now - 3600);
    };
    const json one{{"spots", {spot("1Q0ABC", 14020.5, now, "CW", "POTA DE-0123")}}},
        two{place("1Q0ABC", 14285000, now, "SOTA", "DM/BW-123", "High Hill", 48.1, 8.2)},
        three{{"spots", {skimmed("1Q0ABC", 14020, 30)}}};
    for (const json& right : {one, two, three}) {
        hurt(right.dump(), check);
        hurt_values(right, check);
    }
    // A flood.
    json many = json::array();
    for (int i = 0; i < 20'000; ++i) many.push_back(spot("1Q0ABC", 14020, now));
    CHECK(read_hamqth(hamqth(many), anywhere)->size() <= 5000);
}

void notes() {
    const auto reference = [](const char* note) {
        return reference_in(note).kind + " " + reference_in(note).reference;
    };
    CHECK_EQ(reference("CQ POTA DE-0123 tnx"), "park DE-0123");
    CHECK_EQ(reference("sota g/ld-001 5w"), "hill G/LD-001");
    CHECK_EQ(reference("[-WWFF-] OKFF-3758 73"), "nature OKFF-3758");
    for (const char* not_one :
         {"EU-005 island", "1Q0ABC/P", "DME-23099", "WWFF-", "JO50-JN48", "-12 dB", "", "////", "A/B-C"})
        CHECK_EQ(reference(not_one), " ");
    CHECK(says_over("now qrt, 73"));
    CHECK(!says_over("QRTZ is a mineral"));
    CHECK_EQ(mode_of("", "FT8 -12", 14'200'000, 1), "digital");
    CHECK_EQ(mode_of("CW", "FT8", 14'074'000, 1), "cw");
    CHECK_EQ(mode_of("", "", 14'074'000, 1), "digital");
    CHECK_EQ(mode_of("", "", 7'010'000, 1), "cw");
    CHECK_EQ(mode_of("", "", 7'150'000, 1), "lsb");
    CHECK_EQ(mode_of("", "", 5'354'000, 1), "usb");
    CHECK_EQ(mode_of("SSB", "", 3'700'000, 1), "lsb");
    CHECK_EQ(mode_of("", "", 29'600'000, 1), "fm");
}

Report report(const std::string& call, int64_t hz, double when, const std::string& reference = "") {
    Report r;
    r.call = call;
    r.hz = hz;
    r.when = when;
    r.band = "20m";
    r.mode = "cw";
    r.reference = reference;
    r.kind = reference.empty() ? "" : "park";
    return r;
}

void one_station_once() {
    Reports all;
    CHECK_EQ(
        all.add({report("1Q0ABC", 14'020'000, now - 100, "DE-0123"), report("1Q1ABC", 14'020'000, now - 50)},
                now)
            .size(),
        2u);
    CHECK_EQ(all.all()[0].call, "1Q1ABC");  // newest first
    // The same again is nothing new, a bit beside is the same station, and it's still in its park.
    CHECK_EQ(all.add({report("1Q1ABC", 14'020'000, now - 50)}, now).size(), 0u);
    const auto changed = all.add({report("1Q0ABC", 14'020'400, now - 10)}, now);
    CHECK_EQ(changed.size(), 1u);
    CHECK_EQ(changed[0].reference, "DE-0123");
    CHECK_EQ(all.all().size(), 2u);
    CHECK_EQ(all.add({report("1Q0ABC", 7'020'000, now)}, now).size(), 1u);  // another band is another one
    // Older news doesn't count, and what is an hour old or from tomorrow isn't news.
    CHECK_EQ(all.add({report("1Q0ABC", 14'020'000, now - 60)}, now).size(), 0u);
    CHECK_EQ(
        all.add({report("1Q7ABC", 14'020'000, now - 3600), report("1Q7ABC", 14'020'000, now + 3000)}, now)
            .size(),
        0u);
    // A clock that is a little fast is forgiven.
    CHECK_EQ(all.add({report("1Q8ABC", 14'020'000, now + 200)}, now)[0].when, now);
    CHECK(all.drop_old(now + 3595));
    CHECK_EQ(all.all().size(), 2u);

    // What is kept is the same when it's read again.
    const json kept = all.all();
    CHECK(kept.get<std::vector<Report>>() == all.all());

    std::vector<Report> flood;
    for (int i = 0; i < 3000; ++i)
        flood.push_back(report("1Q" + std::to_string(i) + "A", 14'020'000, now - i * 0.1));
    all.add(flood, now);
    CHECK_EQ(all.all().size(), 1000u);
}
}  // namespace

int main() {
    from_hamqth();
    from_spothole();
    from_rbn();
    hostile_reports();
    notes();
    one_station_once();
    return checks_failed();
}
