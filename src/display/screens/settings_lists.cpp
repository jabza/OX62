#include "settings_lists.hpp"

#include <algorithm>

#include "../display.hpp"
#include "../words.hpp"
#include "keyboard.hpp"
#include "look_words.hpp"
#include "setting_actions.hpp"
#include "settings.hpp"

namespace ox {
using enum Column::Kind;

static PathLook path_to(const Setting& setting) {
    const Setting* around = setting_around(setting);
    return {
        .parent = tr(setting.page), .name = tr(setting.label), .between = around ? tr(around->label) : ""};
}

SettingsList::SettingsList(Display& d, const Setting& setting, std::vector<Column> columns, int rows)
    : Screen(d, {"settings", Around::panels}),
      list_(root, std::move(columns),
            {settings_list_box.x, settings_list_box.y, settings_list_box.w,
             settings_list_box.h - 30 * (10 - rows)},
            rows),
      place_(path_to(setting)),
      path_(root, path_box, draw_path) {
    help("");
}

void draw_under_list(Canvas& c, const std::string& words) {
    const auto lines = lines_of(words, Role::small, c.box.w, 2);
    float middle = float(c.box.y) + float(c.box.h) / 2 - 9 * float(lines.size() - 1);
    for (const std::string& line : lines) {
        c.words(line, Role::small, Colour::text_dim, float(c.box.x), middle, {Side::left, c.box.w});
        middle += 18;
    }
}

void SettingsList::help(const std::string& words) {
    PathLook look = place_;
    look.help = words;
    path_.show(std::move(look));
}

void SettingsList::show(int count, std::function<Row(int)> row, std::function<std::string(int)> name) {
    name_ = std::move(name);
    for (int i = 0; i < count && !chosen_.empty(); ++i)
        if (name_(i) == chosen_) {
            list_.choose(i);
            break;
        }
    list_.show(count, std::move(row));
    if (list_.chosen() >= 0) chosen_ = name_(list_.chosen());
}

bool SettingsList::turn(const Turn& turn) {
    if (turn.knob != Knob::outer) return false;
    list_.turn(turn);
    if (name_ && list_.chosen() >= 0) chosen_ = name_(list_.chosen());
    return true;
}

Buttons SettingsList::buttons() {
    Buttons out;
    out[0] = back_button(display);
    return out;
}

// ---- a list of choices: countries, time zones, keyboards

namespace {
class Choices : public SettingsList {
public:
    Choices(Display& d, Values values, const Setting& setting)
        : SettingsList(d, setting, {{28, left, 600, Colour::text}, {772, right, 120}}),
          values_(std::move(values)),
          setting_(setting) {
        help(tr(setting.help));
        list_.keep_in_the_middle();
        list_.empty(tr("One moment..."), "");
        update();
    }

    void update() override {
        choices_ = values_->choices(setting_);
        const json now = values_->now(setting_);
        if (!found_)
            for (size_t i = 0; i < choices_.size(); ++i)
                if (choices_[i].value == now) list_.choose(int(i)), found_ = true;
        list_.show(int(choices_.size()), [this, now](int i) {
            const auto& choice = choices_[size_t(i)];
            return Row{.cells = {choice.label, choice.value == now ? tr("Chosen") : ""}};
        });
    }

    // The inner ring goes to the next first letter.
    bool turn(const Turn& turn) override {
        found_ = true;
        if (turn.knob != Knob::inner) return SettingsList::turn(turn);
        if (choices_.size() <= 10) return true;
        for (int left = std::abs(turn.clicks); left; --left) next_letter(turn.clicks > 0 ? 1 : -1);
        return true;
    }

    std::optional<Button> choice() override {
        const int row = list_.chosen();
        if (row < 0) return Button();
        return Button(tr("Choose"), "", [this, value = choices_[size_t(row)].value](const Press& press) {
            values_->set(setting_, value, press.at_radio);
            display.back();
        });
    }

private:
    std::string first(int row) const { return capitals(choices_[size_t(row)].label.substr(0, 1)); }

    void next_letter(int way) {
        const int count = int(choices_.size());
        int row = std::max(list_.chosen(), 0);
        const std::string from = first(row);
        while (row + way >= 0 && row + way < count && first(row) == from) row += way;
        // Going back it ends at the first one with that letter.
        while (way < 0 && row > 0 && first(row - 1) == first(row)) --row;
        list_.choose(row);
    }

    const Values values_;
    const Setting& setting_;
    std::vector<SettingValues::Choice> choices_;
    bool found_ = false;
};

// ---- who is allowed in: devices on the web page, and MCP connections

struct Access {
    const char *service, *what, *remove, *empty, *after;
    bool away;
};

class AccessList : public SettingsList {
public:
    AccessList(Display& d, const Setting& setting, const Access& access)
        : SettingsList(d, setting, {{28, left, 330, Colour::text}, {380, left, 160}, {772, right, 200}}),
          access_(access),
          rows_(d.services, access.service, access.what, [this] { changed(); }) {}

    void update() override {
        list_.empty(rows_.known() ? tr(access_.empty) : tr("One moment..."), "");
        list_.show(rows_.rows(), [this](int i) {
            const json& row = rows_.row(i);
            const double used = field(row, "last_used", 0.);
            return Row{.cells = {field(row, "name", ""),
                                 !access_.away              ? ""
                                 : field(row, "home", true) ? tr("At home")
                                                            : tr("Away"),
                                 field(row, "connected", false) ? tr("Connected")
                                 : used > 0                     ? ago(std::time_t(used))
                                                                : tr("Not used yet")}};
        });
        help_with_rows(tr(access_.after));
    }

    std::optional<Button> choice() override {
        const json row = rows_.row(list_.chosen());
        if (row.is_null()) return Button();
        return Button(tr("Remove"), "", [this, row](const Press&) {
            ask_first(display,
                      {.title = tr("Remove \"{1}\"?", {field(row, "name", "")}),
                       .words = tr(access_.after) + ".",
                       .deed = tr("Remove"),
                       .danger = true},
                      [this, id = field(row, "id")](const Press&) {
                          change(access_.service, access_.remove, {{"id", id}});
                      });
        });
    }

private:
    const Access access_;
    Look rows_;
};

// ---- lists to read

struct Facts {
    const char *service, *what, *empty, *help;
    std::vector<Column> columns;
    Row (*row)(const json&);
};

class FactList : public SettingsList {
public:
    FactList(Display& d, const Setting& setting, Facts facts)
        : SettingsList(d, setting, facts.columns),
          facts_(std::move(facts)),
          rows_(d.services, facts_.service, facts_.what, [this] { changed(); }) {}

    void update() override {
        list_.empty(rows_.known() ? tr(facts_.empty) : tr("One moment..."), "");
        list_.show(rows_.rows(), [this](int i) { return facts_.row(rows_.row(i)); });
        help_with_rows(tr(facts_.help));
    }

private:
    const Facts facts_;
    Look rows_;
};

std::string when(const json& row) {
    const double time = field(row, "time", 0.);
    if (time <= 0) return tr("No time");
    const std::time_t here = local(std::time_t(time));
    return date_words(here, false) + " " + clock_words(here);
}

// ---- a card of facts

class FactCard : public Screen {
public:
    FactCard(Display& d, std::function<CardLook()> look)
        : Screen(d, {"card", Around::panels, true}),
          look_(std::move(look)),
          card_(root, own_box(kind.around), draw_card) {}
    void update() override { card_.show(look_()); }
    Buttons buttons() override {
        Buttons out;
        out[0] = back_button(display);
        return out;
    }
    bool turn(const Turn&) override { return true; }

private:
    const std::function<CardLook()> look_;
    Drawn<CardLook> card_;
};
}  // namespace

void show_card(Display& display, std::function<CardLook()> look) {
    display.open(std::make_unique<FactCard>(display, std::move(look)));
}

// ---- which row opens which

void open_choices(Display& display, const Values& values, const Setting& setting) {
    display.open(std::make_unique<Choices>(display, values, setting));
}

void open_web_devices(Display& display, const Values&, const Setting& setting) {
    constexpr Access access{"Web",
                            "devices",
                            "device_remove",
                            "No devices yet. Use Show the code.",
                            "It needs a new code to get back in",
                            true};
    display.open(std::make_unique<AccessList>(display, setting, access));
}

void open_connections(Display& display, const Values&, const Setting& setting) {
    constexpr Access access{"Mcp",
                            "connections",
                            "connection_remove",
                            "No connections yet. Add one on the web page.",
                            "Its key stops working at once",
                            false};
    display.open(std::make_unique<AccessList>(display, setting, access));
}

void open_mcp_history(Display& display, const Values&, const Setting& setting) {
    display.open(std::make_unique<FactList>(
        display, setting,
        Facts{"Mcp",
              "history",
              "It hasn't done anything yet.",
              "The newest first",
              {{28, left, 130},
               {170, left, 150, Colour::text},
               {335, left, 270, Colour::text},
               {772, right, 135}},
              [](const json& row) {
                  return Row{.cells = {when(row), field(row, "connection", ""), field(row, "what", ""),
                                       field(row, "result", "")}};
              }}));
}

void open_faults(Display& display, const Values&, const Setting& setting) {
    display.open(std::make_unique<FactList>(
        display, setting,
        Facts{"System",
              "faults",
              "Nothing has gone wrong.",
              is_built("web.on") ? "Download them from the web page" : "",
              {{28, left, 130}, {170, left, 130, Colour::text}, {310, left, 440}},
              [](const json& row) {
                  return Row{.cells = {when(row), field(row, "part", ""), field(row, "why", "")}};
              }}));
}

void open_find_town(Display& display, const Values&, const Setting&) {
    find_town(display);
}

void show_versions(Display& display, const Values& values, const Setting&) {
    show_card(display, [&display, values] {
        const Look& look = values->look("System", "versions");
        const double built = look.get("built", 0.);
        const std::string spare = field(display.known.updates["spare"], "version", "");
        CardLook card{.title = tr("Versions")};
        card.facts = {{"OX62", look.get("ox62", "")},
                      {tr("Built"), built > 0 ? date_words(std::time_t(built)) : ""},
                      {"Linux", look.get("linux", "")},
                      {tr("Radio firmware"), field(look["radio_firmware"], "version", "")},
                      {tr("Spare copy"), spare.empty() ? tr("None") : "OX62 " + spare}};
        return card;
    });
}

void show_battery(Display& display, const Values&, const Setting&) {
    show_card(display, [&display] {
        const Look& power = display.known.power;
        const double volts = power.get("volts", 0.), outside = power.get("outside_volts", 0.);
        const int percent = power.get("percent", -1);
        const bool plugged_in = power.get("plugged_in", false);
        CardLook card{.title = tr("Battery")};
        card.facts = {
            {tr("Now"), volts <= 0     ? ""
                        : percent >= 0 ? tr("{1} V, {2}%", {number(volts, 1), std::to_string(percent)})
                                       : tr("{1} V", {number(volts, 1)})},
            {tr("Power"), !power.known()                 ? ""
                          : power.get("charging", false) ? tr("Charging")
                          : plugged_in                   ? tr("Plugged in")
                                                         : tr("On battery")}};
        const std::string at = tr("{1} V", {number(outside, 1)});
        if (plugged_in && outside >= 12)
            card.facts.push_back({tr("Plugged in"), at});
        else if (plugged_in && outside > 0)
            card.facts.push_back({tr("Plugged in"), tr("{1}, too low to keep it full", {at}), true});
        else if (power.get("weak_charger", false))
            card.facts.push_back({tr("Plugged in"), tr("Too weak to keep it full"), true});
        return card;
    });
}

void show_card_space(Display& display, const Values& values, const Setting&) {
    show_card(display, [values] {
        const Look& look = values->look("System", "card");
        CardLook card{.title = tr("Card space")};
        const auto add = [&](const char* name, const char* key, bool warn = false) {
            card.facts.push_back(
                {tr(name), look[key].is_number() ? bytes_words(look.get(key, 0.)) : "", warn});
        };
        add("Recordings", "recordings_bytes");
        add("Pictures", "pictures_bytes");
        add("Station lists and maps", "lists_bytes");
        add("Backups", "backups_bytes");
        add("Fault reports", "faults_bytes");
        add("Free", "free_bytes", look.get("low", false));
        return card;
    });
}

// ---- backups

namespace {
class Backups : public SettingsList {
public:
    Backups(Display& d, const Setting& setting)
        : SettingsList(d, setting,
                       {{28, left, 130, Colour::text},
                        {166, left, 40},
                        {216, left, 90},
                        {316, left, 380},
                        {772, right, 65}}),
          backups_(d.services, "System", "backups", [this] { changed(); }) {}

    void update() override {
        const json& files = backups_["files"];
        help(backups_["job"].is_object() ? tr("One moment...") : tr("From the card, or a USB stick"));
        list_.empty(backups_.known() ? tr("No backups here yet.") : tr("One moment..."),
                    backups_.known() ? tr("Press Save now, one page back.") : "");
        list_.show(files.is_array() ? int(files.size()) : 0, [this](int i) {
            const json& file = row(i);
            return Row{.cells = {date(file), field(file, "where", "") == "usb" ? tr("USB") : tr("Card"),
                                 field(file, "version", ""), contents(file),
                                 bytes_words(field(file, "bytes", 0.))}};
        });
    }

    std::optional<Button> choice() override {
        const json file = row(list_.chosen());
        if (file.is_null()) return Button();
        return Button(tr("Bring back"), "", [this, file](const Press&) {
            ask_first(display,
                      {.title = tr("Bring back {1}?", {date(file)}),
                       .words = tr("Your settings and Memories change to the ones in the file. Contacts are "
                                   "added, and none are removed."),
                       .deed = tr("Bring back")},
                      [this, id = field(file, "id")](const Press&) {
                          change("System", "backup_restore", {{"id", id}});
                      });
        });
    }

    Buttons buttons() override {
        Buttons out = SettingsList::buttons();
        const json file = row(list_.chosen());
        if (!file.is_null())
            out[3] = Button(tr("Delete"), "", [this, file](const Press&) {
                ask_first(display,
                          {.title = tr("Delete the backup of {1}?", {date(file)}),
                           .deed = tr("Delete"),
                           .danger = true},
                          [this, id = field(file, "id")](const Press&) {
                              change("System", "backup_delete", {{"id", id}});
                          });
            });
        return out;
    }

private:
    const json& row(int i) const {
        static const json nothing;
        const json& files = backups_["files"];
        return files.is_array() && i >= 0 && i < int(files.size()) ? files[size_t(i)] : nothing;
    }
    static std::string date(const json& file) {
        return date_words(local(std::time_t(field(file, "time", 0.))));
    }
    static std::string contents(const json& file) {
        const json& parts = field(file, "contents");
        std::string out;
        for (const auto& [name, words] : {std::pair("settings", "Settings"),
                                          {"memories", "Memories"},
                                          {"logbook", "Logbook"},
                                          {"passwords", "Passwords"}})
            if (parts.is_array() && std::find(parts.begin(), parts.end(), name) != parts.end())
                out += (out.empty() ? "" : ", ") + tr(words);
        return out;
    }

    Look backups_;
};
}  // namespace

void open_backups(Display& display, const Values&, const Setting& setting) {
    display.open(std::make_unique<Backups>(display, setting));
}
}  // namespace ox
