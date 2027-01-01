// Weather: the forecast for where you are, from Open-Meteo, and the weather charts and ship warnings that
// come over the radio. Its name on D-Bus is Weather, and what it offers there is in docs/services.md.
//
// The forecast is asked for while somebody looks at it, and only your place goes out, to a tenth of a degree.
// Charts and warnings are read by Digital, whoever wanted them, and kept here for 3 days. The radio is only
// borrowed for them after a person has turned Receive on, and while somebody has Weather open.
#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include "../hostile.hpp"
#include "../online.hpp"
#include "areas.hpp"
#include "charts.hpp"
#include "common/paths.hpp"
#include "common/text.hpp"
#include "common/who.hpp"
#include "forecast.hpp"
#include "receiving.hpp"
#include "ships.hpp"

namespace ox::online::weather {
namespace {
constexpr char site[] = "open_meteo";
constexpr double look_s = 5;  // how often it's thought about
constexpr double minute = 60;
constexpr double often_s = 15 * minute, after_failure_s = 2 * minute;
constexpr double another_place_km = 30;  // a forecast for a place so far away isn't yours any more
constexpr int64_t channels[] = {518'000, 490'000, 4'209'500};

class WeatherPart : public Part {
public:
    explicit WeatherPart(Online& online)
        : online_(online),
          service_(online.bus(), "Weather"),
          stations_(online.bus(), "Stations"),
          digital_(online.bus(), "Digital") {
        service_.look("forecast", [this](const json&, const Caller&) { return forecast(); });
        service_.look("charts", [this](const json&, const Caller&) { return charts(); });
        service_.look("ships", [this](const json&, const Caller&) {
            return json{{"channel_hz", channel_}, {"messages", ships_.list()}};
        });
        service_.look("receiving", [this](const json&, const Caller&) { return receiving(); });
        service_.look("pictures", [this](const json&, const Caller&) { return pictures(); });
        add_actions();
    }
    ~WeatherPart() override { online_.loop().cancel(timer_); }

    void start() override {
        if (const auto kept = online_.card().read("forecast")) forecast_ = *kept;
        if (const auto kept = online_.card().read("charts")) charts_.bring_back(kept->value);
        if (const auto kept = online_.card().read("ships")) ships_.bring_back(kept->value);
        if (const auto kept = online_.card().read("weather")) bring_back(kept->value);
        service_.start();
        stations_.follow("place", [this](const json& p) {
            town_ = text_of(p, "town", 40);
            service_.changed("forecast");
        });
        digital_.follow("chart", [this](const json& c) { chart_came(c); });
        digital_.follow("warnings", [this](const json& w) { warnings_came(w); });
        digital_.on_presence([this](bool there) {
            if (!there && std::exchange(coming_, {})) service_.changed("charts");  // nothing more comes of it
        });
        timer_ = online_.loop().every(online_.clock().lasting(look_s), [this] { look(); });
    }

    void home_changed() override {
        service_.changed("forecast");
        service_.changed("charts");  // the nearest area
        look();
    }

private:
    double now() const { return online_.clock().now(); }

    void add_actions() {
        service_.listen("open", [this](const json& a, const Caller& c) { return open(a, c); });
        service_.listen("close", [this](const json&, const Caller& c) {
            left(c.name);
            return json();
        });
        service_.listen("update", [this](const json&, const Caller&) { return update(); });
        service_.listen("listen", [this](const json& a, const Caller& c) { return receive(a, c); });
        service_.listen("area", [this](const json& a, const Caller& c) { return choose_area(a, c); });
        service_.listen("frequency",
                        [this](const json& a, const Caller& c) { return choose_frequency(a, c); });
        service_.listen("channel", [this](const json& a, const Caller& c) { return choose_channel(a, c); });
        service_.listen("straighten", [this](const json& a, const Caller& c) { return straighten(a, c); });
        service_.listen("opened", [this](const json& a, const Caller& c) {
            not_from_mcp(c);
            if (ships_.opened(a.at("id").get<int>())) ships_changed();
            return json();
        });
        service_.change("picture_change", [this](const json& a, const Caller&) { return rename(a); });
        service_.change("picture_delete", [this](const json& a, const Caller&) {
            if (!charts_.forget(a.at("file").get<std::string>()))
                throw Refused("That picture isn't there any more.");
            charts_changed();
            return json();
        });
    }

    // ---- Who looks

    json open(const json& a, const Caller& caller) {
        const std::string view = a.value("view", "forecast");
        if (view != "forecast" && view != "charts" && view != "ships" && view != "volmet")
            throw Refused("There is no such view.");
        Viewer& v = viewers_[caller.name];
        if (!v.gone) v.gone = service_.when_gone(caller, [this, name = caller.name] { left(name); });
        v.view = view;
        v.person = caller.user != "ox62-mcp";
        look();
        return nullptr;
    }

    void left(const std::string& name) {
        viewers_.erase(name);
        const bool somebody = std::ranges::any_of(viewers_, [](const auto& v) { return v.second.person; });
        if (!somebody) stop("");
    }

    bool somebody_looks_at_it() const {
        return std::any_of(viewers_.begin(), viewers_.end(),
                           [](const auto& v) { return v.second.view == "forecast"; });
    }

    // ---- The forecast

    bool is_for_here() const {
        const auto lat = number_of(forecast_.value, "lat"), lon = number_of(forecast_.value, "lon");
        const auto& you = online_.home().at;
        return lat && lon && you && km_between(*you, {*lat, *lon}) < another_place_km;
    }

    json forecast() const {
        json all{{"state", how_it_is()},
                 {"updated", 0},
                 {"again", std::ceil(next())},
                 {"place", town_},
                 {"credit", "Weather data by Open-Meteo.com"},
                 {"now", nullptr},
                 {"days", json::array()},
                 {"offset_s", 0},
                 {"take_care", nullptr}};
        if (!is_for_here()) return all;
        json f = forecast_.value;
        drop_past(f, now());
        all.update({{"updated", static_cast<int64_t>(forecast_.time)},
                    {"now", f["now"]},
                    {"days", f["days"]},
                    {"offset_s", f["offset_s"]},
                    {"take_care", take_care(f["days"])}});
        return all;
    }

    std::string how_it_is() const {
        if (!online_.home().at) return "no_place";
        if (!online_.fetcher().has_network()) return "no_internet";
        if (failed_) return "no_answer";
        return is_for_here() ? "ok" : "asking";
    }

    double next() const {
        const double usual = failed_         ? asked_ + after_failure_s
                             : is_for_here() ? forecast_.time + often_s
                                             : 0;
        return std::max(usual, online_.fetcher().free_at(site));
    }

    json update() {
        if (!online_.home().at) throw Refused("Choose your town first, in Settings, System, Grid square.");
        if (is_for_here() && now() < forecast_.time + minute) throw Refused("It's up to date.");
        ask();
        return nullptr;
    }

    void ask() {
        if (asking_) return;
        asking_ = true;
        asked_ = now();
        const Position at = rounded(*online_.home().at);
        online_.fetcher().ask({site, question_for(at)}, [this, at](const Reply& r) {
            asking_ = false;
            auto found = r.how == How::ok ? read_forecast(r.body) : std::nullopt;
            failed_ = !found && r.how != How::no_internet;
            if (found) {
                (*found)["lat"] = at.lat;
                (*found)["lon"] = at.lon;
                forecast_ = {now(), std::move(*found)};
                online_.card().write("forecast", forecast_);
            }
            service_.changed("forecast");
            return found.has_value();
        });
        service_.changed("forecast");
    }

    // ---- Charts

    const Area& area() const {
        const Area* chosen = area_called(area_);
        return chosen ? *chosen : nearest_area(online_.home().at);
    }

    int64_t chosen_hz() const {
        const auto it = frequencies_.find(area().name);
        return it == frequencies_.end() ? 0 : it->second;
    }

    // Where Auto goes now. 0: to the timetable.
    int64_t auto_hz() const {
        const Area& a = area();
        return sun_up(online_.home().at.value_or(a.at), static_cast<time_t>(now())) ? a.by_day : a.by_night;
    }

    json charts() const {
        json names = json::array(), next;
        for (const Area& a : areas()) names.push_back(a.name);
        if (!area().by_day) {
            const Coming c = next_of(-1, now());
            next = {
                {"title", c.slot->title}, {"station", c.slot->station}, {"hz", c.slot->hz}, {"time", c.time}};
        }
        return {{"areas", names},
                {"area", area().name},
                {"frequencies", area().hz},
                {"frequency", chosen_hz()},
                {"rows", charts_.rows(area().name, now())},
                {"coming_in", coming_in()},
                {"next", next},
                {"straight", straight_}};
    }

    json coming_in() const {
        if (!coming_) return nullptr;
        const Slot* slot = slot_of(coming_->hz, coming_->time);
        const double lasts = slot ? slot->seconds : 690;
        const int percent = std::clamp(static_cast<int>((now() - coming_->time) * 100 / lasts), 0, 99);
        return {{"row", slot && slot->kind >= 0 ? json(slot->kind) : json()},
                {"title", coming_->title},
                {"station", coming_->station},
                {"hz", coming_->hz},
                {"time", coming_->time},
                {"percent", percent},
                {"lines", coming_->lines},
                {"file", coming_->file}};
    }

    void chart_came(const json& says) {
        auto chart = chart_from(says);
        if (!chart) return;
        const bool ended = is_true(says, "ended"), finished = number_of(says, "mark").has_value();
        if (coming_ && coming_->file == chart->file && ended) coming_.reset();
        if (!ended) coming_ = chart;
        if (receiving_) receiving_->chart_is_coming(coming_ ? std::optional(coming_->time) : std::nullopt);
        if (finished && charts_.add(std::move(*chart))) return charts_changed();
        service_.changed("charts");
    }

    void charts_changed() {
        online_.card().write("charts", {now(), charts_.kept()});
        service_.changed("charts");
        service_.changed("pictures");
    }

    // For the Logbook, in the rows Digital has for its own.
    json pictures() const {
        json rows = json::array();
        for (const Chart& c : charts_.all())
            rows.push_back({{"file", c.file},
                            {"path", paths::data("pictures/" + c.file)},  // Digital's folder
                            {"time", c.time},
                            {"hz", c.hz},
                            {"kind", c.title.empty() ? "Weather chart" : c.title + ", " + c.station},
                            {"complete", true},
                            {"yours", false},
                            {"name", c.name},
                            {"note", c.note},
                            {"bytes", nullptr}});
        return rows;
    }

    json rename(const json& a) {
        Chart* c = charts_.find(a.at("file").get<std::string>());
        if (!c) throw Refused("That picture isn't there any more.");
        c->name = plain_text(a.at("name"), "The name", 80);
        c->note = plain_text(a.at("note"), "The note", 200);
        charts_changed();
        return nullptr;
    }

    // ---- Ship warnings

    void warnings_came(const json& list) {
        if (ships_.take(list, channel_now())) ships_changed();
    }

    void ships_changed() {
        online_.card().write("ships", {now(), ships_.kept()});
        service_.changed("ships");
    }

    // Also when it's somebody else who listens there. 0: nobody knows.
    int64_t channel_now() const {
        if (receiving_ && receiving_->what() == "ships") return receiving_->hz();
        const double hz = number_of(online_.radio(), "hz").value_or(0) + 1000;
        for (const int64_t c : channels)
            if (std::abs(hz - static_cast<double>(c)) < 500) return c;
        return 0;
    }

    // ---- Receive

    json receiving() const {
        return {{"what", receiving_ ? receiving_->what() : ""},
                {"hz", receiving_ ? json(receiving_->hz()) : json()},
                {"station",
                 receiving_ && receiving_->what() == "charts" ? sender_on(receiving_->hz()).station : ""},
                {"why", why_}};
    }

    json receive(const json& a, const Caller& caller) {
        not_from_mcp(caller);
        const std::string what = a.at("what");
        if (what.empty()) {
            stop("");
            return nullptr;
        }
        if (what != "charts" && what != "ships") throw Refused("There's nothing like that to receive.");
        // Then it also ends when that screen is gone.
        if (!viewers_.contains(caller.name)) throw Refused("Open Weather first.");
        if (online_.radio().is_null()) throw Refused("The radio isn't ready yet. Try again in a moment.");
        if (!online_.radio().value("sending", json()).is_null())
            throw Refused("Wait until the radio has finished sending.");
        const int64_t hz = wanted_hz(what);
        if (!hz && !online_.clock().is_set()) throw Refused("Set the clock first, in Settings, System.");
        if (receiving_ && receiving_->what() == what) return nullptr;
        stop("");
        receiving_ = std::make_unique<Receiving>(
            online_, what, hz, [this] { service_.changed("receiving", receiving()); },
            [this](const std::string& why) { stop(why); });
        service_.changed("receiving", receiving());
        return nullptr;
    }

    int64_t wanted_hz(const std::string& what) const {
        if (what == "ships") return channel_;
        return chosen_hz() ? chosen_hz() : auto_hz();
    }

    // why: empty when the person did it.
    void stop(const std::string& why) {
        why_ = why;
        if (!receiving_) return;
        receiving_.reset();
        coming_.reset();
        service_.changed("receiving", receiving());
        service_.changed("charts");
    }

    // ---- What is chosen, and stays so

    void chosen(const std::string& what) {
        if (receiving_ && receiving_->what() == what) receiving_->go_to(wanted_hz(what));
        keep();
        service_.changed(what);
    }

    json choose_area(const json& a, const Caller& caller) {
        not_from_mcp(caller);
        const std::string name = a.at("name");
        if (!area_called(name)) throw Refused("There is no such area.");
        area_ = name;
        chosen("charts");
        return nullptr;
    }

    json choose_frequency(const json& a, const Caller& caller) {
        not_from_mcp(caller);
        const int64_t hz = a.at("hz");
        if (hz && std::ranges::count(area().hz, hz) == 0)
            throw Refused("There are no charts on that frequency.");
        frequencies_[area().name] = hz;
        chosen("charts");
        return nullptr;
    }

    json choose_channel(const json& a, const Caller& caller) {
        not_from_mcp(caller);
        const int64_t hz = a.at("hz");
        if (std::ranges::count(channels, hz) == 0)
            throw Refused("There are no ship warnings on that frequency.");
        channel_ = hz;
        chosen("ships");
        return nullptr;
    }

    // slide: so many dots to the right, of the 1809. lean: so many more for every 1000 lines further down.
    json straighten(const json& a, const Caller& caller) {
        not_from_mcp(caller);
        const std::string station = a.at("station");
        const bool known = std::ranges::any_of(areas(), [&](const Area& one) {
            return std::ranges::any_of(one.hz, [&](int64_t hz) { return sender_on(hz).station == station; });
        });
        if (!known) throw Refused("There is no such station.");
        const double slide = a.at("slide"), lean = a.at("lean");
        if (!(std::abs(slide) <= 1809 && std::abs(lean) <= 1809)) throw Refused("That's too far.");
        straight_[station] = {{"slide", slide}, {"lean", lean}};
        keep();
        service_.changed("charts");
        return nullptr;
    }

    void keep() const {
        online_.card().write("weather", {now(),
                                         {{"area", area_},
                                          {"frequencies", frequencies_},
                                          {"channel", channel_},
                                          {"straight", straight_}}});
    }

    void bring_back(const json& kept) {
        if (!kept.is_object()) return;
        area_ = text_of(kept, "area", 20);
        const json given = kept.value("frequencies", json::object()),
                   straight = kept.value("straight", json::object());
        for (const Area& a : areas()) {
            if (const int64_t hz = static_cast<int64_t>(number_of(given, a.name.c_str()).value_or(0));
                std::ranges::count(a.hz, hz))
                frequencies_[a.name] = hz;
            for (const int64_t hz : a.hz)
                if (const std::string s = sender_on(hz).station; straight.is_object() && straight.contains(s))
                    straight_[s] = {{"slide", number_of(straight[s], "slide").value_or(0)},
                                    {"lean", number_of(straight[s], "lean").value_or(0)}};
        }
        if (const auto hz = static_cast<int64_t>(number_of(kept, "channel").value_or(0));
            std::ranges::count(channels, hz))
            channel_ = hz;
    }

    // ---- From time to time

    void look() {
        if (charts_.drop_old(now())) charts_changed();
        if (ships_.drop_old(now())) ships_changed();
        // Auto goes to another frequency when it gets dark.
        if (receiving_ && receiving_->what() == "charts" && !coming_ && !chosen_hz() && auto_hz() &&
            receiving_->hz() != auto_hz())
            receiving_->go_to(auto_hz());
        if (const std::string how = how_it_is(); how != told_) {
            told_ = how;
            service_.changed("forecast");
        }
        if (somebody_looks_at_it() && online_.home().at && online_.fetcher().has_network() && now() >= next())
            ask();
    }

    struct Viewer {
        std::string view;
        bool person = false;
        Bus::Watch gone;
    };

    Online& online_;
    Service service_;
    Client stations_, digital_;
    std::map<std::string, Viewer> viewers_;  // by their name on D-Bus

    std::string town_, told_;
    Stored forecast_;  // as read_forecast() gives it, with lat and lon
    bool asking_ = false, failed_ = false;
    double asked_ = 0;

    Charts charts_;
    std::optional<Chart> coming_;
    Ships ships_;
    std::string area_;                            // empty: the nearest
    std::map<std::string, int64_t> frequencies_;  // by area. 0: Auto
    int64_t channel_ = channels[0];
    json straight_ = json::object();  // by station

    std::unique_ptr<Receiving> receiving_;
    std::string why_;  // the last one ended
    Loop::Id timer_ = 0;
};
}  // namespace
}  // namespace ox::online::weather

namespace ox::online {
std::unique_ptr<Part> weather_part(Online& online) {
    return std::make_unique<weather::WeatherPart>(online);
}
}  // namespace ox::online
