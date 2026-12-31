// What the Digital service says of itself, and the actions that the frame itself has.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "common/mcp.hpp"
#include "digital.hpp"

namespace ox::digital {
namespace {
constexpr double wrong_clock_s = 0.8;

std::string sentence(const char* format, double value) {
    char text[200];
    std::snprintf(text, sizeof text, format, value);
    return text;
}
}  // namespace

std::string Digital::who(const Caller& caller) {
    if (caller.user == "ox62-mcp") return "mcp";
    if (caller.user == "ox62-online") return "online";
    if (caller.user == "root") return "system";
    return "person";
}

void Digital::on_listen(const std::string& action, Service::Handler fn) {
    service_.listen(action, [this, fn = std::move(fn)](const json& args, const Caller& caller) {
        if (open_ && open_->by == "person" && who(caller) != "person") {
            not_from_mcp(caller);
            throw Refused("Digital modes has the radio.");
        }
        return fn(args, caller);
    });
}

void Digital::offer() {
    service_.look("state", [this](const json&, const Caller&) { return state(); });
    service_.look("places", [this](const json& a, const Caller&) { return places(a); });
    service_.look("decoding", [this](const json&, const Caller&) { return json(decoding_); });

    on_listen("open", [this](const json& a, const Caller& c) { return open(a, c); });
    service_.listen("close", [this](const json&, const Caller& c) -> json {
        // One that had to give way to somebody else has nothing to close.
        if (open_ && open_->by == who(c)) close();
        return nullptr;
    });
    on_listen("band", [this](const json& a, const Caller&) -> json {
        band(a.at("by").get<int>());
        return nullptr;
    });
    on_listen("tune", [this](const json& a, const Caller&) -> json {
        tune(a.at("hz").get<int64_t>());
        return nullptr;
    });
    on_listen("mark", [this](const json& a, const Caller&) -> json {
        mark(a.at("hz").get<float>());
        return nullptr;
    });
    on_listen("clear_spot", [this](const json&, const Caller&) -> json {
        const auto hz = quiet_spot();
        if (!hz) throw Refused("No free place was found yet.");
        mark(*hz);
        return nullptr;
    });

    service_.send("watts", [this](const json& a, const Caller& c) -> json {
        not_from_mcp(c);
        set_watts(a.at("watts").get<double>());
        return nullptr;
    });
    service_.send("stop", [this](const json&, const Caller& c) -> json {
        not_from_mcp(c);
        stop();
        return nullptr;
    });
}

json Digital::state() const {
    json j{{"by", nullptr},       {"mode", nullptr},        {"kind", ""},
           {"doing", nullptr},    {"hz", nullptr},          {"band", ""},
           {"turn_s", nullptr},   {"turn_time", nullptr},   {"mark_hz", nullptr},
           {"mark_busy", false},  {"watts", nullptr},       {"sending", nullptr},
           {"can_send", nullptr}, {"clock_off_s", nullptr}, {"auto", nullptr},
           {"notice", nullptr}};
    if (!open_) return j;
    const Open& o = *open_;
    const bool armed = std::any_of(parts_.begin(), parts_.end(), [](const auto& p) { return p->armed(); });
    j.update({{"by", o.by}, {"mode", o.mode->name}, {"kind", o.kind->name}, {"hz", o.hz}, {"band", o.band}});
    j["doing"] = on_air_.on_air()     ? "sending"
                 : armed || sending() ? "armed"
                 : reading_           ? "reading"
                                      : "listening";
    if (const auto turn = turns_.now()) j.update({{"turn_s", turn->s}, {"turn_time", turn->begins}});
    if (o.mark_hz > 0) j["mark_hz"] = o.mark_hz;
    if (o.mode->sender) j["watts"] = watts();
    if (on_air_.on_air() && part_ < waves_.size()) j["sending"] = on_the_air();
    if (const auto why = why_not_send()) j["can_send"] = *why;
    if (const auto off = clock_off_.s(clock_.now())) j["clock_off_s"] = std::round(*off * 10) / 10;
    if (const auto words = notice()) j["notice"] = *words;
    for (const auto& p : parts_) {
        if (const auto a = p->automatic()) j["auto"] = *a;
        if (p->busy(o.mark_hz).value_or(false)) j["mark_busy"] = true;
    }
    return j;
}

json Digital::on_the_air() const {
    const Wave& w = waves_[part_];
    const double length = static_cast<double>(length_) / rate;
    const double out = length ? 1 - (on_air_.ends() - clock_.now()) / length : 1;
    json j{{"text", w.text},
           {"done", std::lround(std::clamp(out, 0.0, 1.0) * static_cast<double>(w.text.size()))},
           {"ends_time", std::round(on_air_.ends() * 10) / 10},
           {"part", part_ + 1},
           {"parts", waves_.size()},
           {"name", nullptr}};
    if (!asker_.name().empty()) j["name"] = asker_.name();
    return j;
}

json Digital::places(const json& args) const {
    const Mode& mode = find(args.at("mode").get<std::string>());
    const Kind* kind = mode.kind(args.value("kind", ""));
    if (!kind) throw Refused(mode.label + " has no such kind.");
    json list = json::array();
    for (const Place& p : places_of(mode, *kind))
        list.push_back({{"band", p.band}, {"hz", p.hz}, {"mode", radio_mode(mode, p.hz)}});
    return {{"low_hz", mode.low_hz}, {"high_hz", mode.high_hz}, {"places", list}};
}

std::vector<Place> Digital::places_of(const Mode& mode, const Kind& kind) const {
    if (!mode.places) return {};
    return mode.places(kind.name, region());
}

std::optional<std::string> Digital::notice() const {
    if (deaf_) return "No sound from the radio.";
    if (!open_->kind->turn_s) return {};
    if (!clock_.is_set())
        return "The clock isn't set, so " + open_->mode->label + " can't be read. Settings, System, Clock.";
    const double off = clock_off_.s(clock_.now()).value_or(0);
    if (std::abs(off) < wrong_clock_s) return {};
    return sentence(off > 0 ? "Your clock looks %.1f s fast. Settings, System, Clock."
                            : "Your clock looks %.1f s slow. Settings, System, Clock.",
                    std::abs(off));
}

// Several things change at once, so everybody is told once, a moment later.
void Digital::changed() {
    if (std::exchange(telling_, true)) return;
    loop().post([this, alive = std::weak_ptr(alive_)] {
        if (!alive.lock()) return;
        telling_ = false;
        json now = state();
        if (now != told_) service_.changed("state", told_ = std::move(now));
    });
}

void Digital::tell(const std::string& words, const std::string& kind) {
    display_.change("tell", {{"text", words}, {"kind", kind}});
}
}  // namespace ox::digital
