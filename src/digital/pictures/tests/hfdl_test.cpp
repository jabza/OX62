// Aircraft: what counts in dumphfdl's lines, what it does when the program fails, and the program itself on
// sound that we made. tools/decoders/dumphfdl.sh builds it; without it that last part is left out.
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include "check.hpp"
#include "digital/pictures/aircraft.hpp"
#include "digital/pictures/ground_stations.hpp"
#include "digital/pictures/hfdl_reader.hpp"
#include "made_hfdl.hpp"
#include "until.hpp"

using namespace ox;
using namespace ox::digital;

namespace {
json line(const json& data, const std::string& icao = "ABC123") {
    json lpdu{{"err", false}, {"src", {{"type", "Aircraft"}, {"id", 5}}}, {"hfnpdu", data}};
    if (!icao.empty()) lpdu["src"]["ac_info"] = {{"icao", icao}};
    return {{"hfdl", {{"freq", 8'942'000}, {"lpdu", lpdu}}}};
}

json acars(const std::string& flight, const std::string& registration, const std::string& text) {
    return {
        {"err", false},
        {"acars",
         {{"err", false}, {"crc_ok", true}, {"flight", flight}, {"reg", registration}, {"msg_text", text}}}};
}

json place(const std::string& flight, double lat, double lon) {
    return {{"err", false}, {"flight_id", flight}, {"pos", {{"lat", lat}, {"lon", lon}}}};
}

const std::optional<Position> london = Position{51.5, -0.1};

void what_counts() {
    AircraftHeard heard;
    CHECK(heard.hear(line(acars("XX0123", ".XX-ABC", "REQUEST WX\r\nEINN EIDW\x01 ")).dump(), 1000));
    json list = heard.aircraft(1001, london), messages = heard.messages();
    CHECK_EQ(list.size(), 1u);
    CHECK_EQ(list[0]["flight"], "XX0123");
    CHECK_EQ(list[0]["registration"], "XX-ABC");
    CHECK_EQ(list[0]["text"], "REQUEST WX EINN EIDW");
    CHECK_EQ(messages[0]["text"], "REQUEST WX\nEINN EIDW");
    CHECK(list[0]["lat"].is_null() && list[0]["km"].is_null());
    CHECK_EQ(list[0]["count"], 1);

    // The same aircraft says where it is, with another way of writing its flight.
    CHECK(heard.hear(line(place("XX123 ", 51.25, -34.5)).dump(), 1010));
    list = heard.aircraft(1011, london);
    CHECK_EQ(list.size(), 1u);
    CHECK_EQ(list[0]["lat"], 51.25);
    CHECK_EQ(list[0]["direction"], "W");
    CHECK(list[0]["km"] > 2300 && list[0]["km"] < 2400);
    CHECK_EQ(list[0]["text"], "REQUEST WX EINN EIDW");
    CHECK(heard.aircraft(1011, {})[0]["km"].is_null());

    // One that has only said where it is. 180, 180 is how it says that it doesn't know.
    CHECK(heard.hear(line(place("YY9", 41.6, -4.1), "").dump(), 1020));
    CHECK(heard.hear(line(place("ZZ9", 180, 180), "").dump(), 1021));
    list = heard.aircraft(1022, london);
    CHECK_EQ(list.size(), 3u);
    CHECK_EQ(list[0]["flight"], "ZZ9");
    CHECK(list[0]["lat"].is_null());
    CHECK_EQ(list[1]["text"], "Position 41.6 N, 4.1 W");
    CHECK_EQ(list[1]["direction"], "S");

    // The places it plans to be at are none, and neither are those of a damaged report.
    json tags = json::array({{{"predicted_route", {{"next_wpt", {{"lat", 1.0}, {"lon", 2.0}}}}}},
                             {{"basic_report", {{"lat", 60.5}, {"lon", -20.25}}}}});
    json report = acars("AA1", "AA-1", "");
    report["acars"]["arinc622"] = {{"crc_ok", true}, {"adsc", {{"err", false}, {"tags", tags}}}};
    heard.hear(line(report, "111111").dump(), 1030);
    CHECK_EQ(heard.aircraft(1031, {})[0]["lat"], 60.5);
    report["acars"]["arinc622"]["crc_ok"] = false;
    report["acars"]["reg"] = "BB-2", report["acars"]["flight"] = "BB2";
    heard.hear(line(report, "222222").dump(), 1032);
    CHECK(heard.aircraft(1033, {})[0]["lat"].is_null());

    // Damaged ones aren't messages, and a ground station's signal isn't an aircraft.
    const size_t before = heard.messages().size();
    json bad = acars("CC3", "CC-3", "NOT THIS");
    bad["acars"]["crc_ok"] = false;
    heard.hear(line(bad, "").dump(), 1040);
    CHECK(heard.hear(R"({"hfdl":{"spdu":{"err":false}}})", 1041));
    CHECK(!heard.hear(R"({"hfdl":{"lpdu":{"err":true}}})", 1042));
    CHECK_EQ(heard.messages().size(), before);

    CHECK(!heard.aircraft(1010 + 1799, {}).empty());
    CHECK(heard.aircraft(1040 + 1801, {}).empty());
    CHECK_EQ(heard.said(), before);
}

void too_much_and_nonsense() {
    AircraftHeard heard;
    for (int i = 0; i < 300; ++i)
        heard.hear(
            line(acars("F" + std::to_string(i), "R-" + std::to_string(i), std::string(5000, 'A')), "").dump(),
            1000 + i);
    CHECK_EQ(heard.aircraft(1300, {}).size(), 64u);
    CHECK_EQ(heard.aircraft(1300, {})[0]["flight"], "F299");
    CHECK_EQ(heard.messages().size(), 100u);
    CHECK(heard.messages()[0]["text"].get<std::string>().size() <= 2000);
    for (
        const char* s :
        {"", "{", "[]", "null", "7", "\"hfdl\"", R"({"hfdl":7})", R"({"hfdl":{"lpdu":[1,2]}})",
         R"({"hfdl":{"lpdu":{"err":0}}})",
         R"({"hfdl":{"lpdu":{"err":false,"hfnpdu":{"err":false,"pos":{"lat":"x"}}}}})",
         R"({"hfdl":{"lpdu":{"err":false,"hfnpdu":{"err":false,"flight_id":7,"pos":{"lat":1e999,"lon":0}}}}})",
         R"({"hfdl":{"lpdu":{"err":false,"hfnpdu":{"err":false,"acars":{"err":false,"crc_ok":true,"flight":null,"arinc622":{"crc_ok":true,"adsc":{"err":false,"tags":{"a":1}}}}}}}})",
         "\xff\xfe\x00"})
        heard.hear(s, 1400);
    heard.hear(std::string(100'000, '['), 1400);
    CHECK_EQ(heard.messages().size(), 100u);
}

void stations() {
    CHECK_EQ(ground_stations().size(), 16u);
    CHECK_EQ(nearest_ground_station(nullptr).name, "Shannon, Ireland");
    const Position sydney{-33.9, 151.2};
    CHECK_EQ(nearest_ground_station(&sydney).name, "Auckland, New Zealand");
    const GroundStation& shannon = *ground_station(7);
    CHECK_EQ(best_first(shannon, true).front(), 10081);
    CHECK_EQ(best_first(shannon, false).front(), 5547);
    CHECK_EQ(best_first(shannon, false).size(), shannon.khz.size());
    CHECK(ground_station(12) == nullptr);
    CHECK_EQ(direction({51, 0}, {60, 0}), "N");
    CHECK_EQ(direction({51, 0}, {51, 1}), "E");
    CHECK_EQ(direction({0, 179}, {-1, -180}), "SE");
}

// A program that writes too long a line, then half of one and a good one, and then crashes.
struct Pretend {
    Pretend() {
        char folder[] = "/tmp/ox62-hfdl-XXXXXX";
        path = std::string(mkdtemp(folder)) + "/program";
        std::ofstream(path)
            << "#!/bin/sh\necho \"$@\" >> " << path
            << ".log\nhead -c 40000 /dev/zero | tr '\\0' x\necho\nprintf '{\"a\":'\nsleep 0.05\necho '1}'\n"
               "dd of=/dev/null bs=8 count=100 2>/dev/null\nkill -SEGV $$\n";
        chmod(path.c_str(), 0755);
        setenv("OX62_DUMPHFDL", path.c_str(), 1);
    }
    ~Pretend() {
        for (const std::string& f : {path, path + ".log"}) unlink(f.c_str());
        rmdir(path.substr(0, path.rfind('/')).c_str());
    }
    std::vector<std::string> begun() const {
        std::ifstream in(path + ".log");
        std::vector<std::string> out;
        for (std::string l; std::getline(in, l);) out.push_back(l);
        return out;
    }
    std::string path;
};

void a_program_that_fails() {
    Pretend program;
    Loop loop;
    std::vector<std::string> lines;
    int64_t hz = 8'942'000;
    HfdlReader reader(loop, [&] { return hz; }, [&](const std::string& l) { lines.push_back(l); });
    const Samples s = noise(0.02, 0.1f);
    const auto sound = loop.every(Millis(20), [&] { reader.hear({0, false, s}); });
    CHECK(wait_for(loop, 8000, [&] { return lines.size() >= 2; }));
    CHECK(!lines.empty() && lines[0] == "{\"a\":1}");
    // It was begun again a second later, and no sooner.
    CHECK(program.begun().size() >= 2 && program.begun().size() <= 5);
    hz = 6'532'000;
    reader.moved();
    CHECK(wait_for(loop, 5000, [&] { return program.begun().back().ends_with(" 6532.000"); }));
    // There is none at all: nothing happens.
    setenv("OX62_DUMPHFDL", "/nowhere/program", 1);
    reader.moved();
    const size_t before = lines.size();
    CHECK(!wait_for(loop, 1500, [&] { return lines.size() > before; }));
    loop.cancel(sound);
}

void the_real_one(const std::string& path) {
    setenv("OX62_DUMPHFDL", path.c_str(), 1);
    Loop loop;
    AircraftHeard heard;
    HfdlReader reader(
        loop, [] { return int64_t{8'942'000}; }, [&](const std::string& l) { heard.hear(l, 1000); });
    Samples s = noise(0.5, 0.02f);
    append(s, sent_hfdl(from_aircraft(5, 7, {acars_from("XX-ABC", "XX0123", "REQUEST WEATHER FOR EINN")})));
    append(s, noise(0.6, 0.02f, 2));
    append(s, sent_hfdl(from_aircraft(6, 7, {place_from("XY456", 51.2, -34.6)})));
    append(s, noise(1.5, 0.02f, 3));
    for (const auto& [what, bad] : nasty(2)) append(s, bad);
    // Clicks in absolute silence make it deaf for some seconds. Clicks in noise, as a radio has them, don't.
    append(s, noise(20, 0.02f, 4));
    append(s, sent_hfdl(from_aircraft(9, 7, {acars_from("XZ-DEF", "XZ0789", "STILL HERE")})));
    append(s, noise(2, 0.02f, 5));
    in_pieces(s, 0, [&](double time, auto piece) { reader.hear({time, false, piece}); });
    CHECK(wait_for(loop, 20'000,
                   [&] { return heard.messages().size() >= 2 && heard.aircraft(1000, {}).size() >= 3; }));
    std::printf("%s\n", heard.aircraft(1000, london).dump().c_str());
    const json list = heard.messages();
    if (!CHECK_EQ(list.size(), 2u)) return;
    CHECK_EQ(list[1]["flight"], "XX0123");
    CHECK_EQ(list[1]["registration"], "XX-ABC");
    CHECK_EQ(list[1]["text"], "REQUEST WEATHER FOR EINN");
    CHECK_EQ(list[0]["text"], "STILL HERE");
    for (const json& a : heard.aircraft(1000, london))
        if (a["flight"] == "XY456")
            CHECK(std::abs(a["lat"].get<double>() - 51.2) < 0.001 && a["direction"] == "W");
}
}  // namespace

int main() {
    const char* given = std::getenv("OX62_DUMPHFDL");
    const std::string real = given ? given : "";
    what_counts();
    too_much_and_nonsense();
    stations();
    a_program_that_fails();
    if (!real.empty())
        the_real_one(real);
    else
        std::puts("OX62_DUMPHFDL isn't set, so the real program wasn't tried.");
    return checks_failed();
}
