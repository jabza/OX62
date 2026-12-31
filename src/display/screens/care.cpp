#include "care.hpp"

#include "../display.hpp"
#include "../words.hpp"
#include "look_words.hpp"
#include "setting_actions.hpp"

namespace ox {
// Holding VOL while switching on starts the other version, but only once.
bool care_shown(const Setting& setting, const Known& known) {
    if (setting.name != "system.update_stay") return true;
    const std::string next = known.updates.get("next_start", "");
    return !next.empty() && next != known.updates.get("ox62", "") && known.updates.get("restart", "").empty();
}

std::string care_why_not(const Setting& setting, const Known& known) {
    if (setting.name == "system.update_back" && known.updates.known() && !known.updates["spare"].is_object())
        return tr("There's no older version on the card.");
    return "";
}

static Button ask_button(Display& display, SettingValues& values, const Setting& setting,
                         const Question& question, std::function<void(const Press&)> deed) {
    return Button(question.deed, "", [&display, &values, &setting, question, deed](const Press& press) {
        if (values.may(setting, json(), press.at_radio)) ask_first(display, question, deed);
    });
}

static Button update_button(Display& display, SettingValues& values, const Setting& setting) {
    const Look& updates = display.known.updates;
    const json &job = updates["job"], &ready = updates["ready"];
    const auto system = [&display](const char* action) {
        return [&display, action](const Press&) { display.services.change("System", action); };
    };
    if (field(job, "what", "") == "ox62")
        return ask_button(display, values, setting,
                          {.title = tr("Stop the update?"),
                           .words = tr("Nothing has changed yet."),
                           .deed = tr("Stop"),
                           .safe = tr("Go on")},
                          system("update_stop"));
    if (!updates.get("restart", "").empty())
        return ask_button(display, values, setting,
                          {.title = tr("Restart now?"),
                           .words = tr("It takes about a minute."),
                           .deed = tr("Restart"),
                           .safe = tr("Later")},
                          system("restart"));
    if (ready.is_object()) {
        const std::string what = field(ready, "what", ""), size = bytes_words(field(ready, "bytes", 0.));
        return Button(tr("Install"), "",
                      [&display, act = system("update_install"), what, size,
                       version = field(ready, "version", "")](const Press&) {
                          Card card;
                          card.look.title = tr("Install OX62 {1}?", {version});
                          if (!what.empty()) card.look.lines.push_back(what);
                          card.look.lines.push_back(tr("{1}. You can go on using the radio.", {size}));
                          card.look.lines.push_back(tr(
                              "Trouble with it? Hold VOL while switching on, and the old version starts."));
                          card.deed = tr("Install");
                          card.danger = false;
                          card.then = act;
                          display.ask(std::move(card));
                      });
    }
    return Button(tr("Check"), "", system("update_check"));
}

static Button back_a_version(Display& display, SettingValues& values, const Setting& setting) {
    const json& spare = display.known.updates["spare"];
    const std::string version = field(spare, "version", "");
    const double from = field(spare, "settings_from", 0.);
    const std::string words =
        from > 0 ? tr("Your settings and Memories go back to how they were on {1}. Your Logbook and "
                      "recordings stay.",
                      {date_words(local(std::time_t(from)), false)})
                 : tr("Your settings and Memories go back with it. Your Logbook and recordings stay.");
    return ask_button(display, values, setting,
                      {.title = tr("Go back to OX62 {1}?", {version}),
                       .words = words,
                       .deed = tr("Go back"),
                       .danger = true},
                      [&values, &setting](const Press& press) { values.act(setting, press.at_radio); });
}

// First Xiegu's file is fetched, while the radio goes on. Then it's written, and that ends with switching
// off.
static Button firmware_button(Display& display, SettingValues& values, const Setting& setting) {
    const json& firmware = values.look("System", "versions")["radio_firmware"];
    const json& job = field(firmware, "job");
    const std::string now = field(firmware, "version", ""), right = field(firmware, "right", "");
    if (field(job, "step", "") == "download")
        return Button(tr("Stop"), "",
                      [&display](const Press&) { display.services.change("System", "update_stop"); });
    if (job.is_object()) return {};
    if (field(firmware, "ready", false) || field(firmware, "unfinished", false))
        return ask_button(
            display, values, setting,
            {.title = tr("Write radio firmware {1}?", {right}),
             .words = tr("You won't hear anything until it's done. Keep the radio plugged in. The "
                         "new firmware stays in the radio, also without the card. An older Xiegu "
                         "system may then show no spectrum."),
             .deed = tr("Write"),
             .danger = true,
             .safe = tr("Later")},
            [&values, &setting](const Press& press) {
                values.act(setting, press.at_radio, {{"write", true}});
            });
    const auto fetch = [&values, &setting](const Press& press) { values.act(setting, press.at_radio); };
    if (now == right || right.empty()) return Button(tr("Check"), "", fetch);
    return ask_button(display, values, setting,
                      {.title = tr("Install radio firmware {1}?", {right}),
                       .words = tr("It comes from Xiegu's website, 371 MB. You can't use the radio for about "
                                   "5 minutes. Keep it plugged in."),
                       .deed = tr("Install")},
                      fetch);
}

std::optional<Button> care_button(Display& display, SettingValues& values, const Setting& setting) {
    if (setting.name == "system.update_install") return update_button(display, values, setting);
    if (setting.name == "system.update_back") return back_a_version(display, values, setting);
    if (setting.name == "system.firmware") return firmware_button(display, values, setting);
    return std::nullopt;
}
}  // namespace ox
