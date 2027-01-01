// What is read of a forecast and of what Digital says, and how the charts' timetable is followed.
#include <set>

#include "../areas.hpp"
#include "../charts.hpp"
#include "../forecast.hpp"
#include "../ships.hpp"
#include "check.hpp"
#include "online/tests/hurt.hpp"
#include "samples.hpp"

using namespace ox;
using namespace ox::online;
using namespace ox::online::weather;

namespace {
constexpr double midnight = 1798761600;  // 2027-01-01, 00:00 UTC
constexpr double hour = 3600, day = 86400;

void reading() {
    const json f = *read_forecast(a_forecast);
    const json want{{"code", 51},
                    {"day", false},
                    {"temp_c", 4.5},
                    {"feels_c", 0.8},
                    {"humidity", 83.0},
                    {"cloud", 100.0},
                    {"rain_mm", 0.08},
                    {"pressure_hpa", 987.4},
                    {"wind_kmh", 12.6},
                    {"gust_kmh", 25.9},
                    {"wind_from", 118.0},
                    {"uv", 0.0},
                    {"visibility_km", 14.62}};
    CHECK_EQ(f["now"], want);
    CHECK_EQ(f["days"].size(), 6u);
    CHECK_EQ(f["days"][2], json({{"date", "2027-01-03"},
                                 {"code", 53},
                                 {"sunrise", "08:05"},
                                 {"sunset", "16:03"},
                                 {"high_c", 4.9},
                                 {"low_c", -0.3},
                                 {"rain_mm", 2.7},
                                 {"rain_percent", 51.0},
                                 {"wind_kmh", 11.9},
                                 {"gust_kmh", 23.0},
                                 {"wind_from", 259.0},
                                 {"uv", 1.05}}));
    CHECK(!read_forecast(R"({"error":true,"reason":"Daily API request limit exceeded."})"));

    json odd = json::parse(a_forecast);
    odd["current"]["weather_code"] = 42;  // there's no such weather
    odd["current"]["pressure_msl"] = 12;
    odd["current"]["apparent_temperature"] = -0.0;
    odd["daily"]["sunrise"][0] = "never";
    odd["daily"]["uv_index_max"] = json::array({3});
    const json g = *read_forecast(odd.dump());
    CHECK_EQ(g["now"]["code"], nullptr);
    CHECK_EQ(g["now"]["pressure_hpa"], nullptr);
    CHECK_EQ(g["now"]["feels_c"].dump(), "0.0");
    CHECK_EQ(g["days"][0]["sunrise"], "");
    CHECK_EQ(g["days"][0]["uv"], 3.0);
    CHECK_EQ(g["days"][1]["uv"], nullptr);
}

void hostile() {
    const auto live = [](const std::string& body) {
        auto f = read_forecast(body);
        if (!f) return;
        drop_past(*f, midnight);
        take_care((*f)["days"]).dump();
        CHECK(f->dump().size() < 5000);
    };
    hurt(a_forecast, live);
    hurt_values(json::parse(a_forecast), live);
}

void days_go_by() {
    json f = *read_forecast(a_forecast);
    drop_past(f, midnight + day - 1);
    CHECK_EQ(f["days"].size(), 6u);
    f["offset_s"] = hour;  // there it's the 2nd already
    drop_past(f, midnight + day - 1);
    CHECK_EQ(f["days"].size(), 5u);
    CHECK_EQ(f["now"]["temp_c"], 4.5);
    drop_past(f, midnight + 6 * day);
    CHECK_EQ(f["days"].size(), 0u);
    CHECK_EQ(f["now"], nullptr);
}

void care() {
    const json f = *read_forecast(a_forecast);
    const auto with = [&](std::vector<std::tuple<int, const char*, double>> changes) {
        json days = f["days"];
        for (const auto& [i, name, value] : changes) days[static_cast<size_t>(i)][name] = value;
        return take_care(days);
    };
    const auto is = [](const char* what, int number, double value, bool serious) {
        return json{{"what", what}, {"day", number}, {"value", value}, {"serious", serious}};
    };
    CHECK_EQ(take_care(f["days"]), json());
    CHECK_EQ(take_care(json::array()), json());
    CHECK_EQ(with({{0, "gust_kmh", 64.9}}), json());
    CHECK_EQ(with({{0, "gust_kmh", 65}}), is("gusts", 0, 65, false));
    CHECK_EQ(with({{1, "gust_kmh", 90}}), is("gusts", 1, 90, true));
    CHECK_EQ(with({{1, "rain_mm", 50}}), is("rain", 1, 50, false));
    CHECK_EQ(with({{1, "high_c", 40}}), is("heat", 1, 40, true));
    CHECK_EQ(with({{1, "low_c", -12}}), is("cold", 1, -12, false));
    CHECK_EQ(with({{1, "low_c", -20}}), is("cold", 1, -20, true));
    CHECK_EQ(with({{4, "uv", 11}}), is("uv", 4, 11, false));
    // The worst of today and tomorrow. Later only counts when those two are fine.
    CHECK_EQ(with({{0, "gust_kmh", 70}, {1, "rain_mm", 120}}), is("rain", 1, 120, true));
    CHECK_EQ(with({{0, "gust_kmh", 70}, {3, "rain_mm", 120}}), is("gusts", 0, 70, false));
    CHECK_EQ(with({{2, "gust_kmh", 70}, {4, "rain_mm", 120}}), is("rain", 4, 120, true));
    json days = f["days"];
    days[0]["code"] = 95;
    CHECK_EQ(take_care(days)["what"], "thunder");
    CHECK_EQ(take_care(days)["serious"], false);
    days[1]["code"] = 96;
    CHECK_EQ(take_care(days)["serious"], true);
}

// What leaves the radio is never where it is.
void what_is_asked() {
    const std::string q = question_for({51.4779, -0.0015});
    CHECK(q.starts_with("/v1/forecast?latitude=51.5&longitude=0.0&timezone=auto&forecast_days=6&current="));
    CHECK(q.find("51.47") == std::string::npos);
    for (const char* f : {",temperature_2m,", ",visibility&", ",uv_index_max", ",sunrise,"})
        check_that(q.find(f) != std::string::npos, f, __FILE__, __LINE__);
}

// ---- The timetable

void the_plan() {
    CHECK_EQ(chart_plan().size(), 82u);
    CHECK_EQ(chart_kinds().size(), 9u);
    std::set<int> kinds;
    for (const Slot& s : chart_plan()) {
        CHECK(s.minute >= 0 && s.minute < 1440 && s.seconds >= 690 && s.seconds <= 1230);
        CHECK(!sender_on(s.hz).station.empty() && sender_on(s.hz).station == s.station);
        kinds.insert(s.kind);
    }
    CHECK_EQ(kinds.size(), 10u);  // each kind, and some that are none of these
    const Slot& first = chart_plan()[0];
    CHECK_EQ(since(first, midnight + 60), 60);
    CHECK_EQ(since(first, midnight - 60), -60);

    // By its frequency and the minute it began.
    CHECK_EQ(slot_of(2'618'500, midnight + 20)->title, std::string("Surface analysis for 18 UTC"));
    CHECK_EQ(slot_of(2'618'500, midnight - 50), &first);
    CHECK(!slot_of(2'618'500, midnight + 200));
    CHECK(!slot_of(4'610'000, midnight + 20));
    CHECK(slot_of(2'618'460, midnight + 20) != nullptr);
    CHECK_EQ(next_of(-1, midnight + 60).time, midnight + 12 * 60);
    CHECK_EQ(next_of(0, midnight + 60).slot->title, std::string("Surface analysis for 18 UTC"));
    CHECK_EQ(next_of(0, midnight + 60).time, midnight + 120 * 60);
    CHECK(next_of(0, midnight + day - 1).time == midnight + day);
}

// A whole day, a look every five seconds, with every chart coming in from its first second to its last.
void a_day_of_charts() {
    Follow follow;
    double at = midnight - 300;
    std::optional<double> coming;
    const Slot* heard = nullptr;
    std::set<int> taken;
    for (; at < midnight + day - 300; at += 5) {
        const Slot& s = follow.now(at, coming);
        for (const Slot& one : chart_plan()) {
            const double ago = since(one, at);
            if (ago < 0 || ago >= 5 || one.hz != s.hz) continue;
            heard = &one;
            coming = at;
        }
        if (!coming) continue;
        CHECK_EQ(s.hz, heard->hz);  // never cut off
        if (at > *coming + heard->seconds - 30) {
            taken.insert(heard->minute);
            coming.reset();
        }
    }
    // Some overlap, so it can't have them all.
    CHECK(taken.size() >= 75);
    std::printf("%zu of the day's 82 charts can be taken\n", taken.size());
}

void joining() {
    const double half = midnight + 300;  // in the middle of the first
    Follow a;
    CHECK_EQ(&a.now(half, {}), &chart_plan()[0]);
    CHECK(a.joined());
    // It goes on to its end, and not to the next a few seconds early.
    CHECK_EQ(&a.now(midnight + 655, half), &chart_plan()[0]);
    CHECK_EQ(&a.now(midnight + 711, half), &chart_plan()[1]);
    // Too little left of it: the next one, and wait there.
    Follow b;
    CHECK_EQ(&b.now(midnight + 600, {}), &chart_plan()[1]);
    CHECK(!b.joined());
    // A chart that isn't in the plan gives way.
    CHECK_EQ(&b.now(midnight + 36 * 60 - 5, midnight + 30 * 60), &chart_plan()[2]);
}

// ---- Charts

Chart chart(const char* file, double time, int64_t station_hz, int mark = 80, int lines = 1300) {
    return *chart_from(a_chart(file, time, station_hz - 1500, lines, mark));
}

void the_best_copy() {
    Charts all;
    CHECK(all.add(chart("a.png", midnight + 10, 2'618'500, 50)));
    CHECK_EQ(all.all()[0].title, "Surface analysis for 18 UTC");
    CHECK_EQ(all.all()[0].station, "Northwood");
    CHECK_EQ(all.all()[0].area, "Europe");
    CHECK(!all.add(chart("a.png", midnight + 10, 2'618'500, 50)));
    // The same chart again two hours later: a worse copy is nothing, a better one takes its place.
    CHECK(!all.add(chart("b.png", midnight + 2 * hour, 2'618'500, 40)));
    CHECK(all.add(chart("c.png", midnight + 2 * hour + 5, 2'618'500, 90)));
    CHECK_EQ(all.all().size(), 1u);
    CHECK_EQ(all.all()[0].file, "c.png");
    // The next day it's another one.
    CHECK(all.add(chart("d.png", midnight + day, 2'618'500, 10)));
    CHECK_EQ(all.all().size(), 2u);
    CHECK(!all.add(chart("e.png", midnight + day + 12 * 60, 2'618'500, 90, 199)));  // too short
    // Those that nobody knows are all kept.
    CHECK(all.add(chart("f.png", midnight + 9 * 60, 4'610'000)) &&
          all.add(chart("g.png", midnight + 10 * 60, 4'610'000)));

    const json rows = all.rows("Europe", midnight + day + 60);
    CHECK_EQ(rows.size(), 10u);
    CHECK_EQ(rows[0]["name"], "Analysis");
    CHECK_EQ(rows[0]["charts"].size(), 2u);
    CHECK_EQ(rows[0]["charts"][0]["file"], "d.png");
    CHECK_EQ(rows[0]["best"], 1);  // the newest can't be read
    CHECK_EQ(rows[0]["next"], midnight + day + 2 * hour);
    CHECK_EQ(rows[8]["name"], "Ice");
    CHECK_EQ(rows[8]["charts"], json::array());
    CHECK_EQ(rows[9]["name"], "Other charts");
    CHECK_EQ(rows[9]["charts"].size(), 2u);

    CHECK(all.add(chart("h.png", midnight + 20 * hour, 9'110'000)));
    const json boston = all.rows("Boston", midnight + day);
    CHECK_EQ(boston.size(), 1u);
    CHECK_EQ(boston[0]["name"], "1 Jan 20:00 UTC");
    CHECK_EQ(all.rows("Athens", midnight).size(), 0u);

    Charts again;
    again.bring_back(json::parse(all.kept().dump()));
    CHECK_EQ(again.kept(), all.kept());
    CHECK(!again.add(chart("h.png", midnight + 20 * hour, 9'110'000)));
    CHECK(again.forget("h.png") && !again.forget("h.png"));
    CHECK(!again.add(chart("h.png", midnight + 20 * hour, 9'110'000)));  // Digital still says it
    CHECK(again.drop_old(midnight + 3 * day + 3 * hour));
    CHECK_EQ(again.all().size(), 1u);
    hurt_values(all.kept(), [](const std::string& kept) {
        Charts c;
        c.bring_back(json::parse(kept, nullptr, false));
        c.rows("Europe", midnight).dump(-1, ' ', false, json::error_handler_t::replace);
    });
    for (const json& odd : {json(), json::array(), json("x"), json{{"file", 1}},
                            json{{"file", "a"}, {"time", -1}}, a_chart("../a.png", midnight, 2'617'000)})
        CHECK(!chart_from(odd));
}

// ---- Ship warnings

void warnings() {
    Ships all;
    const json one = a_warning("E", 23, midnight, "GALE WARNING\nTHAMES DO_ER", 1);
    CHECK(all.take(json::array({one}), 518'000));
    CHECK(!all.take(json::array({one}), 518'000));
    CHECK_EQ(all.list()[0]["station"], "Station E");
    CHECK_EQ(all.list()[0]["text"], "GALE WARNING\nTHAMES DO_ER");
    CHECK_EQ(all.list()[0]["channel_hz"], 518'000);
    CHECK_EQ(all.list()[0]["opened"], false);
    const int id = all.list()[0]["id"];
    CHECK(all.opened(id) && !all.opened(id) && !all.opened(99));
    // Four hours later it comes again: a better copy takes its place, and stays opened.
    CHECK(!all.take(json::array({a_warning("E", 23, midnight + 4 * hour, "GALE", 9)}), 518'000));
    CHECK(all.take(json::array({a_warning("E", 23, midnight + 4 * hour, "GALE WARNING\nTHAMES DOVER")}),
                   518'000));
    CHECK_EQ(all.list().size(), 1u);
    CHECK_EQ(all.list()[0]["id"], id);
    CHECK_EQ(all.list()[0]["opened"], true);
    // The same letter on another channel is another station. Number 0 is for anything urgent.
    CHECK(all.take(json::array({a_warning("E", 23, midnight + 5 * hour, "AVIS")}), 490'000));
    CHECK(all.take(
        json::array({a_warning("E", 0, midnight + hour, "OVERDUE"), a_warning("E", 0, midnight, "MAYDAY")}),
        518'000));
    std::string order;
    for (const json& w : all.list()) order += w["text"].get<std::string>() + ",";
    CHECK_EQ(order, "AVIS,GALE WARNING\nTHAMES DOVER,OVERDUE,MAYDAY,");

    Ships again;
    again.bring_back(json::parse(all.kept().dump()));
    CHECK_EQ(again.list(), all.list());
    CHECK(!again.take(json::array({a_warning("E", 23, midnight + 5 * hour, "AVIS")}), 490'000));
    CHECK(again.drop_old(midnight + 3 * day + 2 * hour));
    CHECK_EQ(again.list().size(), 2u);
    hurt_values(all.kept(), [](const std::string& kept) {
        Ships s;
        s.bring_back(json::parse(kept, nullptr, false));
        s.take(json::array({a_warning("A", 1, midnight, "X")}), 518'000);
        s.take(json::parse(kept, nullptr, false), 0);
        s.list().dump(-1, ' ', false, json::error_handler_t::replace);
    });
}

void where() {
    CHECK_EQ(nearest_area({}).name, "Europe");
    CHECK_EQ(nearest_area(Position{52, 13}).name, "Europe");
    CHECK_EQ(nearest_area(Position{40, -74}).name, "Boston");
    CHECK_EQ(nearest_area(Position{61, -150}).name, "Kodiak");
    CHECK_EQ(sender_on(7'880'000).station, "DWD");
    CHECK_EQ(sender_on(9'110'100).station, "Boston");
    CHECK_EQ(sender_on(14'074'000).station, "");
    for (const Area& a : areas())
        if (a.by_day)
            CHECK(std::ranges::count(a.hz, a.by_day) == 1 && std::ranges::count(a.hz, a.by_night) == 1);
}
}  // namespace

int main() {
    reading();
    hostile();
    days_go_by();
    care();
    what_is_asked();
    the_plan();
    a_day_of_charts();
    joining();
    the_best_copy();
    warnings();
    where();
    return checks_failed();
}
