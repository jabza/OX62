#include "setting_rows.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>

#include "../display.hpp"
#include "../moment.hpp"
#include "../words.hpp"
#include "setting_actions.hpp"

namespace ox {
using enum Setting::Kind;
constexpr size_t most_to_step = 6;  // more choices than this are a list of their own

void SettingRows::lay_out(std::vector<Place> places) {
    const Setting* before = chosen();
    places_ = std::move(places);
    rows_.clear();
    for (const Place& place : places_) rows_.emplace_back(parent_, place.box, draw_setting);
    chosen_ = 0;
    turned_ = 0;
    for (size_t i = 0; i < places_.size(); ++i)
        if (places_[i].setting == before) chosen_ = i;
}

void SettingRows::choose(const std::string& name) {
    for (size_t i = 0; i < places_.size(); ++i)
        if (places_[i].setting->name == name) chosen_ = i;
}

const Setting* SettingRows::chosen() const {
    return chosen_ < places_.size() ? places_[chosen_].setting : nullptr;
}

bool SettingRows::opens_something(const Setting& setting) {
    return (!setting.same && !setting.inside.empty()) || setting.has("opens");
}

// The colour itself, as a small patch: the theme's own, or the one that was chosen.
static void add_swatch(SettingLook& look, const Setting& setting, const json& value) {
    static const std::map<std::string, Colour> own{{"trace", Colour::trace},
                                                   {"trace_top", Colour::trace_top},
                                                   {"shade", Colour::shade},
                                                   {"text", Colour::text}};
    const auto it = own.find(setting.text("swatch"));
    if (it == own.end()) return;
    look.control = SettingLook::Control::swatch;
    look.swatch = it->second;
    const std::string text = value.is_string() ? value.get<std::string>() : "";
    if (text.size() == 7 && text[0] == '#')
        look.own_swatch = Rgb(std::strtoul(text.c_str() + 1, nullptr, 16));
}

SettingLook SettingRows::look_of(const Setting& setting, bool chosen) const {
    using Control = SettingLook::Control;
    const Words words = values_.says(setting);
    SettingLook look{.name = tr(setting.label),
                     .value = words.text,
                     .quiet = words.quiet,
                     .news = has_news(setting, display_.known),
                     .is = !values_.why_not(setting).empty() ? Is::blocked
                           : chosen && changing_             ? Is::changing
                           : chosen                          ? Is::chosen
                                                             : Is::plain,
                     .opens = opens_something(setting)};
    const json value = values_.now(setting);
    if (setting.kind == list) look.control = Control::choices;
    if (setting.kind == on_off && value.is_boolean()) {
        look.control = Control::on_off;
        look.on = value;
    }
    if (setting.kind == slider && value.is_number()) {
        look.control = Control::slider;
        const double least = field(setting.entry, "min", 0.), most = field(setting.entry, "max", 100.);
        const auto place = [=](double number) {
            return int(std::lround((number - least) / std::max(most - least, 1e-9) * 1000));
        };
        look.slider = place(value.get<double>());
        if (setting.has("middle")) look.middle = place(0);
    }
    add_swatch(look, setting, value);
    return look;
}

void SettingRows::show() {
    changing_ = turned_ && now_ms() - turned_ < 1000;
    std::map<int, int> room;  // in each column, for the values beside the sliders
    for (const Place& place : places_)
        if (place.setting->kind == slider)
            room[place.box.x] = std::max(room[place.box.x], widest_value(*place.setting));
    for (size_t i = 0; i < rows_.size(); ++i) {
        SettingLook look = look_of(*places_[i].setting, i == chosen_);
        look.room = room[places_[i].box.x];
        rows_[i].show(std::move(look));
    }
}

// ---- changes

void SettingRows::change(const Setting& setting, const json& value, bool at_radio) const {
    if (touched) touched();
    // Root access asks first, but not to turn it off.
    if (setting.kind == on_off && setting.has("ask") && value == json(true)) {
        if (values_.may(setting, value, at_radio))
            ask_about(display_, setting, [&values = values_, &setting](const Press& press) {
                values.set(setting, true, press.at_radio);
            });
        return;
    }
    values_.set(setting, value, at_radio);
}

// By whole steps from the lowest, so that ten times a tenth is one.
static json stepped(const Setting& setting, double value, int steps, std::pair<double, double> ends) {
    const double step = field(setting.entry, "step", 1.), least = field(setting.entry, "min", 0.);
    double next = least + (std::round((value - least) / step) + steps) * step;
    next = std::clamp(next, ends.first, ends.second);
    if (step == std::round(step) && least == std::round(least)) return int64_t(std::llround(next));
    return std::round(next * 1000) / 1000;
}

void SettingRows::step(const Setting& setting, const Turn& turn) {
    const json value = values_.now(setting);
    const bool up = turn.clicks > 0;
    json next;
    if (setting.kind == on_off) {
        next = up;
    } else if (setting.kind == slider && value.is_number()) {
        const auto ends = values_.ends(setting);
        const double steps = (field(setting.entry, "max", 100.) - field(setting.entry, "min", 0.)) /
                             field(setting.entry, "step", 1.);
        next = stepped(setting, value, turn.clicks * (turn.quick && steps > 50 ? 5 : 1), ends);
    } else if (setting.kind == list) {
        const auto choices = values_.choices(setting);
        if (choices.empty()) return;
        int at = up ? -1 : int(choices.size());  // one that isn't there any more: from the first or the last
        for (size_t i = 0; i < choices.size(); ++i)
            if (choices[i].value == value) at = int(i);
        next = choices[size_t(std::clamp(at + turn.clicks, 0, int(choices.size()) - 1))].value;
    } else {
        return;
    }
    turned_ = std::max(now_ms(), 1u);
    if (next != value) change(setting, next, turn.at_radio);
}

bool SettingRows::turn(const Turn& turn) {
    const Setting* setting = chosen();
    if (!setting) return false;
    if (turn.knob == Knob::outer) {
        const int next = std::clamp(int(chosen_) + turn.clicks, 0, int(places_.size()) - 1);
        if (size_t(next) != chosen_) turned_ = 0;
        chosen_ = size_t(next);
        return true;
    }
    if (turn.knob != Knob::inner) return false;
    if (const std::string why = values_.why_not(*setting); !why.empty()) {
        display_.say(why, MessageLook::Kind::warn);
        return true;
    }
    step(*setting, turn);
    return true;
}

Button SettingRows::choice(const std::function<void(const Setting&, const Press&)>& opens) const {
    const Setting* setting = chosen();
    if (!setting) return {};
    const auto open = [setting, opens](const Press& press) { opens(*setting, press); };
    Button out;
    if (setting->kind == action) {
        out = action_button(display_, values_, *setting, open);
    } else if (opens_something(*setting)) {
        out = Button(tr("Open"), "", open);
    } else if (setting->kind == on_off) {
        const json now = values_.now(*setting);
        const bool on = now == json(true);
        if (now.is_boolean())
            out = Button(on ? tr("Turn off") : tr("Turn on"), "",
                         [this, setting, on](const Press& press) { change(*setting, !on, press.at_radio); });
    } else if (setting->kind == list) {
        const auto choices = values_.choices(*setting);
        if (choices.size() > most_to_step) {
            out = Button(tr("Open"), "", open);
        } else if (!choices.empty()) {
            size_t next = 0;
            for (size_t i = 0; i < choices.size(); ++i)
                if (choices[i].value == values_.now(*setting)) next = (i + 1) % choices.size();
            out = Button(tr("Change"), "", [this, setting, value = choices[next].value](const Press& press) {
                change(*setting, value, press.at_radio);
            });
        }
    } else if (setting->kind == text) {
        out = Button(tr("Type"), "", open);
    }
    if (const std::string why = values_.why_not(*setting); !why.empty() && !out.name.empty()) out.cannot(why);
    return out;
}
}  // namespace ox
