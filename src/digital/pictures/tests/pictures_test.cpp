// This part through the doors of the service, with a pretend radio: a picture from the air into the list, one
// of the person's own and out again, a chart, a ship warning, the aircraft, and what is refused to whom.
#include <sys/stat.h>

#include <cstdlib>
#include <fstream>
#include <iterator>

#include "digital/pictures/sstv/sstv_next.hpp"
#include "digital/pictures/sstv_sender.hpp"
#include "made_chart.hpp"
#include "made_navtex.hpp"
#include "tap.hpp"

using namespace ox;
using namespace ox::digital;
namespace fs = std::filesystem;

namespace {
Samples robot_36(double loud = 0.3) {
    Raster card = picture_to_send({"Robot 36\nCQ CQ SSTV\nN0CALL", ""}).value();
    const sstv_mode* mode = nullptr;
    for (int i = 0; i < sstv_mode_count(); ++i)
        if (std::string(sstv_mode_at(i)->name) == "Robot 36") mode = sstv_mode_at(i);
    const image in{card.w, card.h, card.dots.data()};
    long n = 0;
    float* s = sstv_encode(mode, &in, rate, 0, &n);
    Samples out(s, s + n);
    std::free(s);
    for (float& x : out) x *= static_cast<float>(loud);
    return out;
}

std::string file_in(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

void from_the_air() {
    Bench b;
    CHECK(b.display.look("pictures").at("pictures").empty());
    CHECK_EQ(b.display.listen("start_now"), "Open SSTV first.");
    b.open("sstv");
    CHECK(b.until([&] { return b.radio.state["hz"] == 14'230'000 && b.radio.state["mode"] == "usb-d"; }));
    const Samples s = robot_36();
    const double began = b.time;
    b.hear(Samples(s.begin(), s.begin() + 20 * rate));
    CHECK(b.until([&] { return b.part("picture_now", "percent") > 30; }));
    const json now = b.display.look("pictures").at("now");
    CHECK_EQ(now["kind"], "Robot 36");
    CHECK(now["left_s"] > 5 && now["left_s"] < 30);
    CHECK_EQ(b.display.state("doing"), "reading");
    CHECK_EQ(b.display.listen("start_now"), "A picture is already coming in.");
    const std::string file = now["file"];
    CHECK_EQ(b.display.ask(Door::change, "picture_delete", {{"file", file}}),
             "Wait until the whole picture is here.");
    b.hear(Samples(s.begin() + 20 * rate, s.end()));
    b.hear(noise(3, 0.003f));
    CHECK(b.until([&] { return b.display.look("picture_now").is_null(); }));
    CHECK(b.until([&] { return b.part("pictures", "pictures")[0]["complete"] == true; }));
    json saved = b.part("pictures", "pictures");
    CHECK_EQ(saved.size(), 1u);
    CHECK_EQ(saved[0]["file"], file);
    CHECK_EQ(saved[0]["hz"], 14'230'000);
    CHECK(std::abs(saved[0]["time"].get<double>() - began) < 2);
    CHECK(saved[0]["yours"] == false && saved[0]["bytes"] > 1000);
    CHECK(picture_in(file_in(paths::data("pictures/" + file))).has_value());
    CHECK_EQ(b.display.state("doing"), "listening");
    // The next one to send is of the kind that came.
    CHECK_EQ(b.display.ask(Door::change, "picture_try"), "");
    CHECK(b.until([&] { return b.part("picture_to_send", "kind") == "Robot 36"; }));

    const json named{{"file", file}, {"name", "Test"}, {"note", "Good one"}};
    CHECK_EQ(b.display.ask(Door::change, "picture_change", named), "");
    // The other sideband below 10 MHz, and the reader is a new one. Nothing is coming in there.
    b.hear(Samples(s.begin(), s.begin() + 15 * rate));
    CHECK(b.until([&] { return b.display.look("picture_now").is_object(); }));
    CHECK_EQ(b.display.listen("band", {{"by", -1}}), "");
    CHECK(b.until([&] { return b.radio.state["hz"] == 7'165'000 && b.radio.state["mode"] == "lsb-d"; }));
    CHECK(b.display.look("picture_now").is_null());

    // After a restart they are all there, also the one that was cut short.
    CHECK(b.until([&] { return b.part("pictures", "pictures").size() == 2; }));
    b.start();
    CHECK(b.until([&] { return b.there() && b.part("pictures", "pictures").size() == 2; }));
    saved = b.part("pictures", "pictures");
    CHECK(saved[0]["complete"] == false && saved[1]["name"] == "Test" && saved[1]["note"] == "Good one");
    for (const json& p : saved)
        CHECK_EQ(b.display.ask(Door::change, "picture_delete", {{"file", p["file"]}}), "");
    CHECK_EQ(b.display.ask(Door::change, "picture_delete", {{"file", file}}),
             "That picture is already gone.");
    CHECK(!fs::exists(paths::data("pictures/" + file)));
}

void to_the_air() {
    Bench b;
    const auto send = [&](const json& a) { return b.display.send("picture", a); };
    const auto tried = [&](const json& a) { return b.display.ask(Door::change, "picture_try", a); };
    CHECK_EQ(send({{"words", "cq"}}), "Open Digital modes first.");
    b.open("sstv");
    CHECK(b.until([&] { return b.radio.state["mode"] == "usb-d"; }));

    // What will be sent can be seen before.
    CHECK_EQ(tried({{"kind", "Martin 1"}, {"words", "reply"}, {"to", "q9xyz"}}), "");
    CHECK(b.until([&] { return b.display.look("picture_to_send").is_object(); }));
    const json shown = b.display.look("picture_to_send");
    CHECK_EQ(shown["top"], "Q9XYZ DE Q0ABC");
    CHECK_EQ(shown["bottom"], "UR 595");
    CHECK_EQ(shown["s"], 115.0);
    const auto picture = picture_in(file_in(paths::run(shown["file"])));
    if (CHECK(picture.has_value())) CHECK(picture->w == 320 && picture->h == 256);

    // The same is refused before and when it's sent, and then nobody holds the radio.
    const std::vector<std::pair<json, std::string>> refused{
        {{{"words", "reply"}}, "Add their callsign first."},
        {{{"words", "73"}, {"to", "TWO\nLINES"}}, "That isn't a callsign."},
        {{{"words", "reply"}, {"to", "Q9XYZ"}, {"report", "59"}}, "A report has three digits, like 595."},
        {{{"words", "hello"}}, "There are no words with that name."},
        {{{"kind", "PD240"}}, "Martin 1, Scottie 1 and Robot 36 can be sent."},
        {{{"file", "../../settings"}}, "That picture is already gone."}};
    for (const auto& [args, why] : refused) {
        CHECK_EQ(tried(args), why);
        CHECK_EQ(send(args), why);
    }
    CHECK(!b.mcp.send("picture", {{"words", "cq"}}).empty());
    CHECK_EQ(b.radio.count("start"), 0);

    CHECK_EQ(send({{"words", "cq"}, {"kind", "Robot 36"}}), "");
    CHECK(b.until([&] { return b.radio.count("start") == 1; }));
    CHECK(b.until([&] { return b.display.state("doing") == "sending"; }));
    CHECK_EQ(b.display.state("sending")["text"], "CQ CQ SSTV Q0ABC");
    CHECK(!send({{"words", "hello"}}).empty());  // and the one that is going out goes on
    CHECK_EQ(b.display.state("doing"), "sending");
    CHECK_EQ(b.display.send("stop"), "");
    CHECK(
        b.until([&] { return b.radio.state["on_air"] == false && b.display.state("doing") == "listening"; }));
    CHECK_EQ(b.radio.count("start"), 1);
}

void of_their_own() {
    Bench b;
    const auto add = [&](const std::string& file) {
        return b.display.ask(Door::change, "picture_add", {{"file", file}});
    };
    for (const char* bad : {"", ".", "..", "../secret.png", "/etc/passwd", ".hidden", "a/b.png"})
        CHECK_EQ(add(bad), "That isn't the name of a file.");
    CHECK_EQ(add("nothing.png"), "That isn't a picture. JPEG and PNG work.");
    std::ofstream(paths::run("mine.png"), std::ios::binary) << png_of(Raster(700, 500));
    CHECK_EQ(add("mine.png"), "");
    CHECK(b.until([&] { return b.part("pictures", "pictures").size() == 1; }));
    const json mine = b.part("pictures", "pictures")[0];
    CHECK(mine["yours"] == true && mine["hz"].is_null());
    std::string half = png_of(Raster(700, 500));
    half.resize(half.size() / 2);
    std::ofstream(paths::run("half.png"), std::ios::binary) << half;
    CHECK_EQ(add("half.png"), "");
    CHECK(b.until([&] { return !b.display.told.empty(); }));
    CHECK_EQ(b.display.told[0], "That picture is damaged.");
    CHECK_EQ(b.part("pictures", "pictures").size(), 1u);
}

void for_weather() {
    Bench b;
    for (const char* mode : {"wefax", "navtex", "time_station"})
        CHECK_EQ(b.display.listen("open", {{"mode", mode}}), "There is no mode with that name.");
    b.radio.set({{"hz", 7'878'600}, {"mode", "usb"}});
    CHECK_EQ(b.online.listen("open", {{"mode", "wefax"}}), "");
    CHECK(b.display.look("chart").is_null());
    b.hear(sent_chart({.lines = 160, .ppm = 1800}));
    CHECK(b.until([&] { return b.part("chart", "lines") > 100; }));
    CHECK(b.until([&] { return b.part("chart", "ended") == true; }, 30'000));
    json chart = b.display.look("chart");
    CHECK_EQ(chart["hz"], 7'878'600);
    CHECK(chart["complete"] == true && chart["mark"] >= 70);
    const auto drawn = picture_in(file_in(paths::data("pictures/" + chart["file"].get<std::string>())));
    if (CHECK(drawn.has_value())) CHECK(drawn->w == chart_width && drawn->h == chart["lines"]);
    for (const json& p : b.part("pictures", "pictures")) CHECK(p["kind"] != "Weather chart");

    // Its time is over in the middle of the next one, which was joined late. What came of it is kept.
    CHECK_EQ(b.online.listen("open", {{"mode", "wefax"}, {"kind", "now"}}), "");
    const Samples next = sent_chart({.lines = 300});
    b.hear(Samples(next.begin() + 60 * rate, next.begin() + 130 * rate));
    CHECK(b.until([&] { return b.part("chart", "file") != chart["file"] && b.part("chart", "lines") > 100; },
                  30'000));
    CHECK_EQ(b.online.listen("close"), "");
    CHECK(b.until([&] { return b.part("chart", "ended") == true; }, 30'000));
    CHECK(b.part("chart", "complete") == false && b.part("chart", "lines") > 80);

    CHECK_EQ(b.online.listen("open", {{"mode", "navtex"}}), "");
    b.hear(sent_navtex("ZCZC EB42\nGALE WARNING\nTHAMES SOUTHWEST 8\nNNNN\n"));
    b.hear(noise(2, 0.003f));  // the last letters are read a second after they came
    CHECK(b.until([&] { return b.display.look("warnings").size() == 1; }, 30'000));
    // Closed in the middle of one. What hasn't been read by then is lost, so a slow computer gets more time.
    const Samples half = sent_navtex("ZCZC EA43\nBUOY UNLIT IN POSITION 51-20N 001-30E\nNNNN\n");
    for (int ms = 500; ms < 20'000 && b.display.look("warnings").size() < 2; ms *= 3) {
        CHECK_EQ(b.online.listen("open", {{"mode", "navtex"}}), "");
        b.hear(Samples(half.begin(), half.end() - 5 * rate));
        wait_for(b.loop, ms);
        CHECK_EQ(b.online.listen("close"), "");
        wait_for(b.loop, 200);
    }
    if (!CHECK_EQ(b.display.look("warnings").size(), 2u)) return;
    const json warnings = b.display.look("warnings");
    CHECK(warnings[0]["complete"] == false && warnings[1]["complete"] == true);
    CHECK_EQ(warnings[1]["letter"], "E");
    CHECK_EQ(warnings[1]["kind"], "Gale warning");
    CHECK_EQ(warnings[1]["number"], 42);
}

// Digital ends in the middle of a chart, and again while the chart is being drawn better.
void a_chart_and_a_restart() {
    Bench b;
    const Samples s = sent_chart({.lines = 200});
    for (const bool all : {false, true}) {
        CHECK_EQ(b.online.listen("open", {{"mode", "wefax"}}), "");
        b.hear(noise(20, 0.1f));
        wait_for(b.loop, 200);
        CHECK(b.display.look("chart").is_null());  // noise isn't one
        b.hear(Samples(s.begin(), all ? s.end() : s.begin() + 90 * rate));
        if (all) b.hear(noise(3, 0.003f));
        CHECK(b.until([&] { return b.part("chart", "lines") > (all ? 190 : 50); }, 30'000));
        const std::string file = paths::data("pictures/" + b.part("chart", "file").get<std::string>());
        CHECK(b.until([&] { return fs::exists(file); }));
        b.start();
        CHECK(b.until([&] { return b.there(); }));
        CHECK(b.display.look("chart").is_null());
        CHECK(picture_in(file_in(file)).has_value());  // whole, though the chart isn't
    }
}

void aircraft() {
    const std::string program = paths::run("program");
    Bench b;
    std::ofstream(program) << R"(#!/bin/sh
echo '{"hfdl":{"lpdu":{"err":false,"src":{"ac_info":{"icao":"ABC123"}},"hfnpdu":{"err":false,"flight_id":"XX12","pos":{"lat":51.2,"lon":-34.6}}}}}'
echo '{"hfdl":{"spdu":{"err":false}}}'
exec cat >/dev/null
)";
    chmod(program.c_str(), 0755);
    setenv("OX62_DUMPHFDL", program.c_str(), 1);
    b.open("hfdl");
    // Noon at IO91WM: Shannon, near 10 MHz.
    CHECK_EQ(b.display.state("hz"), 10'081'000);
    CHECK_EQ(b.display.state("can_send"), "HFDL can only be received.");
    b.hear(noise(1, 0.1f));
    CHECK(b.until([&] { return b.part("aircraft_signals", "count") == 2; }));
    json list = b.display.look("aircraft");
    CHECK_EQ(list.size(), 1u);
    CHECK_EQ(list[0]["direction"], "W");
    CHECK(b.display.look("aircraft_messages").empty());

    json stations = b.display.look("ground_stations");
    CHECK_EQ(stations.size(), 16u);
    CHECK_EQ(stations[0]["name"], "Shannon, Ireland");
    CHECK(stations[0]["here"] == true && stations[1]["here"] == false &&
          stations[1]["km"] > stations[0]["km"]);
    CHECK_EQ(b.display.listen("band", {{"by", 1}}), "");
    CHECK_EQ(b.display.state("hz"), 11'384'000);
    CHECK_EQ(b.part("aircraft_signals", "count"), 0);  // of this frequency
    CHECK_EQ(b.display.listen("ground_station", {{"id", 12}}),
             "There is no ground station with that number.");
    CHECK(!b.mcp.listen("ground_station", {{"id", 1}}).empty());
    CHECK_EQ(b.display.listen("ground_station", {{"id", 1}}), "");
    CHECK(b.display.state("hz") != 11'384'000);
    CHECK_EQ(b.display.look("places", {{"mode", "hfdl"}})["places"][0]["hz"], b.display.state("hz"));
    CHECK_EQ(b.display.listen("close"), "");
    // It's remembered.
    CHECK(b.until(
        [&] { return b.settings.kept.is_object() && b.settings.kept.value("pictures.station", 0) == 1; }));
    // Half an hour later that aircraft is gone.
    b.time += 1801;
    CHECK(b.display.look("aircraft").empty());
}

void nonsense() {
    Bench b;
    const std::vector<json> all{
        nullptr,
        7,
        "text",
        json::array({1, 2}),
        json::object(),
        {{"file", 7}, {"id", "x"}, {"words", 1}, {"kind", {}}, {"report", {}}, {"to", 9}},
        {{"file", nullptr}, {"id", 1e99}, {"name", {}}, {"note", 3}},
        {{"file", std::string(100'000, 'a')}, {"id", -1}, {"words", std::string(9999, 'b')}}};
    for (const char* mode : {"", "sstv", "hfdl"}) {
        if (*mode) CHECK_EQ(b.display.listen("open", {{"mode", mode}}), "");
        for (const json& args : all) {
            for (const char* action : {"ground_station", "start_now"}) b.display.listen(action, args);
            for (const char* action : {"picture_add", "picture_change", "picture_delete"})
                CHECK(!b.display.ask(Door::change, action, args).empty());
            b.display.ask(Door::change, "picture_try", args);
            for (const char* what :
                 {"pictures", "picture_now", "picture_to_send", "aircraft", "aircraft_messages",
                  "aircraft_signals", "ground_stations", "chart", "warnings", "time_station"})
                b.display.ask(Door::look, what, args);
        }
        for (const auto& [what, s] : nasty(3)) b.hear(s);
    }
    CHECK(b.there());
}
}  // namespace

int main() {
    from_the_air();
    to_the_air();
    of_their_own();
    for_weather();
    a_chart_and_a_restart();
    aircraft();
    nonsense();
    return checks_failed();
}
