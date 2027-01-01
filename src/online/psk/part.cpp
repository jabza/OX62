// PSK Reporter, a public map of who hears whom (pskreporter.info). Its name on D-Bus is Reporter, and what it
// offers there is in docs/services.md.
//
// Nothing of this happens until the person turns on report.on ("Report stations heard"), as both ways tell
// that site the person's callsign. Then it's told which callsigns the radio has read out of FT8, FT4, JS8 and
// WSPR, with the person's callsign and the first four characters of the grid square, at most one packet in
// five minutes. And while somebody looks, it's asked who has heard the person, at most once in five minutes.
#include <map>
#include <random>

#include "../hostile.hpp"
#include "../online.hpp"
#include "common/bands.hpp"
#include "packet.hpp"
#include "read.hpp"
#include "waiting.hpp"

namespace ox::online::psk {
namespace {
constexpr double look_s = 10;
constexpr double apart_s = 300, by_chance_s = 60;  // so that not everybody sends at the same moment
constexpr double new_s = 300;                      // an older hearing isn't news
constexpr double hour_s = 3600;
constexpr double ask_s = 310;
constexpr int first_ones = 3;  // packets that say how they are to be read
constexpr char in[] = "psk_reporter_in", out[] = "psk_reporter", kept_as[] = "reporter";
}  // namespace

class PskPart : public Part {
public:
    explicit PskPart(Online& online) : online_(online), service_(online.bus(), "Reporter") {
        service_.look("state", [this](const json&, const Caller&) { return state(); });
        service_.look("hears_me", [this](const json&, const Caller&) { return hears_me(); });
        service_.listen("open", [this](const json&, const Caller& c) {
            if (!viewers_.contains(c.name))
                viewers_[c.name] = service_.when_gone(c, [this, name = c.name] { viewers_.erase(name); });
            look();
            return json();
        });
        service_.listen("close", [this](const json&, const Caller& c) {
            viewers_.erase(c.name);
            return json();
        });
    }
    ~PskPart() override { online_.loop().cancel(timer_); }

    void start() override {
        sequence_.id = random_();
        next_ = now() + by_chance(apart_s);
        if (const auto kept = online_.memory().read(kept_as); kept && kept->value.is_object()) {
            waiting_.take_kept(kept->value);
            told_ = number_of(kept->value, "time").value_or(0);
            on_since_ = number_of(kept->value, "on_since").value_or(0);
        }
        online_.settings().on("report.on",
                              [this](const std::string&, const json& on) { turned(on == true); });
        online_.settings().on("me.", [this](const std::string&, const json&) { me_changed(); });
        timer_ = online_.loop().every(online_.clock().lasting(look_s), [this] { look(); });
        service_.start();
    }

private:
    double now() const { return online_.clock().now(); }
    double by_chance(double at_most_s) {
        return std::uniform_real_distribution<double>(0, at_most_s)(random_);
    }

    void turned(bool on) {
        if (on == (logbook_ != nullptr)) return;
        if (on) {
            if (!on_since_) on_since_ = now();
            logbook_ = std::make_unique<Client>(online_.bus(), "Logbook");
            // One row is enough to hear that there is something new.
            logbook_->follow(
                "heard", [this](const json&) { read_heard(); }, [] { return json{{"limit", 1}}; });
        } else {
            logbook_.reset();
            on_since_ = 0;
            waiting_.clear();
            forget_who_hears_me();
        }
        keep();
        look();
    }

    void me_changed() {
        if (me() != me_) forget_who_hears_me();
        me_ = me();
        look();
    }

    Me me() const {
        const Settings& s = online_.settings();
        const std::string call = s.get<std::string>("me.call", "");
        return {call.empty() ? "" : call + s.get<std::string>("me.ending", ""),
                s.get<std::string>("me.grid", ""), "OX62/" OX62_VERSION};
    }

    // Empty when nothing is in the way.
    std::string why_not() const {
        if (!logbook_) return "off";
        if (!is_callsign(me_.call) || !grid_position(me_.grid)) return "no_call";
        return online_.fetcher().has_network() && online_.clock().is_set() ? "" : "no_internet";
    }

    void look() {
        if (why_not().empty()) {
            if (waiting_.size() && now() >= next_ && online_.fetcher().free_at(in) <= now()) send();
            if (!viewers_.empty() && !asking_ && now() >= asked_ + ask_s) ask();
        }
        tell();
    }

    // ---- Who was heard

    void read_heard() {
        if (reading_ || !online_.clock().is_set()) return;
        reading_ = true;
        const double since = std::max(on_since_, now() - new_s);
        logbook_->look("heard", {{"source", "digital"}, {"since", std::llround(since)}, {"limit", 1000}},
                       [this, since](const Answer& a) {
                           reading_ = false;
                           if (!a.ok) return;
                           waiting_.add(list_of(a.value, "heard"), since);
                           look();
                       });
    }

    void send() {
        const std::vector<Heard> due = waiting_.due(now());
        if (due.empty()) return;
        next_ = now() + apart_s + by_chance(by_chance_s);
        const bool descriptors = packets_ < first_ones || described_ < now() - hour_s;
        size_t taken = 0;
        std::string bytes = packet(me_, due, now(), sequence_, descriptors, taken);
        const std::vector<Heard> in_it(due.begin(), due.begin() + static_cast<long>(taken));
        online_.fetcher().send_packet(in, std::move(bytes), [this, in_it, descriptors](bool sent) {
            if (!sent) return;
            ++packets_;
            if (descriptors) described_ = now();
            sequence_.reports += static_cast<uint32_t>(in_it.size());
            told_ = now();
            waiting_.told(in_it, now());
            keep();
            tell();
        });
    }

    void keep() {
        json k = waiting_.kept();
        k["time"] = told_;
        k["on_since"] = on_since_;
        online_.memory().write(kept_as, {now(), k});
    }

    // ---- Who hears me

    void ask() {
        asking_ = true;
        asked_ = now();
        std::string call;
        for (const char c : me_.call) call += c == '/' ? "%2F" : std::string(1, c);
        const std::string path =
            "/query?senderCallsign=" + call + "&flowStartSeconds=-3600&rronly=1&noactive=1&rptlimit=1000";
        online_.fetcher().ask({out, path}, [this, call = me_.call](const Reply& r) {
            asking_ = false;
            if (call != me_.call || !logbook_) return true;  // nobody wants it any more
            auto found = r.how == How::ok ? read_hears_me(r.body, call, now()) : std::nullopt;
            failed_ = !found;
            if (found) {
                reports_ = std::move(*found);
                updated_ = now();
            }
            service_.changed("hears_me");
            return found.has_value();
        });
    }

    void forget_who_hears_me() {
        reports_.clear();
        updated_ = asked_ = 0;
        failed_ = false;
        service_.changed("hears_me");
    }

    json hears_me() const {
        const std::string not_now = why_not();
        json rows = json::array();
        const auto here = grid_position(me_.grid);
        for (const HearsMe& h : reports_) {
            if (h.time < now() - hour_s) continue;
            json row{{"call", h.call},
                     {"grid", h.grid},
                     {"mode", h.mode},
                     {"hz", h.hz},
                     {"band", band_title(h.hz, 2)},
                     {"snr_db", h.snr_db ? json(*h.snr_db) : json()},
                     {"time", h.time},
                     {"lat", nullptr},
                     {"lon", nullptr},
                     {"km", nullptr}};
            if (const auto at = grid_position(h.grid)) {
                row["lat"] = at->lat, row["lon"] = at->lon;
                if (here) row["km"] = std::lround(km_between(*here, *at));
            }
            rows.push_back(std::move(row));
        }
        return {{"state", !not_now.empty() ? not_now
                          : failed_        ? "no_answer"
                          : updated_       ? "ok"
                                           : "getting"},
                {"updated", updated_},
                {"call", logbook_ ? me_.call : ""},
                {"reports", rows}};
    }

    // ----

    json state() const {
        const std::string not_now = why_not();
        return {{"state", not_now.empty() ? "on" : not_now},
                {"told", told_},
                {"stations", waiting_.told_since(now() - hour_s)},
                {"waiting", waiting_.size()}};
    }

    void tell() {
        json s = state();
        if (s != said_) service_.changed("state", said_ = std::move(s));
    }

    Online& online_;
    Service service_;
    std::unique_ptr<Client> logbook_;  // there as long as report.on is on
    std::mt19937 random_{std::random_device{}()};
    Me me_;

    Waiting waiting_;
    Sequence sequence_;
    double on_since_ = 0, next_ = 0, told_ = 0, described_ = 0;
    int packets_ = 0;
    bool reading_ = false;

    std::map<std::string, Bus::Watch> viewers_;  // by their name on D-Bus
    std::vector<HearsMe> reports_;
    double asked_ = 0, updated_ = 0;
    bool asking_ = false, failed_ = false;

    json said_;
    Loop::Id timer_ = 0;
};
}  // namespace ox::online::psk

namespace ox::online {
std::unique_ptr<Part> psk_part(Online& online) {
    return std::make_unique<psk::PskPart>(online);
}
}  // namespace ox::online
