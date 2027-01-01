#pragma once
// SPDX-License-Identifier: GPL-3.0-only
// The numbers are from OpenX6X00, under the LGPL 2.1 or later: see read.hpp.
//
// How often adsb.lol may be asked. It gives every home 500 answers a day, and others there may want some.
#include <nlohmann/json.hpp>

namespace ox::online::flights {
using json = nlohmann::json;

class Allowance {
public:
    void asked(double now);
    // It said that this was too much. wait_s: for how long, 0 when it didn't say.
    void too_much(double now, double wait_s);

    // Seconds from one question to the next. open_s: for how long somebody has been looking.
    double apart(double now, double open_s) const;
    bool used_up(double now) const { return today(now) >= most; }
    // Before this it isn't asked again, whoever wants it.
    double free_at(double now) const;
    bool is_busy(double now) const { return busy_until_ > now; }

    // It's kept on the card, as the site goes on counting while the radio is off.
    json kept() const { return {{"day", day_}, {"count", count_}, {"busy_until", busy_until_}}; }
    void bring_back(const json& kept, double now);

private:
    static constexpr int most = 480, many = 300;
    int today(double now) const;

    int64_t day_ = 0;  // in days since 1970, UTC
    int count_ = 0;
    double busy_until_ = 0;
};
}  // namespace ox::online::flights
