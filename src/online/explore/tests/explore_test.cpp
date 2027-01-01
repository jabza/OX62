// What becomes an idea, how well it comes in, and which twelve are shown.
#include <cmath>
#include <map>
#include <set>

#include "../chance.hpp"
#include "../choose.hpp"
#include "../read.hpp"
#include "check.hpp"
#include "online/tests/hurt.hpp"

using namespace ox::online;
using namespace ox::online::explore;

namespace {
constexpr double now = 1798747200;  // 2026-12-31, 20:00 UTC
const ox::Position london{51.5, -0.1};

// Rows as Stations answers them (docs/services.md).
json freq(int64_t hz, const std::string& mode, json more = json::object()) {
    json f{{"hz", hz}, {"mode", mode}, {"on", true}, {"next", nullptr}, {"digital", false}};
    f.update(more);
    return f;
}
const json romania{
    {"id", "sw:ROU:Radio Romania Int."},
    {"kind", "broadcast"},
    {"name", "Radio Romania Int."},
    {"iso", "RO"},
    {"country", "Romania"},
    {"on", 2},
    {"freqs",
     {freq(7'220'000, "am", {{"lang", "English"}, {"target", "Europe"}, {"start", 1140}, {"stop", 1260}}),
      freq(9'500'000, "am")}}};

void stations() {
    json drm = romania;
    drm["freqs"] = {freq(7'220'000, "am", {{"digital", true}})};
    json off = romania;
    off["freqs"][0]["on"] = off["freqs"][1]["on"] = false;
    json low = romania;
    low["freqs"] = {freq(198'000, "am")};  // the X6200 doesn't go down to long wave
    const Ideas all = from_broadcasts({{"rows", {romania, drm, off, low}}}, now);
    CHECK_EQ(all.size(), 1u);
    CHECK_EQ(all[0].name, "Radio Romania Int.");
    CHECK_EQ(all[0].hears, "In English, for Europe");
    CHECK_EQ(all[0].country, "Romania");
    CHECK_EQ(all[0].until, now + 3600);
    CHECK_EQ(all[0].choices.size(), 2u);
    CHECK_EQ(all[0].from.size(), 1u);
    CHECK(all[0].from[0].lat > 43 && all[0].from[0].lat < 48);

    // Over midnight, and all day.
    json night = romania;
    night["freqs"] = {freq(7'220'000, "am", {{"start", 1200}, {"stop", 60}})};
    CHECK_EQ(from_broadcasts({{"rows", {night}}}, now)[0].until, now + 5 * 3600);
    night["freqs"][0].update({{"start", 0}, {"stop", 1440}});
    CHECK_EQ(from_broadcasts({{"rows", {night}}}, now)[0].until, 0);

    const Ideas local =
        from_local({{"stations",
                     {{{"hz", 93'500'000}, {"name", "A"}, {"mode", "wfm"}, {"bars", 4}, {"on", true}},
                      {{"hz", 95'500'000}, {"name", "B"}, {"mode", "wfm"}, {"bars", 2}, {"on", true}},
                      {{"hz", 909'000}, {"name", "C"}, {"mode", "am"}, {"bars", 3}, {"on", true}},
                      {{"hz", 99'500'000}, {"name", "D"}, {"mode", "wfm"}, {"bars", 4}, {"on", false}}}}});
    CHECK_EQ(local.size(), 2u);
    CHECK_EQ(local[0].name + local[1].name, "AC");
    CHECK_EQ(local[0].bars, 4);
}

void the_others() {
    const json special{{"stations",
                        {{{"id", 7},
                          {"when", "on"},
                          {"start", now},
                          {"stop", now + 600},
                          {"kind", "numbers"},
                          {"name", "E11"},
                          {"iso", ""},
                          {"freqs", {freq(7'840'000, "usb")}}},
                         {{"id", 8},
                          {"when", "no_times"},
                          {"kind", "jammer"},
                          {"name", "Noise"},
                          {"iso", ""},
                          {"freqs", {freq(7'840'000, "am")}}},
                         {{"id", 9},
                          {"when", "all_day"},
                          {"kind", "marker"},
                          {"name", "The Buzzer"},
                          {"iso", "RU"},
                          {"freqs", {freq(4'625'000, "usb")}}}}}};
    const Ideas s = from_special(special);
    CHECK_EQ(s.size(), 2u);
    CHECK_EQ(s[0].until, now + 600);
    CHECK_EQ(s[0].kind, "mystery");
    CHECK_EQ(s[1].page, "things-to-hear/the-buzzer");

    json volmet = json::array(
        {{{"id", "v"},
          {"name", "Shannon"},
          {"iso", "IE"},
          {"country", "Ireland"},
          {"freqs",
           {freq(5'505'000, "usb", {{"next", 0}}), freq(8'957'000, "usb", {{"next", now + 900}})}}}});
    CHECK_EQ(from_volmet(volmet)[0].choices.size(), 1u);
    volmet[0]["freqs"][0]["next"] = now + 60;
    CHECK(from_volmet(volmet).empty());

    const json aircraft{
        {"area", "europe"},
        {"families",
         {{{"code", "VOLMET EUR"}, {"kind", "volmet"}, {"here", true}, {"freqs", {{{"hz", 3'413'000}}}}},
          {{"code", "NAT"},
           {"kind", "mwara"},
           {"name", "Air traffic control, North Atlantic"},
           {"here", true},
           {"freqs", {{{"hz", 5'649'000}}, {{"hz", 8'879'000}}}}},
          {{"code", "SP"}, {"name", "South Pacific"}, {"here", false}, {"freqs", {{{"hz", 5'643'000}}}}}}}};
    const Ideas a = from_aircraft(aircraft, london);
    CHECK_EQ(a.size(), 1u);
    CHECK_EQ(a[0].choices.size(), 2u);
    CHECK_EQ(a[0].from.size(), 4u);
    CHECK(from_aircraft(aircraft, {})[0].from.empty());

    const Ideas d = from_digital(
        {{"rows",
          {{{"id", "x"}, {"name", "FT8"}, {"freqs", {freq(14'074'000, "usb-d"), freq(7'074'000, "usb-d")}}},
           {{"id", "z"}, {"name", "Olivia"}, {"freqs", {freq(14'072'500, "usb-d")}}},
           {{"id", "y"}, {"name", "New mode"}, {"freqs", {freq(14'090'000, "usb-d")}}}}}});
    CHECK_EQ(d.size(), 3u);
    CHECK_EQ(d[0].name, "FT8, 20m");
    CHECK(d[0].unusual > d[2].unusual);  // somebody is always on FT8
    CHECK_EQ(d[0].app, "digital");
    CHECK(d[0].id != d[1].id);

    const Ideas r =
        from_reports({{{"call", "1Q0ABC"},
                       {"hz", 14'285'000},
                       {"mode", "usb"},
                       {"kind", "park"},
                       {"place", "A Park"},
                       {"note", "tnx"}},
                      {{"call", "1Q1ABC"}, {"hz", 14'020'000}, {"mode", "cw"}, {"kind", ""}},
                      {{"call", "1Q2ABC"}, {"hz", 144'300'000}, {"mode", "usb"}, {"kind", ""}}},
                     {{{"call", "1Q1ABC"}, {"name", "Germany"}, {"iso", "DE"}, {"lat", 51}, {"lon", 10}},
                      {{"call", "1Q0ABC"}, {"name", ""}}});
    CHECK_EQ(r.size(), 2u);
    CHECK_EQ(r[0].hears, "A ham at a park: A Park");
    CHECK_EQ(r[1].hears, "A ham in Germany");
    CHECK_EQ(r[1].kind, "morse");

    for (const int region : {1, 2, 3}) {
        int morse = 0, voice = 0;
        for (const Idea& i : from_ham_bands(region)) {
            CHECK(can_receive(i.choices.at(0)) && !i.mode.empty() && !i.page.empty());
            (i.kind == "morse" ? morse : voice)++;
        }
        CHECK(morse >= 8 && voice >= 7);
    }
}

// The lists only have the names of these. What they are, and so what is said about them, is in the frequency.
void ships_and_aircraft() {
    const auto row = [](const std::string& name, const std::string& itu, std::vector<json> freqs) {
        return json{{"id", name + "/" + itu}, {"name", name}, {"itu", itu}, {"iso", "IE"}, {"freqs", freqs}};
    };
    const Ideas got =
        from_utility({{"rows",
                       {row("Olimpia Radio", "GRC", {freq(8'424'000, "cw")}),
                        row("Shannon Aeradio A", "IRL", {freq(5'598'000, "usb"), freq(8'906'000, "usb")}),
                        row("Shannon Aeradio B", "IRL", {freq(5'616'000, "usb")}),
                        row("Iceland Radio", "ISL", {freq(4'675'000, "usb"), freq(4'100'000, "usb")}),
                        row("DWD Pinneberg Met Fax", "D", {freq(3'855'000, "usb")}),
                        row("DWD Pinneberg RTTY", "D", {freq(7'646'000, "usb")}),
                        row("1Q0EU Beacon D", "CZE", {freq(7'038'500, "cw")}),
                        row("1Q0EU Beacon M", "CZE", {freq(7'038'500, "cw")}),
                        row("Channel Marker D", "RUS", {freq(8'494'700, "cw")}),
                        row("Somebody", "D", {freq(9'500'000, "usb")})}}});
    std::map<std::string, const Idea*> by_name;
    for (const Idea& i : got) by_name[i.name] = &i;
    CHECK_EQ(by_name.size(), got.size());
    CHECK_EQ(got.size(), 5u);
    CHECK_EQ(by_name.at("Olimpia Radio")->hears, "A coast station");
    CHECK_EQ(by_name.at("Shannon Aeradio")->hears, "Pilots and controllers");
    CHECK(by_name.at("Shannon Aeradio")->choices == (std::vector<int64_t>{5'598'000, 8'906'000, 5'616'000}));
    CHECK_EQ(by_name.at("Iceland Radio")->hears, "Pilots and controllers");
    CHECK_EQ(by_name.at("Iceland Radio")->choices.size(), 1u);  // not where it talks to ships
    CHECK_EQ(by_name.at("DWD Pinneberg Met Fax")->app, "weather");
    CHECK_EQ(by_name.at("1Q0EU Beacon")->kind, "morse");
    CHECK_EQ(by_name.at("1Q0EU Beacon")->hears, "A beacon, in Morse");
}

// What comes from Stations has in part been written by strangers as well.
void nothing_breaks() {
    const auto all = [](const std::string& s) {
        const json j = json::parse(s, nullptr, false);
        if (j.is_discarded()) return;
        Ideas found;
        for (Ideas some : {from_broadcasts(j, now), from_utility(j), from_digital(j), from_special(j),
                           from_volmet(j["v"].is_array() ? j["v"] : json()), from_aircraft(j, london),
                           from_local(j), from_reports(j["v"], j["v"])})
            found.insert(found.end(), some.begin(), some.end());
        for (const Idea& i : found) {
            CHECK(!i.choices.empty());
            for (const int64_t hz : i.choices) CHECK(can_receive(hz));
        }
        const auto w = ways(found, london);
        for (const Circuit& c : w) CHECK(c.mhz.size() <= 11);
    };
    const json one{{"rows", {romania}},
                   {"stations", {romania}},
                   {"families", {{{"here", true}, {"freqs", {{{"hz", 5'649'000}}}}}}},
                   {"v", {romania}}};
    hurt_values(one, [&](const std::string& s) {
        if (json::parse(s, nullptr, false).is_object()) all(s);
    });
}

// ---- How well

Idea idea(const std::string& id, const std::string& kind, int bars = 0, int unusual = 0) {
    Idea i;
    i.id = id;
    i.kind = kind;
    i.bars = bars;
    i.unusual = unusual;
    i.choices = {7'000'000};
    return i;
}

void bars() {
    Idea station = idea("s", "station");
    station.mode = "am";
    station.choices = {7'220'000, 9'500'000, 198'000'000};
    station.from = {{45, 25}};
    station.kilowatts = 100;
    Idea voice = station;
    voice.id = "v";
    voice.mode = "usb";
    voice.kilowatts = 0.1;
    Idea local = idea("l", "local", 3);
    Idea unknown = idea("u", "mystery");
    const Ideas all{station, voice, local, unknown};
    const auto w = ways(all, london);
    CHECK_EQ(w.size(), 1u);  // one place, one question
    CHECK(w[0].mhz == (std::vector<double>{7.22, 9.5}));
    // 1 kW is 5 dB over the noise on the first, and 12 on the second: with 100 kW 32, with 100 W 2.
    const Ideas got = with_bars(all, w, {{{5, 12}}});
    CHECK_EQ(got.size(), 2u);
    CHECK_EQ(got[0].id, "s");
    CHECK_EQ(got[0].hz, 9'500'000);
    CHECK_EQ(got[0].bars, 3);
    CHECK_EQ(got[1].id, "l");
    CHECK_EQ(got[1].bars, 3);
    CHECK_EQ(with_bars({voice}, w, {{{5, 16}}})[0].bars, 1);
    CHECK_EQ(with_bars({voice}, w, {{{90, 16}}})[0].bars, 4);
    CHECK(with_bars({voice}, w, {{{NAN, NAN}}}).empty());

    // Hams are all over the world: two of the twelve places have to be heard.
    Idea ham = idea("h", "voice");
    ham.mode = "cw";
    ham.kilowatts = 1;
    for (int i = 0; i < 12; ++i) ham.from.push_back({0, i * 20.0});
    const auto hw = ways({ham}, london);
    CHECK_EQ(hw.size(), 12u);
    Signals s(12, {{-50}});
    s[0][0][0] = 20;
    CHECK(with_bars({ham}, hw, s).empty());
    s[7][0][0] = 0;
    CHECK_EQ(with_bars({ham}, hw, s)[0].bars, 1);

    // More frequencies than the forecast takes at once.
    Idea many = station;
    many.choices.clear();
    for (int i = 0; i < 25; ++i) many.choices.push_back(3'000'000 + i * 1'000'000);
    size_t n = 0;
    for (const Circuit& c : ways({many}, london)) {
        CHECK(c.mhz.size() <= 11);
        n += c.mhz.size();
    }
    CHECK_EQ(n, 25u);

    CHECK_EQ(without_bars({station})[0].hz, 7'220'000);
    Ideas heard{got[0], got[1]};
    add_heard(heard, {9'501'000});
    CHECK_EQ(heard[0].bars, 4);
    CHECK_EQ(heard[1].bars, 3);
    add_heard(heard, {9'500'000});
    CHECK_EQ(heard[0].bars, 4);
}

// ---- Which ones

std::map<std::string, int> kinds(const Ideas& some, size_t from = 0) {
    std::map<std::string, int> n;
    for (size_t i = from; i < some.size() && i < from + at_once; ++i) ++n[some[i].kind];
    return n;
}

void the_twelve() {
    Ideas all;
    for (const char* kind : {"station", "mystery", "air_sea", "time", "digital", "morse", "voice"})
        for (int i = 0; i < 10; ++i)
            all.push_back(idea(kind + std::to_string(i), kind, kind == std::string("station") ? 4 : 2, i));
    const Ideas got = choose(all, true, {});
    CHECK_EQ(got.size(), all.size());
    for (const size_t page : {0u, 12u, 24u}) {
        const auto n = kinds(got, page);
        CHECK_EQ(n.size(), 7u);
        for (const auto& [kind, many] : n) CHECK(many <= 2);
    }
    CHECK_EQ(got[0].kind, "station");  // what comes in best is first
    CHECK_EQ(got[0].id, "station9");   // and of those, what is rarest
    for (size_t i = 1; i < at_once; ++i) CHECK(got[i - 1].bars >= got[i].bars);
    std::set<std::string> once;
    for (const Idea& i : got) once.insert(i.id);
    CHECK_EQ(once.size(), got.size());

    // Nothing but stations: then there are twelve of them.
    Ideas only;
    for (int i = 0; i < 20; ++i) only.push_back(idea("s" + std::to_string(i), "station", 3));
    CHECK_EQ(kinds(choose(only, true, {}))["station"], 12);

    // What this person has been to comes later, however well it comes in.
    const Ideas fresh = choose({idea("old", "station", 4), idea("new", "station", 2)}, false, {"old"});
    CHECK_EQ(fresh[0].id, "new");
    CHECK(choose({}, true, {}).empty());
}

void long_shots() {
    Ideas all;
    for (int i = 0; i < 20; ++i) all.push_back(idea("good" + std::to_string(i), "station", 3));
    for (int i = 0; i < 20; ++i) all.push_back(idea("weak" + std::to_string(i), "mystery", 1));
    const Ideas got = choose(all, false, {});
    CHECK_EQ(got[11].kind, "mystery");
    CHECK(got[11].long_shot);
    for (size_t i = 0; i < 11; ++i) CHECK(!got[i].long_shot);
    CHECK_EQ(got.size(), 22u);  // 11 and one, 9 and one
    CHECK_EQ(choose({idea("weak", "mystery", 1)}, true, {}).size(), 1u);
}

void shown() {
    const auto shows = [](const char* kind) {
        std::string all;
        for (const char* show : {"everything", "stations", "ham", "air_sea", "mysteries"})
            all += belongs_to(idea("", kind), show) ? '1' : '0';
        return all;
    };
    CHECK_EQ(shows("station"), "11000");
    CHECK_EQ(shows("local"), "11000");
    CHECK_EQ(shows("time"), "11000");
    CHECK_EQ(shows("digital"), "10100");
    CHECK_EQ(shows("air_sea"), "10010");
    CHECK_EQ(shows("mystery"), "10001");
}
}  // namespace

int main() {
    stations();
    the_others();
    ships_and_aircraft();
    nothing_breaks();
    bars();
    the_twelve();
    long_shots();
    shown();
    return checks_failed();
}
