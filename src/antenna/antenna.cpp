#include "antenna.hpp"

#include <algorithm>
#include <utility>

#include "common/geo.hpp"

namespace ox::antenna {
namespace {
constexpr int of_one_band = 50, of_all_bands = 16;  // readings
constexpr size_t enough = 3;                        // fewer than this say nothing about an antenna

// The words that Radio has for it too, where there are any.
const std::map<std::string, std::string> why_not{
    {"rx_only", "RX only is on, so nothing can be sent."},
    {"not_allowed", "You can't send here. Go to a ham band, or show All bands."},
    {"receive_only", "The radio only receives here. Go to a ham band, or show All bands."},
    {"transverter", "A transverter is on here, and it isn't the antenna."},
    {"no_readings", "The radio chip isn't answering."},
    {"transmitting", "Wait until the radio has finished sending."}};

template <class T>
T field(const json& from, const char* name, T otherwise) {
    try {
        return from.is_object() ? from.value(name, otherwise) : otherwise;
    } catch (const json::exception&) {
        return otherwise;
    }
}

bool is_choice(const std::string& word, std::initializer_list<const char*> of) {
    return std::ranges::any_of(of, [&](const char* one) { return word == one; });
}
}  // namespace

Antenna::Antenna(Bus& bus, const Pace& pace)
    : service_(bus, "Antenna"),
      settings_(bus),
      radio_(bus, "Radio"),
      asker_(service_, [this](const std::string& why) { sweeping_.stop({"other", why}); }),
      sweeping_(
          bus, pace, [this] { changed(); }, [this](const std::vector<Swept>& all) { swept(all); }),
      kept_(bus, [this](const json& all) {
          remember(all);
          settings_.when_ready([this] { service_.start(); });
      }) {
    offer();
    settings_.on("transmit.", [this](const std::string&, const json&) { settings_changed(); });
    settings_.on("transverter.", [this](const std::string&, const json&) { settings_changed(); });
    settings_.on("me.grid", [this](const std::string&, const json&) { settings_changed(); });
    radio_.follow("state", [this](const json& s) { radio_says(s); });
    radio_.follow("chip", [this](const json& c) {
        chip_answers_ = field(c, "answering", false);
        sweeping_.chip_says(chip_answers_);
        changed();
    });
    radio_.on_presence([this](bool there) {
        if (!there) radio_says(nullptr);
    });
}

void Antenna::offer() {
    service_.look("state", [this](const json&, const Caller&) { return state(); });
    service_.look("sweeps", [this](const json&, const Caller&) { return sweeps(); });
    const auto set = [this](const char* action, std::function<void(const json&)> fn) {
        service_.change(action, [this, fn](const json& a, const Caller&) -> json {
            fn(a);
            keep_it();
            changed();
            return nullptr;
        });
    };
    set("show", [this](const json& a) {
        const auto what = a.at("what").get<std::string>();
        if (!is_choice(what, {"one_band", "all_bands"})) throw Refused("There is One band and All bands.");
        if (sweeping_.busy()) throw Refused("Wait until the sweep is over.");
        show_ = what;
    });
    set("width", [this](const json& a) {
        const int hz = a.at("hz").get<int>();
        const auto all = widths(hz_, allowed_);
        if (hz && std::ranges::find(all, hz) == all.end()) throw Refused("That isn't a part of this band.");
        if (sweeping_.busy()) throw Refused("Wait until the sweep is over.");
        width_hz_ = hz;
    });
    set("repeat", [this](const json& a) { sweeping_.repeat(repeat_ = a.at("on").get<bool>()); });
    set("compare", [this](const json& a) {
        const auto with = a.at("with").get<std::string>();
        if (!is_choice(with, {"last", "kept", "off"}))
            throw Refused("It's compared with the last sweep, the kept one or none.");
        compare_ = with;
    });
    service_.change("keep", [this](const json&, const Caller&) { return keep(); });
    service_.send("start", [this](const json& a, const Caller& c) -> json {
        start(a, c);
        return nullptr;
    });
    // For everybody: stopping sends nothing.
    service_.send("stop", [this](const json&, const Caller&) -> json {
        sweeping_.stop({"you", "", 0});
        return nullptr;
    });
}

// ---- What goes on around it

void Antenna::settings_changed() {
    Allowed now;
    const auto here = grid_position(settings_.get("me.grid", std::string()));
    now.region = here ? itu_region(*here) : 1;
    now.anywhere = settings_.get("transmit.allowed", std::string("ham")) == "anywhere";
    for (const char* n : {"1", "2"}) {
        const std::string name = std::string("transverter.") + n + ".";
        if (settings_.get(name + "on", false) && settings_.get(name + "shift_hz", int64_t{0}) > 0)
            now.transverters.push_back(
                {settings_.get(name + "from_hz", int64_t{0}), settings_.get(name + "to_hz", int64_t{0})});
    }
    // Radio ends what is on the air by itself. This is for between two bands, and for where it would go next.
    if (settings_.get("transmit.rx_only", true)) sweeping_.stop({"other", why_not.at("rx_only")});
    if (!(now == std::exchange(allowed_, now)))
        sweeping_.stop({"other", "The settings for sending changed, so the sweep stopped."});
    changed();
}

void Antenna::radio_says(const json& state) {
    radio_state_ = state;
    if (field(field(state, "borrowed", json()), "by", std::string()) != "antenna")
        hz_ = field(state, "hz", hz_);
    asker_.radio_says(state);
    sweeping_.radio_says(state);
    changed();
}

void Antenna::changed() {
    if (!sweeping_.going_on()) asker_.nobody();
    json now = state();
    if (now == told_) return;
    told_ = std::move(now);
    service_.changed("state", told_);
}

// ---- Start

// In the order in which a person can do something about it.
std::string Antenna::cannot_start() const {
    if (sweeping_.going_on()) return "";
    if (settings_.get("transmit.rx_only", true)) return "rx_only";
    if (!radio_state_.is_object()) return "no_readings";
    if (!all_bands()) {
        if (on_transverter(hz_, allowed_)) return "transverter";
        if (hz_ > 55'000'000) return "receive_only";
        if (!around(hz_, 0, allowed_)) return "not_allowed";
    }
    if (!chip_answers_) return "no_readings";
    const bool quiet =
        field(radio_state_, "sending", json()).is_null() && !field(radio_state_, "on_air", false);
    return quiet && !sweeping_.busy() ? "" : "transmitting";
}

Sweeping::Plan Antenna::plan() const {
    Sweeping::Plan plan;
    plan.all_bands = all_bands();
    plan.repeat = repeat_;
    std::vector<Stretch> stretches;
    if (plan.all_bands)
        stretches = antenna::all_bands(allowed_);
    else if (const auto here = around(hz_, width_hz_, allowed_))
        stretches = {*here};
    for (const Stretch& s : stretches) {
        auto at = points(s, plan.all_bands ? of_all_bands : of_one_band, allowed_);
        if (at.size() < enough) continue;
        plan.stretches.push_back(s);
        plan.points.push_back(std::move(at));
    }
    return plan;
}

// The only way to a signal, and only a person's press leads here.
void Antenna::start(const json& args, const Caller& caller) {
    if (sweeping_.busy()) throw Refused(why_not.at("transmitting"));
    if (const auto why = cannot_start(); !why.empty()) throw Refused(why_not.at(why));
    Sweeping::Plan all = plan();
    if (all.stretches.empty()) throw Refused("Nobody may send a test signal here. Tune a little further.");
    asker_.is(args, caller);
    const double watts = std::min(1.0, settings_.get("transmit.max_watts", 1.0));
    sweeping_.start(std::move(all), {asker_.user(), asker_.name(), asker_.on_the_page(), watts});
}

// ---- Sweeps

void Antenna::swept(const std::vector<Swept>& all) {
    for (const Swept& one : all) {
        OfABand& band = bands_[one.stretch.band];
        band.before = std::exchange(band.last, one.sweep);
    }
    keep_it();
    service_.changed("sweeps");
}

json Antenna::keep() {
    if (sweeping_.busy()) throw Refused("Wait until the sweep is over.");
    json names = json::array();
    std::vector<std::string> wanted;
    if (all_bands())
        for (const Stretch& s : antenna::all_bands(allowed_)) wanted.push_back(s.band);
    else if (const auto here = around(hz_, 0, allowed_))
        wanted.push_back(here->band);
    for (const std::string& name : wanted) {
        const auto band = bands_.find(name);
        if (band == bands_.end() || !band->second.last) continue;
        band->second.kept = band->second.last;
        names.push_back(name);
    }
    if (names.empty()) throw Refused("There is no whole sweep to keep yet.");
    keep_it();
    service_.changed("sweeps");
    return {{"bands", names}};
}

// ---- What is remembered

void Antenna::keep_it() {
    json all = json::object();
    for (const auto& [name, band] : bands_) {
        json& b = all[name] = json::object();
        if (band.last) b["last"] = kept_as(*band.last);
        if (band.before) b["before"] = kept_as(*band.before);
        if (band.kept) b["kept"] = kept_as(*band.kept);
    }
    kept_.set({{"show", show_},
               {"width_hz", width_hz_},
               {"repeat", repeat_},
               {"compare", compare_},
               {"bands", all}});
}

// It can come from an older version, or from a backup that somebody has changed.
void Antenna::remember(const json& kept) {
    if (const auto what = field(kept, "show", show_); is_choice(what, {"one_band", "all_bands"}))
        show_ = what;
    if (const auto with = field(kept, "compare", compare_); is_choice(with, {"last", "kept", "off"}))
        compare_ = with;
    width_hz_ = std::clamp(field(kept, "width_hz", 0), 0, 500'000);
    repeat_ = field(kept, "repeat", false);
    const json all = field(kept, "bands", json::object());
    if (!all.is_object()) return;
    for (const auto& [name, band] : all.items()) {
        if (!band.is_object() || bands_.size() >= 20) continue;
        const auto one = [&band = band](const char* which) { return kept_from(band.value(which, json())); };
        bands_[name] = {one("last"), one("before"), one("kept")};
    }
}

// ---- What it says

json Antenna::state() const {
    const std::string cannot = cannot_start();
    json j{{"show", show_},
           {"band", ""},
           {"from_hz", 0},
           {"to_hz", 0},
           {"width_hz", 0},
           {"widths_hz", widths(hz_, allowed_)},
           {"repeat", repeat_},
           {"compare", compare_},
           {"words", {{"good", good_up_to}, {"fair", fair_up_to}}},
           {"sending", sweeping_.busy()},
           {"sending_hz", nullptr},
           {"sending_band", nullptr},
           {"sending_number", nullptr},
           {"sending_of", nullptr},
           {"left_s", nullptr},
           {"now", json::object()},
           {"cannot_start", cannot},
           {"why", cannot.empty() ? "" : why_not.at(cannot)},
           {"stopped_by", sweeping_.ended().by},
           {"stopped_why", sweeping_.ended().why},
           {"stopped_hz", nullptr}};
    if (const auto here = around(hz_, width_hz_, allowed_)) {
        j["band"] = here->band;
        j["from_hz"] = here->from_hz;
        j["to_hz"] = here->to_hz;
        j["width_hz"] = here->width_hz;
    }
    if (sweeping_.ended().hz) j["stopped_hz"] = sweeping_.ended().hz;
    if (!sweeping_.going_on()) return j;
    j["sending_hz"] = sweeping_.hz();
    j["sending_band"] = sweeping_.stretch().band;
    j["sending_number"] = sweeping_.number();
    j["sending_of"] = sweeping_.of();
    j["left_s"] = sweeping_.left_s();
    for (const Swept& s : sweeping_.now())
        j["now"][s.stretch.band] = {{"readings", shown_as(s.sweep)["readings"]}};
    return j;
}

json Antenna::sweeps() const {
    const auto shown = [](const std::optional<Sweep>& s) { return s ? shown_as(*s) : json(); };
    json j = json::object();
    for (const auto& [name, band] : bands_)
        j[name] = {{"last", shown(band.last)}, {"before", shown(band.before)}, {"kept", shown(band.kept)}};
    return j;
}
}  // namespace ox::antenna
