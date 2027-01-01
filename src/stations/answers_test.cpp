// What the service answers, without the bus: names, questions, and the lists of Broadcasts.
#include <algorithm>

#include "broadcasts.hpp"
#include "callsigns.hpp"
#include "check.hpp"
#include "find.hpp"
#include "names.hpp"
#include "special.hpp"
#include "spots.hpp"
#include "world.hpp"

using namespace ox::stations;

constexpr time_t minute = 60, hour = 3600;

static std::string said(const Name& n) {
    return n.name + " / " + n.kind;
}
static std::string at(World& w, int64_t hz) {
    return said(name_at(hz, w.s));
}
// The names of a list's rows.
static std::string names_of(const json& rows) {
    std::string out;
    for (const auto& r : rows) out += (out.empty() ? "" : ", ") + r["name"].get<std::string>();
    return out;
}

// docs/images/station-names.png, with IO91WM as the grid square.
static void the_picture() {
    World w("IO91WM");
    CHECK_EQ(at(w, 93'500'000), "BBC Radio 4 / local");
    CHECK_EQ(at(w, 5'505'000), "Shannon Volmet / volmet");
    CHECK_EQ(at(w, 4'625'000), "The Buzzer / special");
    CHECK_EQ(at(w, 14'074'000), "FT8 / digital");
    CHECK_EQ(at(w, 14'250'000), "20m / band");
    CHECK_EQ(at(w, 2'000'000'000), " / band");
    const Name n = name_at(5'505'300, w.s);
    CHECK_EQ(n.detail, "English, to Europe");
    CHECK_EQ(n.mode, "usb");
    CHECK_EQ(n.hz, 5'505'000);
}

static void which_name_wins() {
    World w("IO91WM");
    // A memory wins, within the reach of its mode, and the nearer one of two.
    w.s.memories = {
        {1, 5'505'000, "Mine", "usb"}, {2, 5'505'200, "Mine too", "usb"}, {3, 7'005'000, "Morse", "cw"}};
    CHECK_EQ(at(w, 5'505'050), "Mine / memory");
    CHECK_EQ(at(w, 5'505'200), "Mine too / memory");
    CHECK_EQ(at(w, 5'505'100), "Mine too / memory");  // as near: the newer
    CHECK_EQ(at(w, 7'005'100), "Morse / memory");
    CHECK_EQ(at(w, 7'005'101), "40m / band");
    // Only what is on now counts: Radio Alfa is there from 10:00 to 12:00.
    CHECK_EQ(at(w, 9'500'000), "Radio Alfa / broadcast");
    CHECK_EQ(at(w, 9'502'000), "Radio Alfa / broadcast");
    CHECK_EQ(at(w, 9'502'001), "31m / band");
    w.set_time(picture_time + 100 * minute);
    CHECK_EQ(at(w, 9'500'000), "31m / band");
    // Nothing on air there: then the family of aircraft frequencies, first one of this part of the world.
    CHECK_EQ(at(w, 8'864'000), "NAT air traffic / aircraft");
    CHECK_EQ(at(w, 11'396'000), "CAR air traffic / aircraft");
    CHECK_EQ(said(name_at(11'396'000, World("QF56").s)), "EA air traffic / aircraft");
    // Activity, then birdies, then the marks. Digital reports share a dial, so they name nothing.
    w.s.spots = {{"N0CALL", 14'074'100, "usb", "", "", "", "", "", picture_time},
                 {"F0TEST", 7'074'000, "digital", "", "", "", "", "", 0}};
    w.s.birdies = {{14'074'000, {}}, {21'200'000, {}}};
    CHECK_EQ(at(w, 14'074'000), "N0CALL / activity");
    CHECK_EQ(at(w, 7'074'000), "FT8 / digital");
    CHECK_EQ(at(w, 21'200'150), "Birdie / birdie");
    CHECK_EQ(at(w, 21'200'151), "15m / band");
    w.s.spots.clear();
    CHECK_EQ(at(w, 14'074'000), "Birdie / birdie");
    CHECK_EQ(at(w, 14'060'000), "QRP / calling");
    for (const int64_t dial : {7'071'500, 14'071'500, 14'106'000}) {
        CHECK_EQ(at(w, dial), "Olivia / digital");
        CHECK_EQ(name_at(dial, w.s).hz, dial);
    }
    // Only some kinds.
    CHECK_EQ(said(name_at(5'505'000, w.s, {"volmet"})), "Shannon Volmet / volmet");
    CHECK_EQ(said(name_at(5'505'000, w.s, {"local", "digital"})), " / band");
    CHECK_EQ(said(name_at(14'074'000, w.s, {"digital"})), "FT8 / digital");
}

static void sharing_a_frequency() {
    // Several stations on a frequency: the one for listeners nearest to here.
    CHECK_EQ(said(name_at(5'000'000, World("FN42").s)), "WWV Colorado time signal / special");
    CHECK_EQ(said(name_at(5'000'000, World("QF56").s)), "HLA Taedok / special");
    CHECK_EQ(said(name_at(9'700'000, World("IO91").s)), "Rádio Golfe / broadcast");
    CHECK_EQ(said(name_at(9'700'000, World("QF56").s)), "Radio India / broadcast");
    // Weather broadcasts take turns: at 5 and 35 past, and at 15 and 45 past.
    World w("MK82", 1798711200 + 4 * hour);  // 14:00
    CHECK_EQ(at(w, 2'965'000), "Lima Volmet / volmet");
    w.set_time(w.s.now.now() + 6 * minute);
    CHECK_EQ(at(w, 2'965'000), "Kilo Volmet / volmet");
    w.set_time(w.s.now.now() + 9 * minute);
    CHECK_EQ(at(w, 2'965'000), "Lima Volmet / volmet");
    // A guest on somebody's transmitter.
    CHECK_EQ(said(name_at(6'300'000, World("IO91").s)), "Morning Guest / broadcast");
    CHECK_EQ(said(name_at(6'300'000, World("IO91", picture_time + 10 * minute).s)),
             "All Day Long / broadcast");
    // One without fixed times gives its name only when nobody else is there.
    CHECK_EQ(at(w, 9'600'000), "Radio Hotel / broadcast");
}

static void local_strength() {
    for (const char* grid : {"IO91", "IO91WM", "IO91WM56"})
        CHECK_EQ(said(name_at(93'500'000, World(grid).s)), "BBC Radio 4 / local");
    CHECK_EQ(said(name_at(93'500'000, World("").s)), "FM / band");
    CHECK_EQ(said(name_at(93'500'000, World("FN30").s)), "WAAA New York / local");
    CHECK_EQ(said(name_at(93'500'000, World("FN20FQ").s)), "WBBB Allentown / local");
    // One is there while the sun is up in Newark, and the other is heard the rest of the time.
    World w("FN20XR", 1798711200 + 7 * hour);  // noon in New York
    CHECK_EQ(at(w, 1'010'000), "WDAY Newark / local");
    CHECK(local_list({{"part", "am"}}, w.s)["part_time"]);
    w.set_time(1798711200 + 18 * hour);
    CHECK_EQ(at(w, 1'010'000), "WNIT Bronx / local");
    CHECK_EQ(names_of(local_list({{"part", "am"}, {"on_air", true}}, w.s)["stations"]), "WNIT Bronx");
    const json all = local_list(json::object(), World("IO91WM").s)["stations"];
    CHECK(all.size() > 20);
    CHECK_EQ(all[0]["mode"], "wfm");
    CHECK_EQ(all[0]["bars"], 4);
    CHECK_EQ(all.back()["mode"], "am");
    CHECK(std::is_sorted(all.begin(), all.end(), [](const json& a, const json& b) {
        return a["mode"] == b["mode"] && a["bars"] > b["bars"];
    }));
}

static void names_for_the_waterfall() {
    World w("IO91WM");
    w.s.memories = {{1, 5'505'100, "Mine", "usb"}};
    w.s.birdies = {{5'100'000, {}}};
    const auto show = [&](const Kinds& kinds, size_t max) {
        std::string out;
        for (const Name& n : names_between(4'900'000, 5'600'000, w.s, kinds, max))
            out += n.name + " " + std::to_string(n.hz / 100) + ", ";
        return out;
    };
    const std::string all = show({}, 100);
    CHECK(all.starts_with("WWV Colorado time signal 50000, "));  // the one of the two that is named there
    CHECK(all.find("Birdie 51000, ") != std::string::npos);
    CHECK(all.find("Mine 55051, ") != std::string::npos);
    CHECK(all.find("Shannon") == std::string::npos);  // the memory is so near that it has this place
    CHECK_EQ(show({"birdie", "memory"}, 100), "Birdie 51000, Mine 55051, ");
    CHECK_EQ(show({}, 1), "Mine 55051, ");  // of too many, the more important
    CHECK_EQ(show({}, 0), "");
}

static void questions() {
    World w("IO91WM");
    const auto ask = [&](const json& q) { return find(q, w.s); };
    // When is The Buzzer on?
    json a = ask({{"text", "buzzer"}});
    CHECK_EQ(a["total"], 1);
    CHECK_EQ(a["rows"][0]["on"], 1);
    CHECK(a["rows"][0]["next"].is_null());  // it never stops
    CHECK_EQ(a["rows"][0]["freqs"][0]["stop"], 1440);
    // Which stations are in Romania? By name, by either code, and in any letters.
    for (const char* c : {"Romania", "romania", "ROU", "RO"})
        CHECK_EQ(names_of(ask({{"country", c}})["rows"]), "Radio Alfa, Radio Bravo");
    CHECK_EQ(ask({{"country", "UK"}})["rows"], ask({{"country", "GB"}})["rows"]);
    CHECK_EQ(ask({{"country", "Atlantis"}})["total"], 0);
    // What can I hear in English now, at my part of the world?
    a = ask({{"language", "english"}, {"on", "now"}, {"for_here", true}, {"kinds", {"broadcast"}}});
    CHECK_EQ(names_of(a["rows"]), "Radio Alfa");
    CHECK_EQ(a["rows"][0]["freqs"].size(), 1u);
    CHECK_EQ(a["rows"][0]["freqs"][0]["hz"], 11'900'000);
    CHECK_EQ(ask({{"language", "Klingon"}})["total"], 0);
    // What starts in the next hour?
    a = ask({{"order", "next"}, {"kinds", {"broadcast"}}, {"max", 1}});
    CHECK_EQ(names_of(a["rows"]), "Radio Bravo");
    CHECK_EQ(a["rows"][0]["next"], picture_time + 20 * minute);
    CHECK(a["total"] > 100);
    // What will be on at 18:30?
    a = ask({{"on", picture_time + 490 * minute}, {"text", "alfa"}});
    CHECK_EQ(a["rows"][0]["freqs"][0]["lang"], "English");
    CHECK_EQ(a["rows"][0]["freqs"][0]["start"], 1080);
    // A frequency, in every way people write one.
    for (const char* f : {"5505", "5.505", "5505 kHz", "5.505 MHz"})
        CHECK_EQ(names_of(ask({{"text", f}, {"kinds", {"volmet"}}})["rows"]).substr(0, 14), "Shannon Volmet");
    CHECK_EQ(names_of(ask({{"text", "93.5"}})["rows"]), "BBC Radio 4");
    CHECK_EQ(names_of(ask({{"text", "1071"}})["rows"]), "Radio Juliett");
    // Words in any order and without accents, also from what one hears.
    CHECK_EQ(names_of(ask({{"text", "golfe radio"}})["rows"]), "Rádio Golfe");
    CHECK_EQ(names_of(ask({{"text", "coded order buzz"}})["rows"]), "The Buzzer");
    // One row for a station with several frequencies, and a part of the spectrum.
    a = ask({{"text", "bbc radio 4"}});
    CHECK_EQ(a["rows"][0]["name"], "BBC Radio 4");
    CHECK(a["rows"][0]["freqs"].size() >= 2);
    CHECK_EQ(names_of(ask({{"from", 6'000'000},
                           {"to", 6'200'000},
                           {"kinds", {"broadcast"}},
                           {"order", "frequency"}})["rows"]),
             "Radio Charlie, Radio Delta, Radio Foxtrot");
    // Every page is part of the same list.
    const json whole = ask({{"order", "name"}, {"max", 60}}),
               later = ask({{"order", "name"}, {"skip", 50}, {"max", 10}});
    CHECK_EQ(whole["rows"][55], later["rows"][5]);
    // An unclear question has an empty answer.
    for (const json& q : std::vector<json>{{{"text", "zzzz"}},
                                           {{"kinds", {"what"}}},
                                           {{"from", 9}, {"to", 1}},
                                           {{"skip", 99999}},
                                           {{"max", -5}},
                                           {{"on", -1}, {"text", "foxtrot"}}})
        CHECK(ask(q)["rows"].empty());
}

static void one_station_whole() {
    World w("IO91WM");
    json s = one_station({{"id", "Radio Alfa/ROU"}}, w.s);
    CHECK_EQ(s["name"], "Radio Alfa");
    CHECK_EQ(s["country"], "Romania");
    // Hours in a row are one time, and two languages at the same hours are one row. On air first.
    CHECK_EQ(s["freqs"].size(), 3u);
    CHECK_EQ(s["freqs"][0]["hz"], 9'500'000);
    CHECK_EQ(s["freqs"][0]["start"], 600);
    CHECK_EQ(s["freqs"][0]["stop"], 720);
    CHECK_EQ(s["freqs"][0]["target"], "the Far East");
    CHECK_EQ(s["freqs"][1]["lang"], "English and Spanish");  // German is for Saturday and Sunday
    CHECK_EQ(s["freqs"][1]["days"], "Mo-Fr");
    CHECK_EQ(s["freqs"][1]["on"], true);
    CHECK(s["freqs"][1]["next"].is_null());  // until it's off again
    CHECK_EQ(s["best"], 1);                  // the one that is aimed at here
    CHECK_EQ(s["freqs"][2]["on"], false);
    CHECK_EQ(s["freqs"][2]["next"], picture_time + 460 * minute);
    CHECK_EQ(one_station({{"id", "Radio Alfa/ROU"}, {"on", "now"}}, w.s)["freqs"].size(), 2u);
    CHECK_EQ(one_station({{"name", "the buzzer"}}, w.s)["text"].get<std::string>().substr(0, 6), "A buzz");
    CHECK_EQ(one_station({{"name", "Rádio India"}}, w.s)["freqs"][0]["site"], "New Zealand");
    CHECK_EQ(one_station({{"name", "Radio Delta"}}, w.s)["freqs"][0]["digital"], true);
    CHECK_EQ(one_station({{"name", "Radio Hotel"}}, w.s)["freqs"][0]["sure"], false);
    CHECK_EQ(one_station({{"name", "Radio Hotel"}}, w.s)["freqs"][0]["on"], false);
    // Two lines at the same hours: what's said about them fits both, and while one is on, that one.
    s = one_station({{"name", "twice at once"}}, w.s);
    CHECK_EQ(s["freqs"].size(), 1u);
    CHECK_EQ(s["freqs"][0]["days"], "Su, 1st Sa");
    CHECK_EQ(one_station({{"name", "now and then"}}, w.s)["freqs"][0]["digital"], true);
    CHECK_EQ(one_station({{"name", "now and then"}},
                         World("IO91WM", picture_time + 24 * hour).s)["freqs"][0]["digital"],
             false);
    // Five days without a break: it begins again on Monday.
    CHECK_EQ(find({{"text", "all week long"}}, w.s)["rows"][0]["next"],
             picture_time - 620 * minute + 96 * hour);
    CHECK(one_station({{"id", "nobody"}}, w.s).is_null());
    CHECK(one_station(json::object(), w.s).is_null());
}

static void global() {
    World w("IO91WM");
    json a = global_list({{"on_air", true}, {"part", "sw"}, {"search", "radio"}}, w.s);
    CHECK_EQ(names_of(a["stations"]), "Radio Alfa, Radio Delta, Rádio Golfe, Radio India");
    CHECK_EQ(a["total"], 4);
    const json alfa = a["stations"][0];
    CHECK_EQ(alfa["id"], "Radio Alfa/ROU");
    CHECK_EQ(alfa["on"], 2);
    CHECK_EQ(alfa["best"], 1);
    // With all times, one that is off shows what comes next, and those of a country that are on come first.
    a = global_list({{"country", "ROU"}}, w.s);
    CHECK_EQ(a["stations"][1]["freqs"][0]["next"], picture_time + 20 * minute);
    w.set_time(picture_time + 30 * minute);
    CHECK_EQ(global_list({{"search", "radio b"}}, w.s)["stations"][0]["on"], 1);
    w.set_time(picture_time + 130 * minute);
    CHECK_EQ(names_of(global_list({{"country", "ROU"}}, w.s)["stations"]), "Radio Alfa, Radio Bravo");
    CHECK_EQ(
        names_of(global_list({{"part", "mw"}}, w.s)["stations"]).find("Radio Juliett") != std::string::npos,
        true);
    CHECK_EQ(global_list({{"from", 3}, {"max", 2}}, w.s)["stations"].size(), 2u);
    // The frequencies of aircraft are in a list of their own.
    CHECK(names_of(global_list({{"max", 500}}, w.s)["stations"]).find("Volmet Europe") == std::string::npos);

    a = country_list({{"on_air", true}, {"part", "mw"}}, w.s);
    CHECK_EQ(names_of(a["countries"]), "India");
    a = country_list(json::object(), w.s);
    const json romania = *std::find_if(a["countries"].begin(), a["countries"].end(),
                                       [](const json& c) { return c["iso"] == "RO"; });
    CHECK_EQ(romania["stations"], 2);
    CHECK_EQ(romania["on"], 0);
}

static void special() {
    World w("IO91WM");
    const json guide = special_list(json::object(), w.s)["stations"];
    // On now by when they end, then the next 24 hours in order, then all day, then those without times.
    std::vector<std::string> when;
    time_t last = 0;
    for (const auto& r : guide) {
        const std::string is = r["when"];
        if (when.empty() || when.back() != is) when.push_back(is), last = 0;
        const time_t t = is == "on" ? r["stop"] : r["start"];
        CHECK(t >= last);
        last = t;
        if (is == "on") CHECK(r["start"] <= picture_time && r["stop"] > picture_time);
        if (is == "next") CHECK(r["start"] > picture_time);
        CHECK(r["best"] < r["freqs"].size());
        CHECK(!r["text"].get<std::string>().empty());
        CHECK(!one_station({{"id", r["id"]}}, w.s).is_null());
    }
    CHECK(when.back() == "no_times" && std::find(when.begin(), when.end(), "all_day") != when.end());
    const auto buzzer =
        std::find_if(guide.begin(), guide.end(), [](const json& r) { return r["name"] == "The Buzzer"; });
    CHECK(buzzer != guide.end() && (*buzzer)["when"] == "all_day" && (*buzzer)["iso"] == "RU");

    const json kinds = special_list({{"view", "kinds"}}, w.s)["kinds"];
    // Nothing in this small world is jammed, so there's no line for jammers. The same goes for the number stations when
    // the lists were made without them.
    CHECK_EQ(kinds.size(), 5u);
    CHECK_EQ(kinds[0]["kind"], "numbers");
    for (const auto& k : kinds) {
        CHECK(k["kind"] != "jammer" && k["stations"] > 0);
        const json rows = special_list({{"view", "kinds"}, {"kind", k["kind"]}}, w.s)["stations"];
        CHECK_EQ(k["stations"], rows.size());
        CHECK_EQ(k["on"], std::count_if(rows.begin(), rows.end(), [](const json& r) {
                     return r["when"] == "on" || r["when"] == "all_day";
                 }));
    }
}

static void aircraft_and_weather() {
    World w("IO91WM");
    const json a = aircraft_list(json::object(), w.s);
    CHECK_EQ(a["area"], "europe");
    CHECK_EQ(a["families"][0]["name"], "Aviation weather, Europe");
    CHECK_EQ(a["families"][0]["short"], "Volmet Europe");
    CHECK_EQ(a["families"][0]["freqs"][1]["on"], "Shannon Volmet");
    CHECK_EQ(a["families"][0]["freqs"][0]["on"], "");
    CHECK_EQ(aircraft_list({{"area", "airlines"}}, w.s)["families"].size(), 1u);
    CHECK_EQ(aircraft_list({{"area", "all"}}, w.s)["families"].size(), 31u);
    CHECK_EQ(World("KG33").s.aircraft_area, "africa");

    // The nearest first. 2965 kHz has two that take turns.
    json v = volmet_list(w.s, false);
    CHECK_EQ(names_of(v), "Shannon, Kilo, Lima");
    CHECK_EQ(v[0]["freqs"][v[0]["best"].get<size_t>()]["hz"], 8'957'000);
    CHECK_EQ(volmet_list(w.s, true)[0]["freqs"][1]["hz"], 5'505'000);
    CHECK_EQ(volmet_list(w.s, true)[0]["best"], 1);
    CHECK_EQ(v[0]["freqs"][0]["on"], true);
    CHECK_EQ(v[1]["freqs"][0]["on"], false);
    CHECK_EQ(v[1]["freqs"][0]["next"], picture_time + 15 * minute);
    CHECK_EQ(v[2]["freqs"][0]["next"], picture_time + 175 * minute);  // from 13:00, at 13:15
    w.set_time(picture_time + 19 * minute);
    CHECK_EQ(volmet_list(w.s, false)[1]["freqs"][0]["on"], true);
    w.set_time(picture_time + 20 * minute);
    CHECK_EQ(volmet_list(w.s, false)[1]["freqs"][0]["on"], false);
}

static void places() {
    const World w("");
    const auto place = [&](const char* grid, const char* cc = "") { return find_place(&w.towns, grid, cc); };
    Place p = place("IO91WM");
    CHECK(p.sure && p.cc == "GB" && p.country == "United Kingdom" && p.zone == "Europe/London" &&
          p.town == "London" && p.region == 1);
    CHECK(place("JO01CK").town == "Dartford");
    CHECK(place("FN30AS").region == 2);
    // The nearest town is 300 km away, and in the middle of the ocean there is none at all.
    CHECK(place("IO51AA").town == "Dublin" && place("IO51AA").cc == "IE");
    p = place("GN30AA");
    CHECK(p.town.empty() && p.cc.empty() && p.at && p.region == 2);
    // The nearest town of JO30 is a German one, but the square is only roughly known.
    p = place("JO30");
    CHECK(!p.sure && p.cc == "DE" && p.whole_square);
    // Only a country: its capital for the clock and the region, but no grid square.
    p = place("", "NZ");
    CHECK(p.at && p.zone == "Pacific/Auckland" && p.region == 3 && p.grid.empty() && !p.grid_known);
    // On the other side of the line where the date changes.
    p = place("RH93XF");
    CHECK_EQ(p.town, "Somosomo");
    // Across a border the chosen country counts, with its own clock.
    p = place("JO30BR", "NL");
    CHECK(p.cc == "NL" && p.grid_known);
    p = place("");
    CHECK(!p.at && !p.sure && p.cc.empty() && p.region == 1);
    for (const char* wrong : {"IO", "XX99", "IO91ZZ", "hello"}) CHECK(!place(wrong).at);
    CHECK(find_place(nullptr, "IO91WM", "GB").at.has_value());  // without the towns there is still the square

    const auto town = [&](const char* text) {
        std::string out;
        for (const Town& t : find_towns(w.towns, text, 20)) out += t.name + " " + t.cc + ", ";
        return out;
    };
    CHECK_EQ(town("london"),
             "London GB, London CA, Londonderry GB, ");  // whole names first, then the biggest
    CHECK_EQ(town("KOLN"), "Köln DE, ");
    CHECK_EQ(town("Köln"), "Köln DE, ");
    CHECK_EQ(town("Cologne"), "Köln DE, ");
    CHECK_EQ(town("New York"), "New York City US, ");
    CHECK_EQ(town("l"), "");
    CHECK_EQ(town("%' OR 1=1 --"), "");
    CHECK_EQ(find_towns(w.towns, "london", 1)[0].grid, "IO91WM");
}

static void callsigns() {
    const World w("");
    const auto country = [&](const char* call) {
        const auto c = country_of(w.db, call);
        return c ? c->name : "";
    };
    CHECK_EQ(country("N0CALL"), "United States");
    CHECK_EQ(country(" <n0call> "), "United States");
    CHECK_EQ(country("F/N0CALL"), "France");
    CHECK_EQ(country("N0CALL/F"), "France");
    for (const char* ending : {"N0CALL/P", "N0CALL/9", "N0CALL/QRP", "N0CALL/M/P"})
        CHECK_EQ(country(ending), "United States");
    CHECK_EQ(country("N0CALL/LH"), "England");  // a whole call with its own country
    CHECK_EQ(country("F0TEST"), "United States");
    CHECK_EQ(country("3D22"), "France");   // a whole call, though it looks like one of CB
    CHECK_EQ(country("IT9CALL"), "Italy");  // Sicily counts to Italy
    for (const char* none :
         {"N0CALL/MM", "N0CALL/AM", "<...>", "1A123", "26AT101", "", "/", "///", "QQ0QQ", "\xff\xfe"})
        CHECK_EQ(country(none), "");
    CHECK_EQ(country_of(w.db, "DL0CALL")->iso, "DE");
}

static void reports_from_the_internet() {
    std::vector<Spot> spots;
    const time_t now = picture_time;
    add_spots(spots,
              {{{"call", "N0CALL/P"},
                {"hz", 14'285'000},
                {"mode", "usb"},
                {"time", now - 60},
                {"kind", "hill"},
                {"reference", "W0/AA-001"},
                {"place", "A hill"}}},
              now);
    add_spots(spots, {{{"call", "N0CALL/P"}, {"hz", 14'285'400}, {"mode", "usb"}, {"time", now}}}, now);
    CHECK_EQ(spots.size(), 1u);
    CHECK_EQ(spots[0].hz, 14'285'400);
    CHECK_EQ(spots[0].reference, "W0/AA-001");  // a later report that doesn't mention the hill
    add_spots(spots, {{{"call", "N0CALL/P"}, {"hz", 7'030'000}, {"mode", "cw"}, {"time", now - 30}}}, now);
    CHECK_EQ(spot_list({{"band", "40m"}}, spots, 1).size(), 1u);
    CHECK_EQ(spot_list({{"kind", "hill"}}, spots, 1).size(), 1u);
    CHECK_EQ(spot_list({{"max", 1}}, spots, 1)[0]["band"], "20m");  // the newest first
    add_spots(spots,
              {{{"call", "N0CALL/P"}, {"hz", 7'030'000}, {"mode", "cw"}, {"time", now}, {"over", true}}},
              now);
    CHECK_EQ(spots.size(), 1u);
    CHECK(!drop_old_spots(spots, now + hour - 1));
    CHECK(drop_old_spots(spots, now + hour));
    CHECK(spots.empty());

    // Anyone can write a report.
    const auto good = [&](json changes) {
        json r{{"call", "N0CALL"}, {"hz", 14'285'000}, {"mode", "usb"}, {"time", now}};
        r.update(changes);
        std::vector<Spot> to;
        add_spots(to, json::array({r}), now);
        return to.size() == 1;
    };
    CHECK(good(json::object()));
    for (const json& bad : std::vector<json>{{{"call", "<b>N0"}},
                                             {{"call", ""}},
                                             {{"call", "NOCALL"}},
                                             {{"call", "N0CALL/PORTABLE"}},  // cut off it would be another
                                             {{"call", 5}},
                                             {{"hz", "14285000"}},
                                             {{"hz", -1}},
                                             {{"hz", 9e18}},
                                             {{"hz", 1'000'000'000}},
                                             {{"mode", "bogus"}},
                                             {{"time", now + 3600}},
                                             {{"time", now - 3600}},
                                             {{"time", nullptr}}})
        CHECK(!good(bad));
    add_spots(spots, json::array({nullptr, 5, "x", json::array(), json::object()}), now);
    add_spots(spots, "no list", now);
    CHECK(spots.empty());
    json many = json::array();
    for (int i = 0; i < 3000; ++i)
        many.push_back({{"call", "N" + std::to_string(i % 10) + "A" +
                                     std::string(1, static_cast<char>('A' + i / 100 % 26))},
                        {"hz", 14'000'000 + i * 2000},
                        {"mode", "usb"},
                        {"time", now},
                        {"note", std::string(100000 / (i + 1), 'x') + "\x1b[31m\n"}});
    add_spots(spots, many, now);
    CHECK(spots.size() <= most_spots && spots.size() > 100);
    CHECK_EQ(spots[0].note.size(), 80u);
    for (const Spot& s : spots) CHECK(s.note.find('\x1b') == std::string::npos);
}

int main() {
    the_picture();
    which_name_wins();
    sharing_a_frequency();
    local_strength();
    names_for_the_waterfall();
    questions();
    one_station_whole();
    global();
    special();
    aircraft_and_weather();
    places();
    callsigns();
    reports_from_the_internet();
    return checks_failed();
}
