// What is read of an answer, where the aircraft are from you, and how often the site may be asked.
#include "../allowance.hpp"
#include "../read.hpp"
#include "check.hpp"
#include "online/tests/hurt.hpp"
#include "samples.hpp"

using namespace ox;
using namespace ox::online;
using namespace ox::online::flights;

namespace {
const Position you{51.5, -0.1};

void reading() {
    const auto all = *read_aircraft(
        sky({plane("4ca2b1", 51.6, -0.1),
             plane("~4ca2b2", 51.5, 0.2, {{"alt_baro", "ground"}, {"flight", nullptr}, {"gs", 14}}),
             plane("4ca2b3", 51.5, 0.2, {{"seen_pos", 61}}), plane("4ca2b4", 91, 0), plane("4ca2b5", 51, 181),
             plane("4ca2b6", 51, 0, {{"lat", nullptr}}),
             plane("4ca2b7", 51.4, -0.1,
                   {{"alt_baro", nullptr},
                    {"track", nullptr},
                    {"true_heading", 360},
                    {"baro_rate", nullptr},
                    {"squawk", "7700"},
                    {"seen_pos", nullptr}}),
             plane("4ca2b8", 51.4, -0.1, {{"emergency", "nordo"}})}));
    CHECK_EQ(all.size(), 4u);
    if (all.size() != 4) return;
    const Aircraft& a = all[0];
    CHECK_EQ(a.id, "4CA2B1");
    CHECK_EQ(a.call, "XYZ123");
    CHECK_EQ(a.reg, "1Q-ABC");
    CHECK_EQ(a.type, "A20N");
    CHECK_EQ(a.name, "AIRBUS A-320neo");
    CHECK_EQ(*a.feet, 10300);
    CHECK_EQ(*a.knots, 302);
    CHECK_EQ(*a.track, 135);
    CHECK_EQ(*a.feet_a_minute, -896);
    CHECK_EQ(a.squawk, "2037");
    CHECK(!a.emergency && !a.on_ground);
    CHECK_EQ(all[1].id, "4CA2B2");
    CHECK_EQ(all[1].call, "");
    CHECK(all[1].on_ground && !all[1].feet);
    CHECK_EQ(*all[2].feet, 10550);  // by its satellites, when its own instrument says nothing
    CHECK_EQ(*all[2].track, 0);
    CHECK(!all[2].feet_a_minute);
    CHECK(all[2].emergency);
    CHECK(all[3].emergency);

    CHECK_EQ(read_aircraft(sky(json::array()))->size(), 0u);
    CHECK_EQ(read_aircraft(R"({"msg":"No error","total":0})")->size(), 0u);
    CHECK(!read_aircraft(R"({"error":"limit"})"));
    CHECK(!read_aircraft(R"({"ac":{}})"));
}

void hostile() {
    const json planes = json::array({plane("4ca2b1", 51.6, -0.1), plane("4ca2b2", 51.5, 0.2)});
    const auto live = [](const std::string& body) {
        const auto all = read_aircraft(body);
        if (!all) return;
        for (const json& row : around(*all, you, 400)) {
            CHECK(row["call"].get<std::string>().size() <= 8 * 4 &&
                  row["name"].get<std::string>().size() <= 160);
            row.dump();
        }
    };
    hurt(sky(planes), live);
    hurt_values(json::parse(sky(planes)), live);
}

void near_you() {
    const auto all = *read_aircraft(
        sky({plane("F", 52.5, -0.1, {{"alt_baro", 35000}}), plane("N", 51.6, -0.1, {{"alt_baro", 9999}}),
             plane("E", 51.5, 0.2), plane("S", 51.3, -0.1, {{"alt_baro", "ground"}}),
             plane("W", 51.5, -0.7, {{"alt_baro", 1000}})}));
    const json rows = around(all, you, 100);
    std::string order;
    for (const json& r : rows) order += r["id"];
    CHECK_EQ(order, "NESW");  // 11, 21, 22 and 42 km. F is 111 away
    CHECK_EQ(rows[0]["km"], 11.1);
    CHECK_EQ(rows[0]["bearing"], 0);
    CHECK_EQ(rows[1]["bearing"], 90);
    CHECK_EQ(rows[2]["bearing"], 180);
    CHECK_EQ(rows[3]["bearing"], 270);
    CHECK_EQ(rows[0]["low_and_near"], true);
    CHECK_EQ(rows[1]["low_and_near"], false);  // 10,300 ft
    CHECK_EQ(rows[2]["low_and_near"], true);   // on the ground there
    CHECK_EQ(rows[2]["feet"], nullptr);
    CHECK_EQ(rows[3]["low_and_near"], false);  // low, but far
    CHECK_EQ(around(all, you, 15).size(), 1u);
    CHECK_EQ(around(all, you, 400).size(), 5u);

    json many = json::array();
    for (int i = 0; i < 1000; ++i) many.push_back(plane(std::to_string(i), 51.5 + i * 0.001, -0.1));
    const json nearest = around(*read_aircraft(sky(many)), you, 400);
    CHECK_EQ(nearest.size(), 200u);
    CHECK_EQ(nearest[199]["id"], "199");
}

// What leaves the radio is never where it is.
void what_is_asked() {
    CHECK_EQ(question_for({51.4779, -0.0015}, 100), "/v2/point/51.5/0.0/59");
    CHECK_EQ(question_for({-33.8568, 151.2153}, 25), "/v2/point/-33.9/151.2/18");
    CHECK_EQ(question_for({0, 0}, 403), "/v2/point/0.0/0.0/222");
    CHECK_EQ(question_for({89.96, 179.96}, 5000), "/v2/point/90.0/180.0/250");
    // However it's rounded, the circle has all of yours in it.
    for (const double away : {0.049, -0.049}) {
        const Position p{51.5 + away, 10.2 + away};
        CHECK(km_between(p, {51.5, 10.2}) < 8);
    }
}

void how_often() {
    constexpr double midnight = 1798761600;  // 2027-01-01, 00:00 UTC
    Allowance a;
    double now = midnight - 7200;
    CHECK_EQ(a.apart(now, 60), 60);
    CHECK_EQ(a.apart(now, 3 * 3600 + 1), 180);
    for (int i = 0; i < 300; ++i) a.asked(now);
    CHECK_EQ(a.apart(now, 60), 180);
    for (int i = 0; i < 179; ++i) a.asked(now);
    CHECK(!a.used_up(now));
    a.asked(now);
    CHECK(a.used_up(now));
    CHECK_EQ(a.free_at(now), midnight);
    // Switched off and on again.
    Allowance b;
    b.bring_back(json::parse(a.kept().dump()), now);
    CHECK(b.used_up(now));
    CHECK(!b.used_up(midnight + 1));
    CHECK_EQ(b.apart(midnight + 1, 60), 60);
    CHECK(b.free_at(midnight + 1) <= midnight + 1);

    a.too_much(midnight, 0);
    CHECK_EQ(a.free_at(midnight), midnight + 900);
    a.too_much(midnight, 120);
    CHECK_EQ(a.free_at(midnight), midnight + 120);
    a.too_much(midnight, 1e9);
    CHECK_EQ(a.free_at(midnight), midnight + 86400);
    CHECK(a.is_busy(midnight + 1000));
    for (const char* odd :
         {"null", "[]", "{}", R"({"day":"x","count":-5,"busy_until":1e300})", R"({"count":1e300})"}) {
        Allowance c;
        c.bring_back(json::parse(odd), midnight);
        CHECK(c.free_at(midnight) <= midnight + 86400);
    }
}
}  // namespace

int main() {
    reading();
    hostile();
    near_you();
    what_is_asked();
    how_often();
    return checks_failed();
}
