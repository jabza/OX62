#include "people.hpp"

#include <cmath>

namespace ox::digital::contacts {
namespace {
constexpr size_t most_people = 5000;
constexpr size_t at_once = 100;  // that Stations takes
constexpr Millis together(20);
constexpr double day_s = 24 * 60 * 60;
}  // namespace

People::People(Bus& bus, const Clock& clock, std::function<void()> told)
    : loop_(bus.loop()),
      clock_(clock),
      told_(std::move(told)),
      stations_(bus, "Stations"),
      logbook_(bus, "Logbook") {
    logbook_.follow(
        "contacts",
        [this](const json&) {
            for (const auto& [call, person] : people_) wanted_.insert(call);
            soon();
        },
        [] { return json{{"limit", 1}}; });
}

void People::here(const std::string& band, const std::string& mode) {
    if (band == band_ && mode == mode_) return;
    band_ = band;
    mode_ = mode;
    ++question_;
    wanted_.clear();
    std::erase_if(people_, [&](const auto& p) { return people_.size() > most_people || !p.second.placed; });
    for (auto& [call, person] : people_) {
        Known& k = person.known;
        k.contacted = k.contacted_today = k.new_country = person.looked_up = false;
    }
}

void People::me(const std::string& call) {
    if (call == me_) return;
    me_ = call;
    home_ = {};
    if (me_.empty()) return;
    stations_.look("country_of", {{"calls", {me_}}}, [this, call](const Answer& a) {
        if (!a.ok || call != me_ || !a.value.is_array() || a.value.empty()) return;
        home_ = {a.value[0].value("continent", ""), a.value[0].value("prefix", "")};
        told_();
    });
}

void People::want(const std::string& call) {
    const auto p = people_.find(call);
    if (p != people_.end() && p->second.looked_up) return;
    wanted_.insert(call);
    soon();
}

std::optional<Known> People::find(const std::string& call) const {
    const auto p = people_.find(call);
    return p == people_.end() ? std::nullopt : std::optional(p->second.known);
}

std::optional<Known> People::all_of(const std::string& call) const {
    const auto p = people_.find(call);
    return p == people_.end() || !p->second.looked_up ? std::nullopt : std::optional(p->second.known);
}

// A turn's messages come one by one, and they are asked for together.
void People::soon() {
    if (asking_ || wanted_.empty()) return;
    asking_ = loop_.after(together, [this] {
        asking_ = 0;
        ask();
    });
}

void People::ask() {
    std::vector<std::string> calls, unplaced;
    while (!wanted_.empty() && calls.size() < at_once) {
        calls.push_back(wanted_.extract(wanted_.begin()).value());
        if (!people_[calls.back()].placed) unplaced.push_back(calls.back());
    }
    soon();
    if (unplaced.empty()) return look_up(calls);
    // Without their country the Logbook can still say whether they were contacted.
    stations_.look("country_of", {{"calls", unplaced}}, [this, calls](const Answer& a) {
        if (a.ok) countries(a.value);
        look_up(calls);
    });
}

void People::countries(const json& answer) {
    for (const json& one : answer) {
        Person& p = people_[one.at("call").get<std::string>()];
        p.placed = true;
        p.known.country = one.value("name", "");
        p.known.flag = one.value("iso", "");
        p.known.continent = one.value("continent", "");
        p.known.lat = one.value("lat", 0.0);
        p.known.lon = one.value("lon", 0.0);
    }
    told_();
}

void People::look_up(const std::vector<std::string>& calls) {
    json asked = json::array();
    for (const std::string& call : calls)
        asked.push_back({{"call", call}, {"country", people_[call].known.country}});
    const json question{{"calls", asked}, {"band", band_}, {"mode", mode_}};
    logbook_.look("worked", question, [this, n = question_](const Answer& a) {
        if (!a.ok || n != question_) return;
        const double midnight = std::floor(clock_.now() / day_s) * day_s;
        for (const auto& [call, log] : a.value.items()) {
            Person& p = people_[call];
            p.looked_up = true;
            p.known.contacted = log.value("here", false);
            p.known.new_country = log.value("new_country", false);
            const json last = log.value("last", json());
            p.known.contacted_today = p.known.contacted && last.is_number() && last.get<double>() >= midnight;
        }
        told_();
    });
}
}  // namespace ox::digital::contacts
