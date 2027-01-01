// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in January
// 2027.
//   tools/aerocb/aerocb_test.c: names no author

// The CB channels, against the tables of the FCC and the BNetzA, written out here again.
#include "cb.hpp"

#include <map>
#include <set>

#include "check.hpp"
#include "common/bands.hpp"
#include "find.hpp"
#include "names.hpp"

namespace {
using namespace ox::stations;
using Modes = std::vector<std::string>;

const CbChannel& channel(const char* plan, int n) {
    return cb_plan(plan)->channels.at(static_cast<size_t>(n - 1));
}

void the_plans() {
    // What a channel is from the one before: 10 kHz, but 20 where a channel for remote control lies between.
    const std::set<int> after_a_gap{4, 8, 12, 16, 20};
    CHECK_EQ(cb_plans().size(), 6u);
    CHECK(!cb_plan("mars") && !cb_plan(""));
    const std::map<std::string, size_t> sizes{{"europe", 40}, {"uk", 40},        {"germany", 80},
                                              {"usa", 40},    {"australia", 40}, {"poland", 40}};
    for (const auto& [id, size] : sizes) {
        const CbPlan& p = *cb_plan(id);
        CHECK_EQ(p.channels.size(), size);
        const int64_t off = id == "poland" ? -5000 : 0;
        int64_t hz = 26'955'000;
        for (size_t i = 0; i < size; ++i) {
            const CbChannel& c = p.channels[i];
            CHECK_EQ(c.n, static_cast<int>(i) + 1);
            CHECK(!c.modes.empty() && c.modes[0] == c.mode);
            const ox::Band* band = ox::band_at(c.hz, 2);
            CHECK(!band || band->kind != ox::Use::phone);  // no ham band
            // Each is found back from its frequency, and up to 1 kHz beside it.
            for (const int beside : {-1000, 0, 1000}) CHECK(cb_channel_at(p, c.hz + beside) == &c);
            CHECK(!cb_channel_at(p, c.hz + 1001));
            if (id == "uk" || c.n > 40 || (c.n >= 23 && c.n <= 25)) continue;
            hz = c.n == 26 ? 27'265'000 : hz + (after_a_gap.contains(c.n) ? 20'000 : 10'000);
            CHECK_EQ(c.hz, hz + off);
        }
    }
    CHECK_EQ(channel("europe", 1).hz, 26'965'000);
    CHECK_EQ(channel("europe", 19).hz, 27'185'000);
    CHECK_EQ(channel("europe", 22).hz, 27'225'000);
    CHECK_EQ(channel("europe", 23).hz, 27'255'000);  // out of step
    CHECK_EQ(channel("europe", 24).hz, 27'235'000);
    CHECK_EQ(channel("europe", 25).hz, 27'245'000);
    CHECK_EQ(channel("europe", 40).hz, 27'405'000);
    CHECK_EQ(channel("uk", 1).hz, 27'601'250);
    CHECK_EQ(channel("uk", 23).hz, 27'821'250);  // and here it isn't
    CHECK_EQ(channel("uk", 40).hz, 27'991'250);
    CHECK_EQ(channel("germany", 40).hz, 27'405'000);
    CHECK_EQ(channel("germany", 41).hz, 26'565'000);
    CHECK_EQ(channel("germany", 80).hz, 26'955'000);
    CHECK_EQ(channel("usa", 40).hz, 27'405'000);
    CHECK_EQ(channel("australia", 23).hz, 27'255'000);
    CHECK_EQ(channel("poland", 1).hz, 26'960'000);
    CHECK_EQ(channel("poland", 19).hz, 27'180'000);
    CHECK_EQ(channel("poland", 40).hz, 27'400'000);
}

void the_modes() {
    CHECK_EQ(channel("europe", 1).mode, "fm");
    CHECK_EQ(channel("usa", 1).mode, "am");
    CHECK_EQ(channel("poland", 1).mode, "am");
    for (const char* plan : {"europe", "usa", "poland", "germany"})
        CHECK_EQ(channel(plan, 40).modes.size(), 4u);
    for (int n = 1; n <= 40; ++n) CHECK((channel("uk", n).modes == Modes{"fm"}));
    for (int n = 41; n <= 80; ++n) CHECK((channel("germany", n).modes == Modes{"fm"}));
    for (int n = 1; n <= 40; ++n)
        for (const std::string& m : channel("australia", n).modes) CHECK(m != "fm");
    CHECK((channel("australia", 11).modes == Modes{"am"}));
    CHECK((channel("australia", 16).modes == Modes{"lsb"}));
    CHECK((channel("australia", 12).modes == (Modes{"am", "usb", "lsb"})));
}

void what_they_are_for() {
    for (const CbPlan& p : cb_plans()) CHECK_EQ(p.channels[8].used_for, "Emergency");
    CHECK_EQ(channel("europe", 19).used_for, "The road");
    CHECK_EQ(channel("usa", 19).used_for, "Highway");
    CHECK_EQ(channel("australia", 19).used_for, "");
    CHECK_EQ(channel("australia", 11).used_for, "Calling, AM");
    CHECK_EQ(channel("australia", 16).used_for, "Calling, LSB");
    CHECK_EQ(channel("germany", 59).used_for, "");
}

void your_own() {
    const std::map<std::string, std::string> countries{{"DE", "germany"},   {"GB", "uk"},  {"PL", "poland"},
                                                       {"AU", "australia"}, {"US", "usa"}, {"CA", "usa"},
                                                       {"MX", "usa"}};
    for (const auto& [cc, plan] : countries)
        for (int region : {1, 2, 3}) CHECK_EQ(own_cb_plan(cc, region).id, plan);
    CHECK_EQ(own_cb_plan("BE", 1).id, "europe");
    CHECK_EQ(own_cb_plan("ZA", 1).id, "europe");
    CHECK_EQ(own_cb_plan("BR", 2).id, "usa");
    CHECK_EQ(own_cb_plan("NZ", 3).id, "australia");
    CHECK_EQ(own_cb_plan("", 1).id, "europe");
}

void their_names() {
    Sources s;
    s.gather();
    const Name n = name_at(27'185'900, s);
    CHECK_EQ(n.name, "CB 19");
    CHECK_EQ(n.kind, "cb");
    CHECK_EQ(n.mode, "fm");
    CHECK_EQ(n.hz, 27'185'000);
    CHECK_EQ(name_at(27'195'000, s).kind, "band");  // between 19 and 20
    CHECK_EQ(name_at(27'185'000, s, {"digital"}).kind, "band");
    // A name of one's own goes first, and so does a birdie that sits on it.
    s.birdies.push_back({27'185'050, -100});
    CHECK_EQ(name_at(27'185'000, s).kind, "birdie");
    s.memories.push_back({1, 27'185'000, "My club", "am"});
    CHECK_EQ(name_at(27'185'000, s).name, "My club");
    CHECK_EQ(names_between(27'200'000, 27'230'000, s, {}, 100).size(), 3u);

    const auto found = find({{"text", "CB 19"}}, s);
    CHECK_EQ(found["total"], 1);
    CHECK_EQ(found["rows"][0]["kind"], "cb");
    CHECK_EQ(found["rows"][0]["freqs"][0]["hz"], 27'185'000);
    CHECK_EQ(find({{"text", "27185"}, {"kinds", {"cb"}}}, s)["rows"][0]["name"], "CB 19");
    CHECK_EQ(find({{"text", "emergency"}, {"kinds", {"cb"}}}, s)["rows"][0]["name"], "CB 9");
}
}  // namespace

int main() {
    the_plans();
    the_modes();
    what_they_are_for();
    your_own();
    their_names();
    return checks_failed();
}
