#include "setting_values.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

#include "../display.hpp"
#include "../moment.hpp"
#include "../words.hpp"
#include "care.hpp"

namespace ox {
using enum Setting::Kind;

const Look& SettingValues::look(const std::string& service, const std::string& what) {
    // Those that are followed anyway.
    const Known& known = display_.known;
    if (service == "System" && what == "network") return known.network;
    if (service == "System" && what == "bluetooth") return known.bluetooth;
    if (service == "System" && what == "gps") return known.gps;
    if (service == "System" && what == "clock") return known.clock;
    if (service == "System" && what == "updates") return known.updates;
    if (service == "Radio" && what == "power") return known.power;
    auto& one = looks_[{service, what}];
    if (!one)
        one = std::make_unique<Look>(display_.services, service, what,
                                     [&display = display_] { display.changed(); });
    return *one;
}

// ---- values

// What a switch or a text asks of a service is that service's to know.
static std::string held_by_service(const Setting& setting) {
    const std::string as = field(field(setting.entry, "do"), "value_as", "");
    return as.empty() ? as : field(field(setting.entry, "look"), "field", as.c_str());
}

// System only tells the time when the clock is set, and it goes on after that.
static json time_now(const std::string& in) {
    const std::time_t here = local(utc_now());
    if (in == "clock") return clock_words(here);
    std::tm t{};
    gmtime_r(&here, &t);
    char text[32];
    std::strftime(text, sizeof text, "%Y-%m-%d", &t);
    return text;
}

json SettingValues::now(const Setting& setting) {
    if (const std::string in = held_by_service(setting); !in.empty()) {
        const json& from = field(setting.entry, "look");
        const Look& found = look(field(from, "service", ""), field(from, "what", ""));
        const bool goes_on = &found == &display_.known.clock && found.known();
        return goes_on ? time_now(in) : field(*found, in.c_str());
    }
    return display_.services.setting(setting.name, field(setting.entry, "start"));
}

bool SettingValues::as_new(const Setting& setting) {
    return now(setting) == field(setting.entry, "start");
}

bool SettingValues::has_default(const Setting& setting) {
    return !setting.same && setting.has("start") && !setting.has("do") && !setting.has("secret");
}

bool SettingValues::shown(const Setting& setting) const {
    if (setting.has("hidden_until") || !care_shown(setting, display_.known)) return false;
    if (setting.name == "radio.wr12" && !display_.known.wr12.get("shown", false)) return false;
    const json& modes = field(setting.entry, "modes");
    const std::string mode = display_.known.radio.get("mode", "");
    return !modes.is_array() || mode.empty() || std::find(modes.begin(), modes.end(), mode) != modes.end();
}

bool SettingValues::is(const json& need) {
    const Setting* other = setting_named(field(need, "name", ""));
    if (!other) return true;
    const json value = now(*other), &wanted = field(need, "is");
    return wanted.is_array() ? std::find(wanted.begin(), wanted.end(), value) != wanted.end()
                             : value == wanted;
}

std::string SettingValues::why_not(const Setting& setting) {
    const json& needs = field(setting.entry, "needs");
    if (!needs.is_object()) return care_why_not(setting, display_.known);
    const json& any = field(needs, "any");
    const bool met = any.is_array()
                         ? std::any_of(any.begin(), any.end(), [this](const json& one) { return is(one); })
                         : is(needs);
    return met ? "" : tr(field(needs, "else", ""));
}

std::vector<SettingValues::Choice> SettingValues::choices(const Setting& setting) {
    std::vector<Choice> out;
    const auto add = [&](const json& from, bool fixed) {
        if (!from.is_array()) return;
        for (const json& one : from) {
            const json& value = field(one, "value");
            const std::string label = field(one, "label", "");
            const bool there = std::any_of(out.begin(), out.end(),
                                           [&](const Choice& choice) { return choice.value == value; });
            if (!value.is_null() && !label.empty() && !there)
                out.push_back({value, fixed ? tr(label) : label});
        }
    };
    add(field(setting.entry, "choices"), true);
    if (const json& more = field(setting.entry, "more"); more.is_object()) {
        const Look& found = look(field(more, "service", ""), field(more, "what", ""));
        add((*found).is_array() ? *found : found["adapters"], false);
    }
    return out;
}

static const Setting* held_below(const std::vector<Setting>& in, const std::string& name) {
    for (const Setting& one : in) {
        if (one.text("below") == name) return &one;
        if (const Setting* inside = held_below(one.inside, name)) return inside;
    }
    return nullptr;
}

std::pair<double, double> SettingValues::ends(const Setting& setting) {
    const double step = field(setting.entry, "step", 1.);
    double least = field(setting.entry, "min", 0.), most = field(setting.entry, "max", 100.);
    const auto number_of = [this](const Setting& other, double otherwise) {
        const json value = now(other);
        return value.is_number() ? value.get<double>() : otherwise;
    };
    if (const Setting* above = setting_named(setting.text("below")))
        most = std::min(most, number_of(*above, most) - step);
    if (const Setting* under = held_below(all_settings(), setting.name))
        least = std::max(least, number_of(*under, least) + step);
    return {least, std::max(least, most)};
}

// ---- words

static int digits_of(double step) {
    int digits = 0;
    for (; digits < 3 && std::abs(step - std::round(step)) > 1e-6; ++digits) step *= 10;
    return digits;
}

static std::optional<std::string> special_words(const Setting& setting, const std::string& value) {
    const json& words = field(setting.entry, "words");
    if (!words.is_object() || !words.contains(value)) return std::nullopt;
    return tr(field(words, value.c_str(), ""));
}

static std::string number_words(const Setting& setting, double value) {
    const double step = field(setting.entry, "step", 1.);
    if (const auto words = special_words(setting, number(value, digits_of(step)))) return *words;
    const std::string how = setting.text("show_as");
    if (how == "MHz") return mhz(value) + " MHz";
    std::string unit = setting.text("unit"), out;
    if (how == "s") {
        out = number(value / 1000, digits_of(step / 1000));
        unit = "s";
    } else {
        out = number(value, digits_of(step));
    }
    if (setting.has("middle")) {
        if (value > 0) out = "+" + out;
        if (unit == "dB") unit = "";  // both ways from the middle can only be louder and quieter
    }
    return out + (unit.empty() ? "" : unit == "%" ? unit : " " + tr(unit));
}

int widest_value(const Setting& setting) {
    int widest = 0;
    for (const char* end : {"min", "max"})
        widest = std::max(widest, width_of(number_words(setting, field(setting.entry, end, 0.)), Role::text));
    if (const json& words = field(setting.entry, "words"); words.is_object())
        for (const json& one : words)
            if (one.is_string()) widest = std::max(widest, width_of(tr(one.get<std::string>()), Role::text));
    return widest;
}

std::string SettingValues::words_of(const Setting& setting) {
    if (setting.has("secret")) {
        const Look& set = look("Settings", "secrets");
        return field(*set, setting.name.c_str(), false) ? "········" : tr("None");
    }
    const json value = now(setting);
    if (value.is_null()) return "";
    if (setting.kind == list) {
        for (const Choice& choice : choices(setting))
            if (choice.value == value) return choice.label;
    }
    if (value.is_boolean()) return value.get<bool>() ? tr("On") : tr("Off");
    if (value.is_number()) return number_words(setting, value.get<double>());
    const std::string text = value.is_string() ? value.get<std::string>() : "";
    return special_words(setting, text).value_or(text);
}

static bool is_off(const json& value) {
    return value.is_null() || value == json(false) || value == json("off") || value == json("none") ||
           value == json("") || (value.is_number() && value.get<double>() == 0);
}

// The word decides, not the value: 1 can be Off, as in Zoom in on Morse, and nothing at all Automatic.
static Words quiet_if_off(const std::string& words) {
    return {words, words == tr("Off") || words == tr("None") || words == tr("Not set")};
}

// "Digital {transmit.digital_max_watts}". In a sentence a number has no more digits than it needs: "5 W".
Words SettingValues::filled(const std::string& pattern) {
    std::string out;
    size_t at = 0;
    for (size_t open; (open = pattern.find('{', at)) != pattern.npos;) {
        const size_t close = pattern.find('}', open);
        if (close == pattern.npos) break;
        out += pattern.substr(at, open - at);
        std::string name = pattern.substr(open + 1, close - open - 1);
        at = close + 1;
        const bool only_whether = !name.empty() && name.back() == '?';
        if (only_whether) name.pop_back();
        const Setting* setting = setting_named(name);
        if (!setting) continue;
        const json value = now(*setting);
        if (only_whether) {
            out += is_off(value) ? tr("off") : tr("on");
            continue;
        }
        std::string words = words_of(*setting);
        if (const json& fixed = field(setting->entry, "choices"); fixed.is_array())
            for (const json& one : fixed)
                if (field(one, "value") == value) words = tr(field(one, "short", words.c_str()));
        if (value.is_number())
            if (const size_t zero = words.find(".0");
                zero != words.npos && (zero + 2 == words.size() || words[zero + 2] == ' '))
                words.erase(zero, 2);
        out += words;
    }
    out += pattern.substr(at);
    return quiet_if_off(out);
}

Words SettingValues::asked(const Setting& setting) {
    const json& from = field(setting.entry, "look");
    if (from.contains("field")) return {};
    const Look& found = look(field(from, "service", ""), field(from, "what", ""));
    return look_words(setting.name, *found, display_.services);
}

// "Rain, 5 min": the first thing that happens when nobody touches the radio.
static const json* soonest(const json& list, const std::function<double(const json&)>& minutes) {
    const json* first = nullptr;
    double least = 0;
    for (const json& one : list) {
        const double after = minutes(one);
        if (after <= 0 || (first && after >= least)) continue;
        first = &one;
        least = after;
    }
    return first;
}

Words SettingValues::says(const Setting& setting) {
    if (setting.same) return setting.kind == on_off ? Words{} : Words{words_of(setting)};
    const json& entry = setting.entry;
    const bool asks = setting.has("look") && held_by_service(setting).empty();
    if (setting.has("shows")) return filled(tr(setting.text("shows")));
    if (const json& list = field(entry, "soonest"); list.is_array()) {
        const json* first = soonest(list, [this](const json& one) {
            const Setting* when = setting_named(field(one, "when", ""));
            if (when && is_off(now(*when))) return 0.;
            const Setting* after = setting_named(field(one, "after", ""));
            const json value = after ? now(*after) : json();
            return value.is_number() ? value.get<double>() : 0.;
        });
        return first ? filled(tr(field(*first, "shows", ""))) : Words{tr("Off"), true};
    }
    if (const json& words = field(entry, "changed"); words.is_array() && words.size() == 2) {
        const json& only = field(entry, "changed_by");
        const bool changed =
            std::any_of(setting.inside.begin(), setting.inside.end(), [&](const Setting& one) {
                if (!has_default(one) || !shown(one)) return false;
                if (only.is_array() && std::find(only.begin(), only.end(), one.name) == only.end())
                    return false;
                return !as_new(one);
            });
        return {tr(words[changed ? 1 : 0].get<std::string>())};
    }
    if (const json& words = field(entry, "counts"); words.is_array() && words.size() == 2) {
        size_t of = 0, on = 0;
        for (const Setting& one : setting.inside)
            if (one.kind == on_off && shown(one)) ++of, on += is_off(now(one)) ? 0 : 1;
        if (on == of || !on) return {tr(words[on ? 0 : 1].get<std::string>()), !on};
        return {tr("{1} of {2}", {std::to_string(on), std::to_string(of)})};
    }
    switch (setting.kind) {
        case on_off:
            if (now(setting).is_null()) return not_known();
            if (const json& from = field(entry, "look"); from.contains("words"))
                return {tr(field(*look(field(from, "service", ""), field(from, "what", "")),
                                 field(from, "words", "").c_str(), ""))};
            return asks && !is_off(now(setting)) ? asked(setting) : Words{};
        case slider:
            return {words_of(setting)};
        case list:
        case text:
            if (setting.has("needs") && asks && !why_not(setting).empty()) return asked(setting);
            return quiet_if_off(words_of(setting));
        default:
            return asks ? asked(setting) : Words{};
    }
}

// ---- changes

bool SettingValues::may(const Setting& setting, const json& value, bool at_radio) {
    const json only = setting.entry.value("at_radio", json(false));
    if (at_radio || only == json(false) || (only == json("off") && value != json(false))) return true;
    display_.say(tr("Change this at the radio."), MessageLook::Kind::warn);
    return false;
}

void SettingValues::set(const Setting& setting, const json& value, bool at_radio) {
    if (!may(setting, value, at_radio)) return;
    // As long as Radio doesn't know, there's nothing to switch, only something to answer.
    if (setting.name == "radio.wr12" && display_.known.wr12["question"].is_string())
        return display_.notices().ask_about_wr12();
    if (setting.has("secret"))
        return display_.services.change("Settings", "set_secret", {{"name", setting.name}, {"value", value}});
    const json& how = field(setting.entry, "do");
    if (!how.is_object()) return display_.services.set(setting.name, value);
    act(setting, at_radio, {{field(how, "value_as", "value"), value}});
}

void SettingValues::act(const Setting& setting, bool at_radio, const json& more) {
    if (!may(setting, json(), at_radio)) return;
    const json& how = field(setting.entry, "do");
    json args = field(how, "arguments");
    if (!args.is_object()) args = json::object();
    args.update(more);
    // Nothing in Settings sends, so there's no third door here.
    const std::string service = field(how, "service", ""), action = field(how, "action", "");
    if (field(how, "door", "") == "listen") return display_.services.listen(service, action, args);
    display_.services.change(service, action, args);
}
}  // namespace ox
