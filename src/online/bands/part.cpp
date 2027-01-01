// Bands: which band to use now. Its name on D-Bus is Bands, and what it offers there is in docs/services.md.
//
// The forecast is kept as the signals that VOACAP gave, so that another power or a new hour only needs them
// counted again. What you hear is counted from the Logbook's Heard, and only while somebody looks. Check
// bands and Hear beacons are in files of their own, and at most one of them has the radio.
//
// A beacon is scored whenever the radio stands on its frequency in Morse mode, whoever has tuned it there:
// so MCP can listen for them with a borrow of its own, as it may not start anything here.
#include <algorithm>
#include <cmath>
#include <map>

#include "../hostile.hpp"
#include "../online.hpp"
#include "beacons.hpp"
#include "check.hpp"
#include "common/who.hpp"
#include "listening.hpp"
#include "outlook.hpp"
#include "you.hpp"

namespace ox::online::bands {
namespace {
constexpr double hour_s = 3600, look_s = 15;
constexpr double a_while_s = 14;  // so long on a band counts as having listened there
constexpr size_t rows_at_once = 1000, most_rows = 5000;
constexpr const char* all_bands[] = {"160m", "80m", "60m", "40m", "30m", "20m",
                                     "17m",  "15m", "12m", "10m", "6m"};
constexpr char kept_as[] = "bands";

// The sentence for cannot_check and cannot_listen.
std::string sentence(const std::string& why, bool beacons) {
    if (why == "clock")
        return beacons ? "The clock isn't set, so it can't tell the beacons apart."
                       : "The clock isn't set, so FT8 can't be read. Settings, System, Clock.";
    if (why == "transmitting") return "Wait until the radio has finished sending.";
    if (why == "no_radio") return "The radio isn't answering.";
    return "Something else is using the radio. Stop it first.";
}

int band_named(const std::string& name) {
    if (name == "all") return -1;
    for (size_t i = 0; i < beacon_bands.size(); ++i)
        if (name == beacon_bands[i].name) return static_cast<int>(i);
    throw Refused("The beacons aren't on that band.");
}
}  // namespace

class BandsPart : public Part {
public:
    explicit BandsPart(Online& online)
        : online_(online), service_(online.bus(), "Bands"), digital_(online.bus(), "Digital") {
        service_.look("state", [this](const json&, const Caller&) { return state(); });
        service_.look("you", [this](const json&, const Caller&) { return you(); });
        service_.look("beacons", [this](const json&, const Caller&) { return beacon_list(); });
        service_.listen("open", [this](const json&, const Caller& c) { return open(c); });
        service_.listen("close", [this](const json&, const Caller& c) {
            gone(c.name);
            return json();
        });
        on_press("check", [this](const json& a, const Caller& c) { check(a.at("on").get<bool>(), c); });
        on_press("listen", [this](const json& a, const Caller& c) { listen(a.at("on").get<bool>(), c); });
        on_press("band", [this](const json& a, const Caller&) { choose(a.at("name").get<std::string>()); });
        on_press("follow",
                 [this](const json& a, const Caller& c) { follow(a.at("call").get<std::string>(), c); });
        digital_.follow("state", [this](const json& s) { digital_says(s); });
        digital_.on_presence([this](bool there) {
            if (!there) digital_says(nullptr);
        });
    }
    ~BandsPart() override { online_.loop().cancel(timer_); }

    void start() override {
        take_kept();
        online_.settings().on("transmit.watts", [this](const std::string&, const json&) {
            put_in_words();
            tell();
        });
        timer_ = online_.loop().every(online_.clock().lasting(look_s), [this] { look(); });
        service_.start();
    }
    void home_changed() override {
        service_.changed("beacons");
        work_out();
        tell();
    }
    void sky_changed() override {
        work_out();
        tell();
    }
    void radio_changed() override {
        const json& radio = online_.radio();
        const bool quiet = radio.is_object() && radio.value("sending", json()).is_null();
        const int band = quiet && text_of(radio, "mode", 5) == "cw"
                             ? beacon_band_at(static_cast<int64_t>(number_of(radio, "hz").value_or(0)))
                             : -1;
        if (band != on_beacons_) {
            on_beacons_ = band;
            scores_.retuned(now());
            // About ten a second, so it's only listened to here.
            if (band < 0) {
                meter_.reset();
            } else if (!meter_) {
                meter_ = std::make_unique<Client>(online_.bus(), "Radio");
                meter_->follow("meter", [this](const json& m) { meter_says(m); });
            }
            service_.changed("beacons");
        }
        tell();
    }

private:
    double now() const { return online_.clock().now(); }

    template <class Fn>
    void on_press(const char* action, Fn fn) {
        service_.listen(action, [fn](const json& a, const Caller& c) {
            not_from_mcp(c);
            fn(a, c);
            return json();
        });
    }

    // ---- Who looks

    json open(const Caller& caller) {
        if (!viewers_.contains(caller.name))
            viewers_[caller.name] = service_.when_gone(caller, [this, name = caller.name] { gone(name); });
        if (!logbook_) {
            logbook_ = std::make_unique<Client>(online_.bus(), "Logbook");
            // One row is enough to hear that there is something new.
            logbook_->follow(
                "heard", [this](const json&) { read_heard(); }, [] { return json{{"limit", 1}}; });
        }
        online_.sky().watched(true);
        work_out();
        return state();
    }

    void gone(const std::string& name) {
        viewers_.erase(name);
        if (runner_ == name) end("");
        if (!viewers_.empty()) return;
        logbook_.reset();
        reading_ = false;
        online_.sky().watched(false);
    }

    // ---- What moves the radio

    std::string why_not() const {
        if (!online_.clock().is_set()) return "clock";
        const json& radio = online_.radio();
        if (!radio.is_object()) return "no_radio";
        if (!radio.value("sending", json()).is_null()) return "transmitting";
        const json by = radio.value("borrowed", json());
        // MCP gives way to a person.
        const bool taken = by.is_object() && by.value("by", "") != "online" && by.value("by", "") != "mcp";
        return taken ? "busy" : "";
    }

    void begin(const Caller& caller, bool beacons) {
        if (const std::string why = why_not(); !why.empty()) throw Refused(sentence(why, beacons));
        end("");
        // Before it's built, as that may fail.
        if (!viewers_.contains(caller.name)) open(caller);
        runner_ = caller.name;
    }

    void end(const std::string& why) {
        check_.reset();
        listening_.reset();
        runner_.clear();
        stopped_ = why;
        keep();
        service_.changed("beacons");
        tell();
    }

    void check(bool on, const Caller& caller) {
        if (!on) return check_ ? end("") : void();
        if (check_) return;
        begin(caller, false);
        check_ = std::make_unique<Check>(
            online_, [this] { tell(); },
            [this](const std::string& why) {
                if (why.empty()) checked_ = now();
                end(why);
            });
        tell();
    }

    void listen(bool on, const Caller& caller) {
        if (!on) return listening_ ? end("") : void();
        if (listening_) return;
        begin(caller, true);
        listening_ = std::make_unique<Listening>(
            online_, choice_, [this] { scores_.retuned(now()); }, [this](const auto& why) { end(why); });
        service_.changed("beacons");
        tell();
    }

    void choose(const std::string& name) {
        choice_ = band_named(name);
        if (listening_) listening_->choose(choice_);
        keep();
        service_.changed("beacons");
    }

    void follow(const std::string& call, const Caller& caller) {
        int found = -1;
        for (size_t i = 0; i < beacons.size(); ++i)
            if (call == beacons[i].call) found = static_cast<int>(i);
        if (found < 0 && !call.empty()) throw Refused("There is no beacon with that callsign.");
        if (found >= 0) listen(true, caller);
        if (listening_) listening_->follow(found);
        service_.changed("beacons");
    }

    // ---- What is heard

    void meter_says(const json& m) {
        // While it sends, or before the radio has got there, this isn't the band it was.
        const auto hz = number_of(m, "hz"), dbm = number_of(m, "dbm");
        if (on_beacons_ < 0 || !hz || !dbm) return;
        scores_.sample(now(), beacon_band_at(std::llround(*hz)), static_cast<float>(*dbm));
        const auto turn = static_cast<int64_t>(now() / beacon_turn_s);
        if (std::exchange(told_turn_, turn) != turn) service_.changed("beacons");
    }

    // A band counts as listened to once one of Digital's modes has been open there for a turn.
    void digital_says(const json& state) {
        digital_band_ = text_of(state, "by", 10).empty() ? "" : text_of(state, "band", 8);
        note_listening();
    }

    void note_listening() {
        if (!listening_to_.empty() && now() - listening_since_ >= a_while_s) {
            double& last = listened_[listening_to_];
            const bool news = last < now() - hour_s;
            last = now();
            if (news) service_.changed("you"), keep();
        }
        if (listening_to_ == digital_band_) return;
        listening_to_ = digital_band_;
        listening_since_ = now();
    }

    void read_heard() {
        heard_changed_ = true;
        if (reading_ || !logbook_) return;
        reading_ = true;
        heard_changed_ = false;
        read_page(std::make_shared<You>(), now() - hour_s, 0);
    }

    void read_page(std::shared_ptr<You> you, double since, size_t offset) {
        const json which{{"since", std::llround(since)}, {"limit", rows_at_once}, {"offset", offset}};
        logbook_->look("heard", which, [this, you, since, offset](const Answer& a) {
            reading_ = false;
            if (!a.ok) return;
            you->add(a.value.value("heard", json()), since);
            const size_t next = offset + rows_at_once;
            if (next < a.value.value("total", size_t{0}) && next < most_rows) {
                reading_ = true;
                return read_page(you, since, next);
            }
            you_ = std::move(*you);
            service_.changed("you");
            if (heard_changed_) read_heard();
        });
    }

    json you() const {
        json all = json::array();
        for (const char* band : all_bands) {
            const auto heard = you_.bands().find(band);
            const auto listened = listened_.find(band);
            json b{{"band", band},
                   {"stations", 0},
                   {"farthest_km", nullptr},
                   {"listened", 0},
                   {"places", json::array()}};
            double last = listened == listened_.end() ? 0 : listened->second;
            if (heard != you_.bands().end()) {
                const HeardHere& h = heard->second;
                last = std::max(last, h.last);
                b["stations"] = h.calls.size();
                if (h.farthest_km) b["farthest_km"] = *h.farthest_km;
                for (const Position& p : h.places) b["places"].push_back({{"lat", p.lat}, {"lon", p.lon}});
            }
            if (last > now() - hour_s) b["listened"] = last;
            all.push_back(std::move(b));
        }
        return all;
    }

    json beacon_list() const {
        const auto& home = online_.home().at;
        json list = json::array();
        for (size_t i = 0; i < beacons.size(); ++i) {
            const Position at = *grid_position(beacons[i].grid);
            json bands = json::array();
            for (size_t b = 0; b < beacon_bands.size(); ++b) {
                const Heard& h = scores_.of(static_cast<int>(i), static_cast<int>(b));
                bands.push_back({{"band", beacon_bands[b].name},
                                 {"hz", beacon_bands[b].hz},
                                 {"when", h.when},
                                 {"heard", h.heard},
                                 {"snr_db", h.snr_db},
                                 {"power_w", h.heard ? json(weakest_power_w(h.snr_db)) : json()}});
            }
            list.push_back({{"call", beacons[i].call},
                            {"place", beacons[i].place},
                            {"lat", at.lat},
                            {"lon", at.lon},
                            {"km", home ? json(std::lround(km_between(*home, at))) : json()},
                            {"bands", bands}});
        }
        std::stable_sort(list.begin(), list.end(),
                         [](const json& a, const json& b) { return a["km"] < b["km"]; });
        const int following = listening_ ? listening_->following() : -1;
        return {{"listening", listening_ != nullptr},
                {"band_choice", choice_ < 0 ? "all" : beacon_bands[static_cast<size_t>(choice_)].name},
                {"following", following < 0 ? "" : beacons[static_cast<size_t>(following)].call},
                {"now", on_air()},
                {"beacons", list}};
    }

    json on_air() const {
        if (on_beacons_ < 0 || !online_.clock().is_set()) return nullptr;
        const BeaconBand& band = beacon_bands[static_cast<size_t>(on_beacons_)];
        return {{"band", band.name},
                {"hz", band.hz},
                {"beacon", beacons[static_cast<size_t>(beacon_on(on_beacons_, now()))].call},
                {"ends_time", (std::floor(now() / beacon_turn_s) + 1) * beacon_turn_s}};
    }

    // ---- The forecast

    // For this place and month, with the sunspots expected in it. Nobody needs it while the app is closed.
    void work_out() {
        const auto& home = online_.home().at;
        if (viewers_.empty() || !home || !online_.sky().can_forecast()) return;
        const time_t t = static_cast<time_t>(now());
        std::tm date{};
        gmtime_r(&t, &date);
        const Asked key{date.tm_year + 1900, date.tm_mon + 1, home->lat, home->lon, online_.sky().sunspots()};
        if (asked_ == key) return;
        asked_ = key;
        online_.sky().forecast({.circuits = outlook_circuits(*home)}, [this, key](std::optional<Signals> s) {
            if (asked_ != key) return;  // another one is under way
            if (!s) asked_.reset();     // the next one that looks tries again
            signals_ = std::move(s);
            put_in_words();
            tell();
        });
    }

    void put_in_words() {
        words_.clear();
        if (signals_ && asked_)
            words_ = outlook(*signals_, {asked_->lat, asked_->lon},
                             online_.settings().get("transmit.watts", 5.0), asked_->year, asked_->month);
    }

    json forecast() const {
        json all = json::array();
        for (const char* band : all_bands) {
            const auto it = words_.find(band);
            const Words w = it == words_.end() ? Words() : it->second;
            all.push_back({{"band", band},
                           {"day", w.day},
                           {"night", w.night},
                           {"near_day", w.near_day},
                           {"near_night", w.near_night}});
        }
        return all;
    }

    // ---- State

    json state() const {
        const Sky& sky = online_.sky();
        const auto k = sky.k(), flux = sky.flux();
        const auto flare = sky.flare();
        const auto& home = online_.home().at;
        const bool dated = online_.clock().is_set();
        const auto value = [](const std::optional<Figure>& f) { return f ? json(f->value) : json(); };
        const auto time = [](const std::optional<Figure>& f) { return f ? json(f->time) : json(); };
        return {{"day_here", home && dated ? json(sun_up(*home, static_cast<time_t>(now()))) : json()},
                {"forecast", forecast()},
                {"k", value(k)},
                {"k_time", time(k)},
                {"sunspots", dated ? json(std::lround(sky.sunspots())) : json()},
                {"flux", value(flux)},
                {"flux_time", time(flux)},
                {"flare", flare ? flare->size : ""},
                {"forecast_from", sky.fetched()},
                {"forecast_state", sky.state()},
                {"checking", check_ ? check_->state() : json()},
                {"checked", checked_},
                {"stopped", stopped_},
                {"cannot_check", why_not()},
                {"cannot_listen", why_not()}};
    }

    void tell() {
        if (viewers_.empty() && told_.is_object()) return;
        json s = state();
        if (s != told_) service_.changed("state", told_ = std::move(s));
    }

    void look() {
        note_listening();
        work_out();
        tell();
        if (on_beacons_ >= 0) keep();
    }

    // Until the radio is switched off.
    void keep() {
        json listened = json::object();
        for (const auto& [band, last] : listened_) listened[band] = last;
        online_.memory().write(
            kept_as, {now(), {{"listened", listened}, {"checked", checked_}, {"beacons", scores_.kept()}}});
    }

    void take_kept() {
        const auto kept = online_.memory().read(kept_as);
        if (!kept || !kept->value.is_object()) return;
        const json& k = kept->value;
        checked_ = number_of(k, "checked").value_or(0);
        for (const char* band : all_bands)
            if (const auto last = number_of(k.value("listened", json()), band)) listened_[band] = *last;
        scores_.take_kept(k.value("beacons", json()));
    }

    struct Asked {
        int year, month;
        double lat, lon, sunspots;
        bool operator==(const Asked&) const = default;
    };

    Online& online_;
    Service service_;
    Client digital_;
    std::unique_ptr<Client> logbook_, meter_;    // only as long as what they tell is of use
    std::map<std::string, Bus::Watch> viewers_;  // by their name on D-Bus

    std::unique_ptr<Check> check_;
    std::unique_ptr<Listening> listening_;
    std::string runner_, stopped_;
    double checked_ = 0;

    int choice_ = -1;
    int on_beacons_ = -1;  // the band, while the radio stands on a beacons' frequency in Morse mode
    Scores scores_;
    int64_t told_turn_ = 0;

    You you_;
    bool reading_ = false, heard_changed_ = false;
    std::string digital_band_, listening_to_;
    double listening_since_ = 0;
    std::map<std::string, double> listened_;

    std::optional<Asked> asked_;
    std::optional<Signals> signals_;
    std::map<std::string, Words> words_;  // by band
    json told_;
    Loop::Id timer_ = 0;
};
}  // namespace ox::online::bands

namespace ox::online {
std::unique_ptr<Part> bands_part(Online& online) {
    return std::make_unique<bands::BandsPart>(online);
}
}  // namespace ox::online
