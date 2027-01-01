// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in January
// 2027.
//   src/cb.c: names no author, taken from condoruy's CX8ANM edition

#pragma once
// The CB channels of each part of the world: their frequencies, which modes are allowed there, and what
// people use them for.
#include <cstdint>
#include <string>
#include <vector>

namespace ox::stations {
struct CbChannel {
    int n = 0;
    int64_t hz = 0;
    std::string mode;                // the usual one
    std::vector<std::string> modes;  // all that are allowed
    std::string used_for;            // "Emergency", or empty
};

struct CbPlan {
    std::string id, name;  // "germany", "Germany"
    std::vector<CbChannel> channels;
};

const std::vector<CbPlan>& cb_plans();
const CbPlan* cb_plan(const std::string& id);  // null when there is no such plan
// The one that counts in a country, or in that ITU region.
const CbPlan& own_cb_plan(const std::string& cc, int region);
// The channel that the dial is on, as far as 1 kHz beside it. Null when it's on none.
const CbChannel* cb_channel_at(const CbPlan& plan, int64_t hz);
}  // namespace ox::stations
