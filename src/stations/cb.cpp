// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in January
// 2027.
//   src/cb.c: names no author, taken from condoruy's CX8ANM edition

// Where the plans come from:
//   The 40 channels: the FCC's table (47 CFR 95.963), and the same in ECC/DEC/(11)03 for Europe, in FM, AM
//   and SSB. Germany: BNetzA Vfg. 21/2021. 41 to 80 are FM only. UK: Ofcom IR 2027, its own 40, FM only.
//   Ofcom allows Europe's as well. USA: 47 CFR 95.931 and 95.971. Canada and Mexico have the same. Australia:
//   the Class Licence of 2015, Schedule 1. No FM, and two channels have one mode. Poland: the regulation of
//   12 December 2014. That its sets are 5 kHz lower is a custom, as channel 19 is for the road.
#include "cb.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>

namespace ox::stations {
namespace {
// In kHz. 23 is out of step.
constexpr std::array usual_khz{26965, 26975, 26985, 27005, 27015, 27025, 27035, 27055, 27065, 27075,
                               27085, 27105, 27115, 27125, 27135, 27155, 27165, 27175, 27185, 27205,
                               27215, 27225, 27255, 27235, 27245, 27265, 27275, 27285, 27295, 27305,
                               27315, 27325, 27335, 27345, 27355, 27365, 27375, 27385, 27395, 27405};

using Modes = std::vector<std::string>;

CbPlan usual(const char* id, const char* name, const Modes& modes, const char* road, int64_t off_hz = 0) {
    CbPlan p{id, name, {}};
    for (size_t i = 0; i < usual_khz.size(); ++i) {
        const int n = static_cast<int>(i) + 1;
        p.channels.push_back({n, usual_khz[i] * 1000 + off_hz, modes[0], modes, n == 19 ? road : ""});
    }
    p.channels[8].used_for = "Emergency";
    return p;
}

CbPlan uk() {
    CbPlan p = usual("uk", "UK", {"fm"}, "The road");
    for (CbChannel& c : p.channels) c.hz = 27'601'250 + (c.n - 1) * 10'000;
    return p;
}

CbPlan germany() {
    CbPlan p = usual("germany", "Germany", {"fm", "am", "usb", "lsb"}, "The road");
    for (int n = 41; n <= 80; ++n)
        p.channels.push_back({n, 26'565'000 + (n - 41) * 10'000, "fm", {"fm"}, ""});
    return p;
}

CbPlan australia() {
    CbPlan p = usual("australia", "Australia", {"am", "usb", "lsb"}, "");
    p.channels[10] = {11, p.channels[10].hz, "am", {"am"}, "Calling, AM"};
    p.channels[15] = {16, p.channels[15].hz, "lsb", {"lsb"}, "Calling, LSB"};
    return p;
}
}  // namespace

const std::vector<CbPlan>& cb_plans() {
    static const std::vector<CbPlan> plans{
        usual("europe", "Europe", {"fm", "am", "usb", "lsb"}, "The road"),
        uk(),
        germany(),
        usual("usa", "USA", {"am", "fm", "usb", "lsb"}, "Highway"),
        australia(),
        usual("poland", "Poland", {"am", "fm", "usb", "lsb"}, "The road", -5000)};
    return plans;
}

const CbPlan* cb_plan(const std::string& id) {
    const auto& all = cb_plans();
    const auto p = std::find_if(all.begin(), all.end(), [&](const CbPlan& x) { return x.id == id; });
    return p == all.end() ? nullptr : &*p;
}

const CbPlan& own_cb_plan(const std::string& cc, int region) {
    const auto is = [&](const char* code) { return cc == code; };
    if (is("DE")) return *cb_plan("germany");
    if (is("GB")) return *cb_plan("uk");
    if (is("PL")) return *cb_plan("poland");
    if (is("AU")) return *cb_plan("australia");
    if (is("US") || is("CA") || is("MX")) return *cb_plan("usa");
    return *cb_plan(region == 2 ? "usa" : region == 3 ? "australia" : "europe");
}

const CbChannel* cb_channel_at(const CbPlan& plan, int64_t hz) {
    const auto c = std::find_if(plan.channels.begin(), plan.channels.end(),
                                [hz](const CbChannel& x) { return std::abs(x.hz - hz) <= 1000; });
    return c == plan.channels.end() ? nullptr : &*c;
}
}  // namespace ox::stations
