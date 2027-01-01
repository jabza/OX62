// Explore: what is worth hearing now, from here. Its name on D-Bus is Explore, and what it offers there is in
// docs/services.md.
//
// Nothing is fetched for this. It asks Stations what there is, and what was reported on air if Activity has
// fetched that, and the forecast whether it can be heard.
#include <map>

#include "../countries.hpp"
#include "../hostile.hpp"
#include "../online.hpp"
#include "chance.hpp"
#include "choose.hpp"
#include "common/who.hpp"
#include "read.hpp"

namespace ox::online::explore {
namespace {
constexpr double fresh_s = 60;    // for so long a new list would be the same one
constexpr double stale_s = 3600;  // after that there is nothing more to come out of an old one
constexpr double hour_s = 3600, week_s = 7 * 86400;
constexpr size_t most_explored = 500;
constexpr char kept_as[] = "online.explored";

json to_json(const Idea& i) {
    return {
        {"id", i.id},       {"kind", i.kind}, {"name", i.name}, {"hears", i.hears},        {"text", i.text},
        {"hz", i.hz},       {"mode", i.mode}, {"iso", i.iso},   {"country", i.country},    {"bars", i.bars},
        {"until", i.until}, {"app", i.app},   {"page", i.page}, {"long_shot", i.long_shot}};
}
}  // namespace

class ExplorePart : public Part {
public:
    explicit ExplorePart(Online& online)
        : online_(online),
          service_(online.bus(), "Explore"),
          stations_(online.bus(), "Stations"),
          logbook_(online.bus(), "Logbook"),
          bands_(online.bus(), "Bands"),
          kept_(online.bus(), "Settings") {
        service_.look("explore", [this](const json& a, const Caller&) { return explore(a); });
        service_.listen("explored", [this](const json& a, const Caller& c) {
            not_from_mcp(c);
            return explored(a.at("id"));
        });
    }

    void start() override {
        kept_.look("kept", {{"name", kept_as}}, [this](const Answer& a) {
            if (a.ok && a.value.is_object())
                for (const auto& [id, time] : a.value.items())
                    if (time.is_number()) explored_[id] = time;
        });
        service_.start();
    }
    void home_changed() override {
        made_.reset();
        ++round_;  // what is under way was for another place
        gathering_ = false;
        service_.changed("explore");
    }

private:
    struct Made {
        double time = 0;
        Ideas ideas;
        std::set<std::string> explored;  // as it was then, or the next twelve would be others
    };

    double now() const { return online_.clock().now(); }

    json explore(const json& a) {
        const std::string show = a.value("show", "everything");
        if (show != "everything" && show != "stations" && show != "ham" && show != "air_sea" &&
            show != "mysteries")
            throw Refused("There is no such list.");
        const auto skip = a.value("skip", size_t{0});
        json answer{{"state", "ok"},
                    {"time", 0},
                    {"place_known", online_.home().at.has_value()},
                    {"ideas", json::array()},
                    {"more", false}};
        if (!online_.clock().is_set()) {
            answer["state"] = "clock";
            return answer;
        }
        if (!made_ || made_->time < now() - (skip ? stale_s : fresh_s)) {
            gather();
            answer["state"] = "getting";
            return answer;
        }
        Ideas shown;
        for (const Idea& i : made_->ideas)
            if (belongs_to(i, show)) shown.push_back(i);
        shown = choose(std::move(shown), show == "everything", made_->explored);
        for (size_t i = skip; i < shown.size() && i < skip + at_once; ++i)
            answer["ideas"].push_back(to_json(shown[i]));
        answer["time"] = made_->time;
        answer["more"] = shown.size() > skip + at_once;
        return answer;
    }

    json explored(const std::string& id) {
        const bool known = made_ && std::any_of(made_->ideas.begin(), made_->ideas.end(),
                                                [&](const Idea& i) { return i.id == id; });
        if (!known) throw Refused("That isn't in the list any more.");
        explored_[id] = now();
        std::erase_if(explored_, [this](const auto& e) { return e.second < now() - week_s; });
        while (explored_.size() > most_explored)
            explored_.erase(
                std::min_element(explored_.begin(), explored_.end(),
                                 [](const auto& x, const auto& y) { return x.second < y.second; }));
        kept_.change("keep", {{"name", kept_as}, {"value", explored_}});
        return nullptr;
    }

    // ---- Putting a list together

    void gather() {
        if (std::exchange(gathering_, true)) return;
        answers_.clear();
        const json on_now{{"on", "now"}, {"max", 200}};
        const auto find = [&](const std::string& as, json which) {
            which.update(on_now);
            ask(stations_, as, "find", which);
        };
        // Held back until all are asked, as an answer may be there at once.
        open_ = 1;
        // With a forecast it's known what reaches you. Without one it's only known what is meant for you.
        const bool for_here = !online_.home().at || !online_.sky().can_forecast();
        find("english", {{"kinds", {"broadcast"}}, {"language", "English"}, {"for_here", for_here}});
        if (const std::string own = language_of(online_.home().cc); !own.empty())
            find("own", {{"kinds", {"broadcast"}}, {"language", own}, {"for_here", for_here}});
        find("utility", {{"kinds", {"utility"}}});
        ask(stations_, "digital", "find", {{"kinds", {"digital"}}, {"max", 200}});
        ask(stations_, "special", "special", {{"view", "guide"}});
        ask(stations_, "volmet", "volmet", json::object());
        ask(stations_, "aircraft", "aircraft", json::object());
        ask(stations_, "local", "local", {{"on_air", true}});
        ask(stations_, "activity", "activity", {{"max", 100}});
        ask(logbook_, "heard", "heard", {{"since", std::llround(now() - hour_s)}, {"limit", 1000}});
        ask(bands_, "beacons", "beacons", json::object());
        one_less();
    }

    // What nobody answers is left out.
    void ask(Client& whom, const std::string& as, const std::string& what, const json& args) {
        ++open_;
        whom.look(what, args, [this, as, round = round_](const Answer& a) {
            if (round != round_) return;
            if (a.ok) answers_[as] = a.value;
            one_less();
        });
    }

    void one_less() {
        if (--open_ > 0) return;
        json calls = json::array();
        if (answers_["activity"].is_array() && !answers_.contains("countries"))
            for (const json& r : answers_["activity"])
                if (const std::string c = text_of(r, "call", 12); !c.empty() && calls.size() < 100)
                    calls.push_back(c);
        if (calls.empty()) return put_together();
        answers_["countries"] = nullptr;
        ask(stations_, "countries", "country_of", {{"calls", calls}});
    }

    void put_together() {
        const Home& home = online_.home();
        const Country* country = country_by_code(home.cc);
        const auto about = home.at ? home.at : country ? std::optional(country->middle) : std::nullopt;
        Ideas all;
        std::set<std::string> have;  // a station that speaks both languages comes twice
        for (Ideas some :
             {from_broadcasts(answers_["english"], now()), from_broadcasts(answers_["own"], now()),
              from_utility(answers_["utility"]), from_digital(answers_["digital"]),
              from_special(answers_["special"]), from_volmet(answers_["volmet"]),
              from_aircraft(answers_["aircraft"], home.at), from_local(answers_["local"]),
              from_reports(answers_["activity"], answers_["countries"]),
              from_ham_bands(about ? itu_region(*about) : 1)})
            for (Idea& i : some)
                if (!i.choices.empty() && have.insert(i.id).second) all.push_back(std::move(i));
        if (!home.at || !online_.sky().can_forecast()) return made(without_bars(std::move(all)));

        auto needed = std::make_shared<std::vector<Circuit>>(ways(all, *home.at));
        const int hour = static_cast<int>(now() / hour_s) % 24 + 1;  // VOACAP's hour 1 ends at 01:00
        auto ideas = std::make_shared<Ideas>(std::move(all));
        online_.sky().forecast({.first_hour = hour, .last_hour = hour, .circuits = *needed},
                               [this, needed, ideas, round = round_](const std::optional<Signals>& s) {
                                   if (round != round_) return;
                                   made(s ? with_bars(std::move(*ideas), *needed, *s) : without_bars(*ideas));
                               });
    }

    void made(Ideas ideas) {
        add_heard(ideas, heard());
        Made m{now(), std::move(ideas), {}};
        for (const auto& [id, time] : explored_)
            if (time > now() - week_s) m.explored.insert(id);
        made_ = std::move(m);
        gathering_ = false;
        answers_.clear();
        service_.changed("explore");
    }

    // Where the radio heard something in the last hour.
    std::vector<int64_t> heard() {
        std::vector<int64_t> all;
        for (const json& h : list_of(answers_["heard"], "heard"))
            if (const auto hz = number_of(h, "hz"); hz && *hz > 0) all.push_back(std::llround(*hz));
        for (const json& beacon : list_of(answers_["beacons"], "beacons"))
            for (const json& band : list_of(beacon, "bands"))
                if (is_true(band, "heard") && number_of(band, "when").value_or(0) > now() - hour_s)
                    all.push_back(std::llround(number_of(band, "hz").value_or(0)));
        return all;
    }

    Online& online_;
    Service service_;
    Client stations_, logbook_, bands_, kept_;
    std::map<std::string, double> explored_;  // when, UTC
    std::optional<Made> made_;
    bool gathering_ = false;
    int open_ = 0, round_ = 0;
    std::map<std::string, json> answers_;
};
}  // namespace ox::online::explore

namespace ox::online {
std::unique_ptr<Part> explore_part(Online& online) {
    return std::make_unique<explore::ExplorePart>(online);
}
}  // namespace ox::online
