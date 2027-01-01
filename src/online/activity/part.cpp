// Activity: who has been reported on air, also from hills and parks. Its name on D-Bus is Activity, and what
// it offers there is in docs/services.md.
//
// It asks HamQTH, and Spothole for hills and parks, once a minute and every two while somebody looks; more
// slowly when only the marks on the main screen need it (display.mark_activity), and not at all otherwise.
// What it finds goes to Stations as well, which puts the names on the screen. Nothing about the person is
// sent but the continent.
#include <algorithm>
#include <map>

#include "../countries.hpp"
#include "../online.hpp"
#include "callsigns.hpp"
#include "common/bands.hpp"
#include "counts.hpp"
#include "read.hpp"
#include "report.hpp"

namespace ox::online::activity {
namespace {
constexpr double look_s = 10;     // how often it's thought about
constexpr double looked_s = 180;  // a question without open counts as somebody who looks for so long
constexpr double silent_s = 180;  // without an answer for so long, it isn't working
constexpr double gone_s = 3600;   // the site doesn't have this any more: hardly asked again
constexpr double minute = 60;
constexpr size_t most_rows = 1000;

const char* continent_name(const std::string& code) {
    static const std::map<std::string, const char*> names{
        {"AF", "Africa"},  {"AN", "Antarctica"},    {"AS", "Asia"},         {"EU", "Europe"},
        {"OC", "Oceania"}, {"NA", "North America"}, {"SA", "South America"}};
    const auto it = names.find(code);
    return it == names.end() ? "" : it->second;
}

struct Viewer {
    std::string show;     // "nearby", "everyone", "places", or empty: doesn't look at the list
    bool counts = false;  // looks at Bands
    bool counts_nearby = true;
    Bus::Watch gone;
};

// What is asked for again and again.
struct Feed {
    bool asking = false, failed = false;
    double asked = 0, answered = 0;
};
}  // namespace

class ActivityPart : public Part {
public:
    explicit ActivityPart(Online& online)
        : online_(online),
          service_(online.bus(), "Activity"),
          stations_(online.bus(), "Stations"),
          callsigns_(online.bus(), [this] { more_is_known(); }) {
        service_.look("state", [this](const json&, const Caller&) { return state(); });
        service_.look("reports", [this](const json& a, const Caller&) { return reports(a); });
        service_.look("counts", [this](const json& a, const Caller&) { return counts(a); });
        service_.listen("open", [this](const json& a, const Caller& c) { return open(a, c); });
        service_.listen("close", [this](const json& a, const Caller& c) { return close(a, c); });
        stations_.on_presence([this](bool there) {
            if (there) tell_stations(reports_.all());  // it only keeps them while it runs
        });
    }
    ~ActivityPart() override { online_.loop().cancel(timer_); }

    void start() override {
        if (const auto kept = online_.memory().read("reports")) try {
                near_to_ = kept->value.at("continent");
                reports_.add(kept->value.at("reports"), now());
            } catch (const json::exception&) {  // of another version
            }
        service_.start();
        // Not at once: Stations may not have said yet where this is.
        timer_ = online_.loop().every(online_.clock().lasting(look_s), [this] { look(); });
    }

    void home_changed() override {
        service_.changed("reports");  // the distances
        if (continent().empty() || continent() == near_to_) return;
        near_to_ = continent();
        reports_.forget_near();
        find_near();
        skimmers_[1] = {};
        spots_[1].asked = skimmed_[1].asked = skimmed_[1].answered = 0;
        look();
    }

private:
    double now() const { return online_.clock().now(); }
    const std::string& continent() const { return online_.home().continent; }

    // ---- The doors

    json state() {
        return {{"state", how_it_is()},
                {"updated", updated_},
                {"continent", continent()},
                {"continent_name", continent_name(continent())}};
    }

    std::string how_it_is() const {
        if (!online_.fetcher().has_network()) return "no_internet";
        if (updated_ > now() - silent_s) return "ok";
        return spots_[0].failed || spots_[1].failed ? "no_answer" : "getting";
    }

    json open(const json& a, const Caller& caller) {
        const bool bands = a.value("for", "") == "bands";
        const std::string show = a.value("show", "nearby");
        if (!bands && show != "nearby" && show != "everyone" && show != "places")
            throw Refused("There is no such list.");
        Viewer& v = viewers_[caller.name];
        if (!v.gone)
            v.gone = service_.when_gone(caller, [this, name = caller.name] { viewers_.erase(name); });
        if (bands) {
            v.counts = true;
            v.counts_nearby = a.value("nearby", true);
        } else {
            v.show = show;
        }
        look();
        return state();
    }

    json close(const json& a, const Caller& caller) {
        const auto it = viewers_.find(caller.name);
        if (it == viewers_.end()) return nullptr;
        const std::string which = a.value("for", "");
        if (which != "bands") it->second.show.clear();
        if (which != "activity") it->second.counts = false;
        if (it->second.show.empty() && !it->second.counts) viewers_.erase(it);
        return nullptr;
    }

    json reports(const json& a) {
        looked_ = now();
        const std::string show = a.value("show", "nearby"), mode = a.value("mode", "all"),
                          band = a.value("band", "");
        looked_show_ = show;
        std::vector<const Report*> found;
        for (const Report& r : reports_.all()) {
            const bool shown = show == "places" ? !r.reference.empty() : show == "everyone" || r.near > 0;
            if (!r.over && shown && fits(r, mode) && (band.empty() || r.band == band)) found.push_back(&r);
        }
        if (a.value("order", "newest") == "frequency")
            std::stable_sort(found.begin(), found.end(), [](auto* x, auto* y) { return x->hz < y->hz; });
        const size_t from = std::min<size_t>(a.value("from", 0u), found.size());
        const size_t to = std::min(found.size(), from + std::min<size_t>(a.value("max", 100u), most_rows));
        json rows = json::array();
        for (size_t i = from; i < to; ++i) rows.push_back(row(*found[i]));
        return {{"total", found.size()}, {"from", from}, {"reports", rows}};
    }

    static bool fits(const Report& r, const std::string& mode) {
        if (mode == "morse") return r.mode == "cw";
        if (mode == "digital") return r.mode == "digital";
        return mode != "voice" || (r.mode != "cw" && r.mode != "digital");
    }

    json row(const Report& r) {
        json j = r;
        for (const char* ours : {"near", "over"}) j.erase(ours);
        const Owner* owner = callsigns_.find(r.call);
        j.update({{"country", owner ? owner->country : ""},
                  {"flag", owner ? owner->iso : ""},
                  {"continent", owner ? owner->continent : ""},
                  {"km", nullptr}});
        const std::optional<Position> at = r.at ? r.at : owner ? owner->middle : std::nullopt;
        if (at) j["lat"] = at->lat, j["lon"] = at->lon;
        if (at && online_.home().at) j["km"] = std::lround(km_between(*online_.home().at, *at));
        return j;
    }

    json counts(const json& a) {
        looked_ = now();
        const bool near = a.value("nearby", true) && !continent().empty();
        const Counted c = count(reports_.all(), skimmers_[near], near, callsigns_, now());
        json bands = json::array(), places = json::array();
        for (const auto& [band, stations] : c.stations)
            bands.push_back({{"band", band}, {"stations", stations}, {"span_min", span_min(near)}});
        for (const Spot& s : c.places)
            places.push_back(
                {{"band", s.band}, {"lat", s.at.lat}, {"lon", s.at.lon}, {"stations", s.stations}});
        return {{"counts", bands}, {"places", places}};
    }

    // The automatic receivers are asked for half an hour. Without them it's from the oldest report on.
    int span_min(bool near) const {
        if (skimmed_[near].answered > now() - counted_s) return static_cast<int>(counted_s / minute);
        if (reports_.all().empty()) return 0;
        const double since = now() - reports_.all().back().when;
        return static_cast<int>(std::min(since, counted_s) / minute);
    }

    // ---- Asking

    struct Needed {
        bool spots[2] = {}, skimmed[2] = {}, places = false;  // [1]: heard on your own continent
        bool somebody_looks = false;
    };
    Needed needed() const {
        Needed n;
        const bool known = !continent().empty();
        const auto add = [&](const std::string& show) {
            n.somebody_looks = true;
            n.spots[show == "nearby" && known] = true;
            n.places |= show == "places";
        };
        for (const auto& [name, v] : viewers_) {
            if (!v.show.empty()) add(v.show);
            if (!v.counts) continue;
            add(v.counts_nearby ? "nearby" : "everyone");
            n.skimmed[v.counts_nearby && known] = true;
        }
        if (looked_ > now() - looked_s) add(looked_show_);
        if (online_.settings().get("display.mark_activity", false)) {
            n.spots[known] = true;
            n.places = true;
        }
        return n;
    }

    void look() {
        if (reports_.drop_old(now())) service_.changed("reports");
        const Needed n = needed();
        const double often = n.somebody_looks ? 1 : 3;
        for (const bool near : {true, false}) {
            if (n.spots[near] && is_due(spots_[near], often * minute)) ask_spots(near);
            if (n.skimmed[near] && is_due(skimmed_[near], minute)) ask_skimmers(near);
        }
        if (n.places && is_due(places_, std::max(2.0, often) * minute)) ask_places();
        tell_state();
    }

    bool is_due(const Feed& f, double every_s) const {
        return !f.asking && now() >= f.asked + every_s - look_s / 2 && online_.fetcher().has_network();
    }

    void ask(Feed& f, const std::string& site, const std::string& path,
             std::function<bool(const std::string& body)> take) {
        f.asking = true;
        f.asked = now();
        online_.fetcher().ask({site, path}, [this, &f, take, asked_near = near_to_](const Reply& r) {
            f.asking = false;
            if (near_to_ != asked_near) return r.how == How::ok;  // it's about another continent
            const bool good = r.how == How::ok && take(r.body);
            f.failed = !good;
            if (good) f.answered = now();
            if (r.gone()) f.asked = now() + gone_s;
            tell_state();
            return good || r.gone();
        });
    }

    std::string from_here(bool near) const { return near ? "&fromCont=" + continent() : ""; }

    Where where(bool near) const {
        const auto& at = online_.home().at;
        return {[this](int64_t hz) { return band_of(hz); }, at ? itu_region(*at) : 1,
                near ? continent() : ""};
    }

    // What the radio can tune to, by itself or with a transverter that is on.
    std::string band_of(int64_t hz) const {
        if (hz > 60'000'000 && !over_a_transverter(hz)) return "";
        if (hz >= 69'900'000 && hz <= 70'500'000) return "4m";
        if (hz >= 144'000'000 && hz <= 148'000'000) return "2m";
        if (hz >= 420'000'000 && hz <= 450'000'000) return "70cm";
        return in_ham_band(hz) ? band_title(hz, 2) : "";  // region 2 has the widest bands
    }

    bool over_a_transverter(int64_t hz) const {
        for (const std::string n : {"1", "2"}) {
            const std::string name = "transverter." + n + ".";
            if (online_.settings().get(name + "on", false) &&
                hz >= online_.settings().get(name + "from_hz", int64_t{0}) &&
                hz <= online_.settings().get(name + "to_hz", int64_t{0}))
                return true;
        }
        return false;
    }

    void ask_spots(bool near) {
        ask(spots_[near], "hamqth", "/api/v2/spots?limit=200" + from_here(near),
            [this, near](const auto& body) {
                auto found = read_hamqth(body, where(near));
                if (!found) return false;
                updated_ = now();
                take(std::move(*found));
                return true;
            });
    }

    void ask_places() {
        ask(places_, "spothole", "/api/v3/spots?activity=SOTA,POTA,WWFF,WWBOTA,HOTA,LLOTA&max_age=3600",
            [this](const auto& body) {
                auto found = read_spothole(body, where(false));
                if (found) take(std::move(*found));
                return found.has_value();
            });
    }

    void ask_skimmers(bool near) {
        // Only what is new since the last answer, with a little of the time before.
        const double since = std::min(counted_s, now() - skimmed_[near].answered + minute);
        ask(skimmed_[near], "hamqth",
            "/api/v2/rbn?maxAge=" + std::to_string(std::lround(since)) + from_here(near),
            [this, near](const auto& body) {
                const auto found = read_rbn(body, [this](int64_t hz) { return band_of(hz); }, now());
                if (!found) return false;
                skimmers_[near].add(*found, now());
                service_.changed("counts");
                return true;
            });
    }

    // ---- What came

    void take(std::vector<Report> found) {
        const std::vector<Report> changed = reports_.add(std::move(found), now());
        if (changed.empty()) return;
        find_near();
        online_.memory().write("reports", {now(), {{"continent", near_to_}, {"reports", reports_.all()}}});
        tell_stations(changed);
        service_.changed("reports");
        service_.changed("counts");
    }

    void more_is_known() {
        find_near();
        service_.changed("reports");
        service_.changed("counts");
    }

    void find_near() {
        reports_.find_near(continent(), [this](const std::string& call) {
            const Owner* owner = callsigns_.find(call);
            return owner ? owner->continent : "";
        });
    }

    void tell_stations(const std::vector<Report>& some) {
        json spots = json::array();
        for (const Report& r : some)
            spots.push_back({{"call", r.call},
                             {"hz", r.hz},
                             {"mode", r.mode},
                             {"kind", r.kind},
                             {"reference", r.reference},
                             {"place", r.place},
                             {"note", r.note},
                             {"by", r.by},
                             {"time", std::llround(r.when)},
                             {"over", r.over}});
        if (!spots.empty()) stations_.listen("spots", spots, [](const Answer&) {});
    }

    void tell_state() {
        json s = state();
        if (s != told_) service_.changed("state", told_ = std::move(s));
    }

    Online& online_;
    Service service_;
    Client stations_;
    Callsigns callsigns_;
    Reports reports_;
    Skimmers skimmers_[2];  // [1]: heard on your own continent
    Feed spots_[2], skimmed_[2], places_;
    std::map<std::string, Viewer> viewers_;  // by their name on D-Bus
    double updated_ = 0, looked_ = 0;
    std::string looked_show_;
    std::string near_to_;  // the continent that "near" in the reports is about
    json told_;
    Loop::Id timer_ = 0;
};
}  // namespace ox::online::activity

namespace ox::online {
std::unique_ptr<Part> activity_part(Online& online) {
    return std::make_unique<activity::ActivityPart>(online);
}
}  // namespace ox::online
