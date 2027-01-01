#include "settings.hpp"

#include <algorithm>
#include <array>
#include <map>

#include "../display.hpp"
#include "../words.hpp"
#include "screens.hpp"
#include "setting_actions.hpp"
#include "setting_rows.hpp"

namespace ox {
constexpr int left_column = 12, right_column = 406, row_step = setting_height + 6;
constexpr size_t a_column = 5;

Button back_button(Display& display) {
    Button back(tr("Back"), "", [&display](const Press&) { display.back(); });
    back.icon = Icon::back;
    return back;
}

namespace {
struct Page {
    const char* name;
    Icon icon;
};
constexpr std::array<Page, 5> pages{{{"Radio", Icon::page_radio},
                                     {"Transmit", Icon::page_transmit},
                                     {"Display", Icon::page_display},
                                     {"Connect", Icon::page_connect},
                                     {"System", Icon::page_system}}};

Icon icon_of(const std::string& group) {
    static const std::map<std::string, Icon> all{{"Tuning", Icon::adjustments_horizontal},
                                                 {"Plugged in", Icon::plug_connected},
                                                 {"Receiving", Icon::ear},
                                                 {"Sound", Icon::volume},
                                                 {"Limits", Icon::shield},
                                                 {"Frequency", Icon::arrows_horizontal},
                                                 {"Voice", Icon::microphone},
                                                 {"Morse", Icon::key},
                                                 {"Lights", Icon::bulb},
                                                 {"Look", Icon::palette},
                                                 {"Signals", Icon::chart_histogram},
                                                 {"Networks", Icon::wifi},
                                                 {"Devices", Icon::devices},
                                                 {"Ways in", Icon::login},
                                                 {"Sharing", Icon::world},
                                                 {"General", Icon::settings},
                                                 {"You", Icon::user},
                                                 {"Power", Icon::plug_connected},
                                                 {"System", Icon::cpu}};
    const auto it = all.find(group);
    return it == all.end() ? Icon::settings : it->second;
}

struct Group {
    std::string name;
    std::vector<const Setting*> rows;
};

std::vector<Group> groups_of(const std::string& page, const SettingValues& values) {
    std::vector<Group> out;
    for (const Setting& one : all_settings()) {
        if (one.page != page || !values.shown(one)) continue;
        if (out.empty() || out.back().name != one.group) out.push_back({one.group, {}});
        out.back().rows.push_back(&one);
    }
    return out;
}

// Which groups fill so much room exactly, the first ones if they can: one bit for each.
unsigned fills(const std::vector<Group>& groups, size_t from, size_t room) {
    if (!room) return 0;
    for (size_t i = from; i < std::min<size_t>(groups.size(), 32); ++i) {
        const size_t rows = groups[i].rows.size();
        if (rows > room) continue;
        const unsigned rest = fills(groups, i + 1, room - rows);
        if (rows == room || rest) return 1u << i | rest;
    }
    return 0;
}

// Those on the left: the first group, and what fills the column up with it. When nothing does, as many as
// there's room for, in their order.
unsigned left_groups(const std::vector<Group>& groups) {
    if (groups.empty()) return 0;
    size_t rows = groups[0].rows.size();
    unsigned left = 1 | fills(groups, 1, a_column - rows);
    if (left != 1) return left;
    for (size_t i = 1; i < groups.size() && (rows += groups[i].rows.size()) <= a_column; ++i) left |= 1u << i;
    return left;
}

class SettingsPage : public Screen {
public:
    explicit SettingsPage(Display& d, const std::string& page)
        : Screen(d, {"settings", Around::panels}),
          values_(std::make_shared<SettingValues>(d)),
          rows_(d, *values_, root) {
        const std::string last = page.empty() ? d.services.setting("display.settings_page", "Radio") : page;
        for (size_t i = 0; i < pages.size(); ++i)
            if (last == pages[i].name) page_ = i;
        lay_out();
    }

    void update() override {
        // Plugged in or pulled out while you look.
        if (display.known.wr12.get("shown", false) != with_wr12_) lay_out();
        rows_.show();
    }
    bool moves() const override { return rows_.moves(); }
    bool turn(const Turn& turn) override { return rows_.turn(turn); }

    Buttons buttons() override {
        Buttons out;
        for (size_t i = 0; i < pages.size(); ++i) {
            out[i] = Button(tr(pages[i].name), "", [this, i](const Press&) { turn_to(i); });
            out[i].icon = pages[i].icon;
            if (i == page_) out[i].looks(ButtonLook::Is::chosen);
            for (const Setting& one : all_settings())
                if (one.page == pages[i].name && has_news(one, display.known)) out[i].news = true;
        }
        return out;
    }

    // All five buttons are taken here, so it's only on the double knob.
    std::optional<Button> choice() override {
        return rows_.choice([this](const Setting& setting, const Press& press) {
            open_entry(display, values_, setting, press);
        });
    }

private:
    void turn_to(size_t page) {
        page_ = page;
        display.unsay();
        display.services.set("display.settings_page", pages[page].name);
        lay_out();
        if (!all_settings().empty()) rows_.choose(first_);
    }

    void lay_out() {
        with_wr12_ = display.known.wr12.get("shown", false);
        const std::vector<Group> groups = groups_of(pages[page_].name, *values_);
        const unsigned left = left_groups(groups);
        headings_.clear();
        std::vector<SettingRows::Place> places;
        for (const bool right : {false, true}) {
            const int x = right ? right_column : left_column;
            int y = 68;
            for (size_t i = 0; i < groups.size(); ++i) {
                if (bool(left >> i & 1) == right) continue;
                headings_.emplace_back(root, Box{x, y, setting_width, heading_height}, draw_heading);
                headings_.back().show({icon_of(groups[i].name), tr(groups[i].name)});
                y += heading_height + 6;
                for (const Setting* one : groups[i].rows) {
                    places.push_back({one, {x, y, setting_width, setting_height}});
                    y += row_step;
                }
            }
        }
        first_ = places.empty() ? "" : places[0].setting->name;
        rows_.lay_out(std::move(places));
    }

    const std::shared_ptr<SettingValues> values_;
    std::vector<Drawn<HeadingLook>> headings_;
    SettingRows rows_;
    size_t page_ = 0;
    bool with_wr12_ = false;  // its row is there
    std::string first_;
};

// What's inside an entry. Rows fill the left column first, and it takes the larger half.
class SettingsInside : public Screen {
public:
    SettingsInside(Display& d, std::shared_ptr<SettingValues> values, const Setting& setting)
        : Screen(d, {"settings", Around::panels}),
          values_(std::move(values)),
          setting_(setting),
          path_(root, path_box, draw_path),
          rows_(d, *values_, root) {
        for (const Setting& one : setting.inside)
            if (!one.tab.empty() && std::find(tabs_.begin(), tabs_.end(), one.tab) == tabs_.end())
                tabs_.push_back(one.tab);
        rows_.touched = [this] { undo_ = nullptr; };
    }

    void update() override {
        lay_out();
        rows_.show();
        const Setting* chosen = rows_.chosen();
        path_.show({.parent = tr(setting_.page),
                    .name = tr(setting_.label),
                    .help = chosen ? tr(chosen->help) : ""});
    }
    bool shows(const Setting& setting) const { return &setting == &setting_; }
    void covered() override { undo_ = nullptr; }
    bool moves() const override { return rows_.moves(); }
    bool turn(const Turn& turn) override { return rows_.turn(turn); }

    Buttons buttons() override {
        Buttons out;
        out[0] = back_button(display);
        // Two tabs stand either side of the middle button, three take it.
        for (size_t i = 0; i < std::min<size_t>(tabs_.size(), 3); ++i) {
            const size_t place = tabs_.size() == 2 ? 1 + 2 * i : 1 + i;
            out[place] = Button(tr(tabs_[i]), "", [this, i](const Press&) {
                tab_ = i;
                undo_ = nullptr;
            });
            if (i == tab_) out[place].looks(ButtonLook::Is::chosen);
        }
        if (field(setting_.entry, "no_default", false)) return out;
        out[4] = undo_.is_null()
                     ? Button(tr("Default"), "", [this](const Press& press) { all_as_new(press.at_radio); })
                     : Button(tr("Undo"), "", [this](const Press& press) { undo(press.at_radio); });
        return out;
    }

    std::optional<Button> choice() override {
        return rows_.choice([this](const Setting& setting, const Press& press) {
            open_entry(display, values_, setting, press);
        });
    }

private:
    std::vector<const Setting*> on_this_tab() const {
        std::vector<const Setting*> out;
        for (const Setting& one : setting_.inside)
            if ((tabs_.empty() || one.tab == tabs_[tab_]) && values_->shown(one)) out.push_back(&one);
        return out;
    }

    // Again when the mode changes: Filters shows those of the mode you're in.
    void lay_out() {
        std::vector<const Setting*> now = on_this_tab();
        if (now == shown_) return;
        shown_ = std::move(now);
        const int half = int(shown_.size() + 1) / 2;
        std::vector<SettingRows::Place> places;
        for (int i = 0; i < int(shown_.size()); ++i)
            places.push_back({shown_[size_t(i)],
                              {i < half ? left_column : right_column, 112 + row_step * (i % half),
                               setting_width, setting_height}});
        rows_.lay_out(std::move(places));
    }

    void all_as_new(bool at_radio) {
        json before = json::object(), start = json::object();
        for (const Setting* one : on_this_tab()) {
            if (!SettingValues::has_default(*one) || values_->as_new(*one)) continue;
            const json first = field(one->entry, "start");
            if (!values_->may(*one, first, at_radio)) return;
            before[one->name] = values_->now(*one);
            start[one->name] = first;
        }
        if (start.empty()) return display.say(tr("Nothing was changed here."), MessageLook::Kind::info);
        display.services.set(start);
        undo_ = std::move(before);
    }

    void undo(bool at_radio) {
        const json before = std::exchange(undo_, nullptr);
        for (const Setting* one : on_this_tab())
            if (before.contains(one->name) && !values_->may(*one, before[one->name], at_radio)) return;
        display.services.set(before);
    }

    const std::shared_ptr<SettingValues> values_;
    const Setting& setting_;
    std::vector<std::string> tabs_;
    size_t tab_ = 0;
    std::vector<const Setting*> shown_;
    Drawn<PathLook> path_;
    SettingRows rows_;
    json undo_;  // what the values were before Default
};
}  // namespace

void open_inside(Display& display, const std::shared_ptr<SettingValues>& values, const Setting& setting) {
    display.open(std::make_unique<SettingsInside>(display, values, setting));
}

void open_setting(Display& display, const std::string& name) {
    const Setting* setting = setting_named(name);
    if (!setting || setting->inside.empty() || !is_built(name)) return;
    const auto* front = dynamic_cast<const SettingsInside*>(&display.front());
    if (!front || !front->shows(*setting))
        open_inside(display, std::make_shared<SettingValues>(display), *setting);
}

std::unique_ptr<Screen> make_settings(Display& display, const std::string& at) {
    const Setting* setting = setting_named(at);
    if (setting && !setting->inside.empty() && is_built(at))
        return std::make_unique<SettingsInside>(display, std::make_shared<SettingValues>(display), *setting);
    return std::make_unique<SettingsPage>(display, at);
}
}  // namespace ox
