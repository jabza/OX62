// SPDX-License-Identifier: GPL-3.0-only
// The rules for asking are from OpenX6X00, under the LGPL 2.1 or later: see read.hpp.
//
// Flights: the aircraft around you, from adsb.lol, while somebody has the app open. Its name on D-Bus is
// Flights, and what it offers there is in docs/services.md. Only your place goes out, to a tenth of a degree.
#include <algorithm>
#include <map>

#include "../hostile.hpp"
#include "../online.hpp"
#include "allowance.hpp"
#include "common/who.hpp"
#include "read.hpp"

namespace ox::online::flights {
namespace {
constexpr char site[] = "adsb_lol", kept_as[] = "flights";
constexpr double look_s = 2;                    // how often it's thought about
constexpr double forgotten_s = 300;             // they've flown 70 km by then
constexpr double least_km = 10, most_km = 403;  // 250 miles

class FlightsPart : public Part {
public:
    explicit FlightsPart(Online& online) : online_(online), service_(online.bus(), "Flights") {
        service_.look("aircraft", [this](const json&, const Caller&) { return aircraft(); });
        service_.listen("open", [this](const json&, const Caller& c) { return open(c); });
        service_.listen("close", [this](const json&, const Caller& c) {
            viewers_.erase(c.name);
            return json();
        });
        service_.listen("range", [this](const json& a, const Caller& c) {
            not_from_mcp(c);  // it's what the person sees
            return range(a);
        });
    }
    ~FlightsPart() override { online_.loop().cancel(timer_); }

    void start() override {
        if (const auto kept = online_.card().read(kept_as)) {
            range_km_ = std::clamp(number_of(kept->value, "range_km").value_or(range_km_), least_km, most_km);
            if (const auto a = kept->value.find("allowance"); a != kept->value.end())
                allowance_.bring_back(*a, now());
        }
        service_.start();
        timer_ = online_.loop().every(online_.clock().lasting(look_s), [this] { look(); });
    }

    void home_changed() override {
        tell();  // the distances
        look();
    }

private:
    double now() const { return online_.clock().now(); }

    // ---- The doors

    json aircraft() const {
        const auto& you = online_.home().at;
        return {
            {"range_km", range_km_},       {"updated", static_cast<int64_t>(answered_)},
            {"state", how_it_is()},        {"again", static_cast<int64_t>(std::ceil(next()))},
            {"credit", "adsb.lol (ODbL)"}, {"list", you ? around(found_, *you, range_km_) : json::array()}};
    }

    std::string how_it_is() const {
        if (!online_.home().at) return "no_place";
        if (!online_.fetcher().has_network()) return "no_internet";
        if (allowance_.is_busy(now())) return "busy";
        if (!failed_.empty()) return failed_;
        if (!asking_ && allowance_.used_up(now())) return "used_up";
        return answered_ > 0 ? "ok" : "asking";
    }

    json open(const Caller& caller) {
        if (viewers_.empty()) since_ = now();
        Bus::Watch& gone = viewers_[caller.name];
        if (!gone) gone = service_.when_gone(caller, [this, name = caller.name] { viewers_.erase(name); });
        look();
        return aircraft();
    }

    json range(const json& a) {
        const double km = a.at("km");
        if (!(km >= least_km && km <= most_km)) throw Refused("Choose a range between 10 and 400 km.");
        if (km == range_km_) return nullptr;
        range_km_ = km;
        keep();
        look();
        tell();
        return nullptr;
    }

    // ---- Asking

    // The last answer was for a smaller circle.
    bool is_too_small() const { return range_km_ > asked_km_; }

    double next() const {
        const double usual = asked_ + allowance_.apart(now(), now() - since_);
        const double soonest = is_too_small() && failed_.empty() ? asked_ : usual;
        return std::max({soonest, online_.fetcher().free_at(site), allowance_.free_at(now())});
    }

    void look() {
        if (!found_.empty() && now() - answered_ > forgotten_s) {
            found_.clear();
            tell();
        }
        const std::string how = how_it_is();
        if (how != told_) tell();
        const auto& you = online_.home().at;
        if (viewers_.empty() || asking_ || !you || !online_.fetcher().has_network() || now() < next()) return;
        asking_ = true;
        asked_ = now();
        allowance_.asked(now());
        keep();
        online_.fetcher().ask({site, question_for(*you, range_km_)},
                              [this, km = range_km_](const Reply& r) { return answered(r, km); });
    }

    bool answered(const Reply& r, double km) {
        asking_ = false;
        auto found = r.how == How::ok ? read_aircraft(r.body) : std::nullopt;
        failed_.clear();
        if (found) {
            found_ = std::move(*found);
            answered_ = now();
            asked_km_ = km;
        } else if (r.status == 429) {
            allowance_.too_much(now(), r.wait_s);
            keep();
        } else if (r.how != How::no_internet) {
            failed_ = r.how == How::refused ? "refused" : "no_answer";
        }
        tell();
        return found.has_value();
    }

    void tell() {
        told_ = how_it_is();
        service_.changed("aircraft");
    }

    void keep() const {
        online_.card().write(kept_as, {now(), {{"range_km", range_km_}, {"allowance", allowance_.kept()}}});
    }

    Online& online_;
    Service service_;
    std::map<std::string, Bus::Watch> viewers_;  // by their name on D-Bus
    Allowance allowance_;
    double since_ = 0;  // somebody looks since
    double range_km_ = 100;
    std::vector<Aircraft> found_;
    double asked_ = 0, answered_ = 0, asked_km_ = most_km;
    bool asking_ = false;
    std::string failed_, told_;
    Loop::Id timer_ = 0;
};
}  // namespace
}  // namespace ox::online::flights

namespace ox::online {
std::unique_ptr<Part> flights_part(Online& online) {
    return std::make_unique<flights::FlightsPart>(online);
}
}  // namespace ox::online
