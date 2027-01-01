#include "setting_actions.hpp"

#include <regex.h>

#include <algorithm>
#include <map>

#include "../display.hpp"
#include "../words.hpp"
#include "care.hpp"
#include "keyboard.hpp"
#include "number_pad.hpp"
#include "settings.hpp"
#include "settings_lists.hpp"

namespace ox {
using enum Setting::Kind;

void ask_first(Display& display, const Question& question, std::function<void(const Press&)> then) {
    Card card;
    card.look.title = question.title;
    if (!question.words.empty()) card.look.lines = {question.words};
    card.safe = question.safe;
    card.deed = question.deed;
    card.danger = question.danger;
    card.hold_ms = question.hold_ms;
    card.then = std::move(then);
    display.ask(std::move(card));
}

bool has_news(const Setting& setting, const Known& known) {
    return (setting.name == "system.updates" || setting.name == "system.update_install") &&
           known.new_version();
}

// ---- actions

void ask_about(Display& display, const Setting& setting, std::function<void(const Press&)> then) {
    // "Remove every device? Each one needs a new code." has its title in front.
    const std::string words = tr(setting.text("ask")), hold = setting.text("hold");
    const size_t end = std::min(words.find("? "), words.size() - 1) + 1;
    ask_first(display,
              {.title = words.substr(0, end),
               .words = end < words.size() ? words.substr(end + 1) : "",
               .deed = tr(hold.empty() ? setting.text("button") : hold),
               .danger = field(setting.entry, "deletes", false),
               .hold_ms = hold.empty() ? 0 : 3000},
              std::move(then));
}

static void begin(Display& display, SettingValues& values, const Setting& setting, const Press& press) {
    if (!values.may(setting, json(), press.at_radio)) return;
    const auto act = [&values, &setting](const Press& last) { values.act(setting, last.at_radio); };
    if (!setting.has("ask")) return act(press);
    ask_about(display, setting, act);
}

Button action_button(Display& display, SettingValues& values, const Setting& setting,
                     const std::function<void(const Press&)>& opens) {
    if (auto own = care_button(display, values, setting)) return std::move(*own);
    if (setting.has("opens")) return Button(tr(setting.text("button")), "", opens);
    return Button(tr(setting.text("button")), "", [&display, &values, &setting](const Press& press) {
        begin(display, values, setting, press);
    });
}

// ---- typing

static bool fits(const std::string& text, const std::string& pattern) {
    if (pattern.empty()) return true;
    regex_t shape;
    if (regcomp(&shape, ("^(" + pattern + ")$").c_str(), REG_EXTENDED | REG_NOSUB)) return true;
    const bool ok = !regexec(&shape, text.c_str(), 0, nullptr, 0);
    regfree(&shape);
    return ok;
}

static std::string in_its_case(std::string text, const std::string& which) {
    if (which == "upper") return capitals(std::move(text));
    if (which == "lower")
        for (char& c : text) c = c >= 'A' && c <= 'Z' ? char(c + 32) : c;
    return text;
}

static std::string wrong(const Setting& setting, const std::string& text) {
    return fits(in_its_case(text, setting.text("case")), setting.text("pattern"))
               ? ""
               : tr("{1} isn't right yet.", {tr(setting.label)});
}

static void type_frequency(Display& display, const std::shared_ptr<SettingValues>& values,
                           const Setting& setting, bool at_radio) {
    const double least = field(setting.entry, "min", 0.), most = field(setting.entry, "max", 1e10);
    const double now = values->now(setting).is_number() ? values->now(setting).get<double>() : 0;
    const auto typed = [most](const std::string& text) { return typed_frequency(text, most / 1e6); };
    ask_number(display, {.now = now > 0 ? mhz(now) : "",
                         .unit = "MHz",
                         .check =
                             [=](const std::string& text) {
                                 const auto hz = typed(text);
                                 return hz && (!hz->hz || (double(hz->hz) >= least && double(hz->hz) <= most))
                                            ? ""
                                            : tr("From {1} to {2} MHz.",
                                                 {number(least / 1e6), number(most / 1e6)});
                             },
                         .done =
                             [=, &setting](const std::string& text) {
                                 if (const auto hz = typed(text)) values->set(setting, hz->hz, at_radio);
                             }});
}

static void type_text(Display& display, const std::shared_ptr<SettingValues>& values, const Setting& setting,
                      const std::string& now) {
    static const std::map<std::string, Letters> all{
        {"callsign", Letters::callsign}, {"capitals", Letters::capitals}, {"name", Letters::name}};
    const auto letters = all.find(setting.text("letters"));
    ask_text(display, {.title = tr(setting.label),
                       .help = tr(setting.help),
                       .text = now,
                       .least = field(setting.entry, "min", 0),
                       .most = field(setting.entry, "max", 60),
                       .letters = letters == all.end() ? Letters::text : letters->second,
                       .secret = setting.has("secret"),
                       .check = [&setting](const std::string& text) { return wrong(setting, text); },
                       .done =
                           [values, &setting](const std::string& text, const Press& press) {
                               values->set(setting, in_its_case(text, setting.text("case")), press.at_radio);
                           }});
}

static void type_value(Display& display, const std::shared_ptr<SettingValues>& values, const Setting& setting,
                       const Press& press) {
    const std::string entry = setting.text("entry");
    if (entry == "frequency") return type_frequency(display, values, setting, press.at_radio);
    if (setting.has("secret"))
        return display.services.change(
            "Settings", "secret", {{"name", setting.name}},
            [&display, values, &setting, front = &display.front()](const json& answer) {
                if (&display.front() != front) return;  // you've gone somewhere else since
                type_text(display, values, setting, answer.is_string() ? answer.get<std::string>() : "");
            });
    const json value = values->now(setting);
    const std::string now = value.is_string() ? value.get<std::string>() : "";
    if (entry != "number") return type_text(display, values, setting, now);
    const std::string form = setting.text("form");
    ask_number(display, {.now = now,
                         .unit = form == "0000-00-00" ? tr("year, month, day") : "",
                         .points = setting.text("points"),
                         .form = form,
                         .most = field(setting.entry, "max", 18),
                         .check = [&setting](const std::string& text) { return wrong(setting, text); },
                         .done = [values, &setting, at_radio = press.at_radio](
                                     const std::string& text) { values->set(setting, text, at_radio); }});
}

// ---- what is opened

void open_entry(Display& display, const std::shared_ptr<SettingValues>& values, const Setting& setting,
                const Press& press) {
    if (!setting.same && !setting.inside.empty()) return open_inside(display, values, setting);
    if (setting.kind == list) return open_choices(display, values, setting);
    if (setting.kind == text) return type_value(display, values, setting, press);
    using Open = void (*)(Display&, const std::shared_ptr<SettingValues>&, const Setting&);
    static const std::map<std::string, Open> all{
        {"wifi_networks", open_networks},
        {"wifi_hidden", join_hidden},
        {"hotspot_code", show_hotspot_code},
        {"bluetooth_devices", open_bluetooth_devices},
        {"bluetooth_find", find_bluetooth},
        {"web_devices", open_web_devices},
        {"mcp_connections", open_connections},
        {"mcp_history", open_mcp_history},
        {"find_town", open_find_town},
        {"backup_restore", open_backups},
        {"first_set_up", open_first_set_up},
        {"versions", show_versions},
        {"faults", open_faults},
        {"battery", show_battery},
        {"card", show_card_space},
        {"licences", open_licences},
        {"usb_key_learn", learn_usb_key},
    };
    if (const auto it = all.find(setting.text("opens")); it != all.end())
        it->second(display, values, setting);
}
}  // namespace ox
