// The first time the radio is switched on: Wi-Fi, callsign and grid square, one thing on each step. Every
// step saves as you leave it.
#include <algorithm>
#include <memory>
#include <optional>

#include "../display.hpp"
#include "../letters.hpp"
#include "../rows.hpp"
#include "../town_entry.hpp"
#include "../typing.hpp"
#include "../words.hpp"
#include "networks.hpp"
#include "screens.hpp"
#include "settings_file.hpp"
#include "settings_lists.hpp"

namespace ox {
using enum Colour;

namespace {
// A cable without internet doesn't save you from joining Wi-Fi.
bool by_cable(const Look& network) {
    return network.get("cable_state", "") == "connected";
}

// ---- what it draws

struct TitleLook {
    std::string title, help;
    bool operator==(const TitleLook&) const = default;
};
void draw_title(Canvas& c, const TitleLook& look) {
    c.words(look.title, Role::title, text_value, 32, 37, {Side::left, 440});
    c.words(look.help, Role::list, text_dim, 32, 74.5f, {Side::left, 736});
}

struct ButtonTileLook {
    std::string name, line;
    Is is = Is::plain;
    bool operator==(const ButtonTileLook&) const = default;
};
void draw_button_tile(Canvas& c, const ButtonTileLook& look) {
    ground(c, c.box, look.is, theme().row_corner);
    const float y = float(c.box.y);
    c.icon(Icon::router_big, on(look.is, accent), 70, y + 39);
    c.words(look.name, Role::text, on(look.is, text), 104, y + 26, {Side::left, 640});
    c.words(look.line, Role::small, on(look.is, text_soft), 104, y + 53, {Side::left, 640});
}

struct NetworkLook {
    std::string name, words;
    int bars = 0;
    bool locked = false;
    Is is = Is::plain;
    bool operator==(const NetworkLook&) const = default;
};
void draw_network(Canvas& c, const NetworkLook& look) {
    ground(c, c.box, look.is, theme().row_corner);
    const int middle = c.box.y + c.box.h / 2, right = c.box.x + c.box.w - 24;
    c.icon(Icon::wifi_big, on(look.is, accent), 70, float(middle));
    c.words(look.name, Role::text, on(look.is, text), 104, float(middle), {Side::left, 220});
    draw_bars(c, 334, middle + 9, look.bars, look.is == Is::chosen);
    if (look.locked)
        c.icon(Icon::lock, on(look.is, text_mute), float(right), float(middle), Side::right);
    else
        c.words(tr("open"), Role::small, on(look.is, text_mute), float(right), float(middle), {Side::right});
    c.words(look.words, Role::small, on(look.is, text_dim), float(right - 54), float(middle),
            {Side::right, 230});
}

void draw_note(Canvas& c, const std::string& words) {
    c.words(words, Role::list, text_dim, 400, float(c.box.y + c.box.h / 2), {Side::middle, c.box.w});
}

struct ReadyLook {
    struct Line {
        std::string name, value;
        bool warn = false, missing = false;
        bool operator==(const Line&) const = default;
    };
    std::vector<std::string> help;  // four or five
    std::vector<Line> lines;
    bool operator==(const ReadyLook&) const = default;
};
void draw_ready(Canvas& c, const ReadyLook& look) {
    // In the middle, however many lines there are.
    const int step = look.lines.size() > 4 ? 33 : 35, high = 251 + step * int(look.lines.size() - 1),
              top = (c.box.h - high) / 2;
    c.icon(Icon::ready, accent, 400, float(top + 31));
    c.words(tr("Ready"), Role::title, text_value, 400, float(top + 90), {Side::middle});
    float middle = float(top + 127);
    for (const std::string& line : look.help) {
        c.words(line, Role::list, text_dim, 400, middle, {Side::middle, 780});
        middle += look.help.size() > 4 ? 23 : 25;
    }
    int y = top + 244;
    for (const auto& line : look.lines) {
        if (&line != &look.lines.front()) c.fill({140, y - step / 2 - 2, 520, 1}, dialog_border);
        const int taken = c.words(line.name, Role::list, text_dim, 140, float(y), {Side::left, 180});
        c.words(line.value, Role::list,
                line.warn      ? warn
                : line.missing ? text_mute
                               : text_value,
                660, float(y), {Side::right, 520 - taken - 16});
        y += step;
    }
}

// ---- the four steps

constexpr int rows_shown = 3;
constexpr TextEntry::Shape call_shape{104, 168, 46, 52};

class FirstSetUp : public Screen {
public:
    explicit FirstSetUp(Display& d)
        : Screen(d, {"first_set_up", Around::nothing}),
          title_(root, {0, 0, 800, 100}, draw_title),
          steps_(root, steps_box, draw_steps),
          button_tile_(root, {32, 104, 736, 78}, draw_button_tile),
          note_(root, {32, 191, 736, 186}, draw_note),
          under_(root, {32, 384, 736, 38}, draw_under_list),
          ready_(root, {0, 0, 800, 427}, draw_ready),
          networks_(d.services, "System", "wifi_networks", [this] { changed(); }) {
        for (int i = 0; i < rows_shown; ++i)
            tiles_.emplace_back(root, Box{32, 191 + 65 * i, 736, 56}, draw_network);
        go_to(wifi);
    }

    void update() override {
        const bool on_wifi = step_ == wifi;
        title_.hide(step_ == ready);
        steps_.hide(step_ == ready);
        steps_.show({ready, step_});
        ready_.hide(step_ != ready);
        button_tile_.hide(!on_wifi);
        note_.hide(!on_wifi);
        under_.hide(!on_wifi);
        if (on_wifi) return show_wifi();
        for (auto& tile : tiles_) tile.hide(true);
        if (step_ == ready) return show_ready();
        if (step_ == call) {
            title_.show(
                {tr("Your callsign"), tr("For your messages and Logbook. No callsign? Just skip it.")});
            return call_->show();
        }
        // A receiver in the USB socket knows better than anybody.
        const auto& gps = display.known.gps;
        const std::string here = gps.get("state", "") == "found" ? gps.get("grid", "") : "";
        if (town_->text().empty() && !here.empty() && !by_gps_) {
            town_->put(here);
            by_gps_ = true;
        }
        title_.show({tr("Your grid square"), by_gps_ && town_->text() == here
                                                 ? tr("From your GPS.")
                                                 : tr("Type it, or type your town to find it.")});
        town_->show();
    }

    bool moves() const override { return (call_ && call_->moves()) || (town_ && town_->moves()); }
    int message_foot() const override { return call_ || town_ ? call_shape.field - 4 : 410; }
    bool keeps_awake() const override { return true; }
    std::string typing() const override {
        return step_ == call ? tr("Your callsign") : step_ == grid ? tr("Your grid square") : "";
    }

    Buttons buttons() override {
        Buttons out;
        if (step_ != wifi) out[0] = Button(tr("Back"), "", [this](const Press&) { go_to(step_ - 1); });
        if (step_ != ready) out[3] = Button(tr("Skip"), "", [this](const Press&) { go_to(step_ + 1); });
        out[4] = Button(step_ == ready ? tr("Start") : tr("Next"), "", [this](const Press&) { next(); });
        if (const std::string why = why_not(); !why.empty()) out[4].cannot(why);
        return out;
    }

    std::optional<Button> choice() override {
        if (step_ != wifi) return std::nullopt;
        if (chosen_ == nothing_chosen)  // a cable is in, so this step is done
            return Button();
        if (display.known.network.get("state", "") == "off")  // when this isn't the first time
            return Button(tr("Turn on"), "", [this](const Press&) { display.services.set("wifi.on", true); });
        if (chosen_ == router_button)
            return Button(tr("Start"), "", [this](const Press&) { change("System", "wifi_button"); });
        const json row = network(chosen_);
        if (row.is_null() || field(row, "joined", false)) return Button();
        if (is_joining(*display.known.network, field(row, "name", "")))
            return Button(tr("Stop"), "", [this](const Press&) { change("System", "wifi_stop"); });
        return Button(tr("Join"), "", [this, row](const Press&) { join(display, row); });
    }

    bool press(const Press& press) override {
        switch (press.key) {
            case Key::volume:
            case Key::up:
            case Key::down:
                break;
            case Key::enter:
                if (const std::string why = why_not(); !why.empty())
                    display.say(why, MessageLook::Kind::warn);
                else
                    next();
                return true;
            case Key::escape:
                if (step_ != wifi) go_to(step_ - 1);
                return true;
            case Key::knob:
                if (step_ == wifi && chosen_ == nothing_chosen && why_not().empty()) return next(), true;
                [[fallthrough]];
            case Key::erase:
            case Key::left:
            case Key::right:
                if (step_ == call) return call_->press(press);
                if (step_ == grid) return town_->press(press, [this](const TownEntry::Found&) { next(); });
                return press.key != Key::knob;
            default:
                display.say(
                    step_ == ready ? tr("Press Start first.") : tr("Finish this first, or press Skip."),
                    MessageLook::Kind::warn);
                return true;
        }
        if (step_ == call) return call_->press(press);
        if (step_ == grid) return town_->press(press, [this](const TownEntry::Found&) { next(); });
        return false;
    }
    bool has_hold(Key key) const override {
        return step_ == call ? call_->wants_hold(key) : step_ == grid && town_->wants_hold(key);
    }

    bool turn(const Turn& turn) override {
        if (step_ == call) {
            if (!call_->turn(turn)) call_->choose(turn.clicks < 0);
        } else if (step_ == grid) {
            town_->turn(turn);
        } else if (step_ == wifi && turn.knob == Knob::outer) {
            chosen_ = std::clamp(chosen_ + turn.clicks, int(router_button), count() - 1);
            name_ = field(network(chosen_), "name", "");
        }
        return true;
    }
    bool type(char32_t letter) override {
        if (step_ == call) call_->type(letter);
        if (step_ == grid) town_->type(letter);
        return true;
    }

private:
    enum Step { wifi, call, grid, ready };
    enum Chosen { nothing_chosen = -2, router_button = -1 };  // or the number of a network

    // ---- going from one to the next

    void go_to(int step) {
        // What was typed is there again when you come back.
        if (call_) typed_call_ = call_->text();
        if (town_) typed_town_ = town_->text();
        call_.reset();
        town_.reset();
        step_ = step;
        display.unsay();
        if (step == call) {
            const Setting* setting = setting_named("me.call");
            call_ = std::make_unique<TextEntry>(
                display, root, call_shape,
                TextEntry::Rules{Letters::callsign, setting ? field(setting->entry, "max", 11) : 11, false,
                                 tr("Next"), tr("Back")});
            call_->put(typed_call_.value_or(display.services.setting("me.call", "")));
        }
        if (step == grid) {
            town_ = std::make_unique<TownEntry>(display, root, TownEntry::first_set_up, tr("Next"),
                                                tr("Back"), [this] { changed(); });
            town_->put(typed_town_.value_or(display.services.setting("me.grid", "")));
        }
        changed();
    }

    void next() {
        if (step_ == call) display.services.set("me.call", call_->text());
        if (step_ == grid)
            if (const auto found = town_->found()) display.services.set("me.grid", found->grid);
        if (step_ == ready) {
            display.services.set("system.setup_done", true);
            return display.main_screen();
        }
        go_to(step_ + 1);
    }

    std::string why_not() const {
        const Look& network = display.known.network;
        // The last page always has a way out.
        if (step_ != ready && !display.notices().running(step_ == wifi ? "System" : "Settings"))
            return tr("One moment...");
        switch (step_) {
            case wifi:
                if (!network.known()) return tr("One moment...");
                if (by_cable(network) || network.get("state", "") == "joined") return "";
                return tr("Join a network, or press Skip.");
            case call: {
                const std::string text = call_->text();
                const auto has = [&text](char first, char last) {
                    return std::any_of(text.begin(), text.end(),
                                       [=](char c) { return c >= first && c <= last; });
                };
                const bool ends_well = !text.empty() && text.back() != '/' && text.front() != '/';
                return text.size() >= 3 && has('A', 'Z') && has('0', '9') && ends_well
                           ? ""
                           : tr("That doesn't look like a callsign. You can press Skip.");
            }
            case grid:
                return town_->found() ? "" : tr("Type a grid square or a town, or press Skip.");
            default:
                return "";
        }
    }

    // ---- the networks

    const json& network(int i) const { return networks_.row(i < count() ? i : -1); }
    int count() const { return in_range_; }

    void show_wifi() {
        search_.again(display);
        const Look& now = display.known.network;
        const bool cable = by_cable(now);
        title_.show({tr("Wi-Fi"), cable ? tr("You're connected by cable, so you don't need Wi-Fi.")
                                  : have_app("activity") ? tr("For updates, Activity and Weather.")
                                                         : tr("For updates and the right time.")});
        if (!began_ && now.known()) {
            began_ = true;
            if (cable) chosen_ = nothing_chosen;
        }
        // Those that are only remembered, and are nowhere near, come last.
        in_range_ = 0;
        while (in_range_ < networks_.rows() && (field(networks_.row(in_range_), "bars", 0) > 0 ||
                                                field(networks_.row(in_range_), "joined", false)))
            ++in_range_;
        if (chosen_ >= 0) {
            chosen_ = std::min(chosen_, count() - 1);  // and the button when there are none any more
            for (int i = 0; i < count(); ++i)
                if (field(network(i), "name", "") == name_) chosen_ = i;
            name_ = field(network(chosen_), "name", "");
        }
        first_ = std::clamp(first_, std::max(chosen_ - rows_shown + 1, 0), std::max(chosen_, 0));
        first_ = std::clamp(first_, 0, std::max(count() - rows_shown, 0));

        button_tile_.show({tr("Press the WPS button on your router"), tr("No password needed"),
                           chosen_ == router_button ? Is::chosen : Is::plain});
        for (int i = 0; i < rows_shown; ++i) {
            const int at = first_ + i;
            const json& row = network(at);
            tiles_[size_t(i)].hide(row.is_null());
            if (row.is_null()) continue;
            tiles_[size_t(i)].show({field(row, "name", ""), network_words(*now, row),
                                    std::clamp(field(row, "bars", 0), 0, 4), field(row, "locked", false),
                                    at == chosen_ ? Is::chosen : Is::plain});
        }
        under_.show(about_networks(now));
        note_.show(count()                             ? ""
                   : !now.known()                      ? tr("One moment...")
                   : now.get("state", "") == "missing" ? tr("This radio's Wi-Fi isn't working.")
                   : now.get("state", "") == "off"     ? tr("Wi-Fi is off.")
                   : networks_.known()                 ? tr("No networks found yet. You can press Skip.")
                                                       : tr("Looking for networks..."));
    }

    // ---- the last page

    void show_ready() {
        const auto& services = display.services;
        const Look &network = display.known.network, &clock = display.known.clock;
        const std::string missing = tr("Not set. You'll find it in Settings.");
        const auto line = [&](const char* name, const std::string& value) {
            return ReadyLook::Line{tr(name), value.empty() ? missing : value, false, value.empty()};
        };
        ReadyLook look;
        look.help = {tr("Turn the big knob to tune."), tr("Press APP for everything else."),
                     tr("Turn the double knob to choose, press it to open."),
                     tr("GEN always brings you back to the main screen.")};
        if (have_app("guide")) look.help.push_back(tr("New to radio? Open Field guide."));
        look.lines = {line("Wi-Fi", by_cable(network)                      ? tr("By cable")
                                    : network.get("state", "") == "joined" ? network.get("name", "")
                                                                           : ""),
                      line("Callsign", services.setting("me.call", "")),
                      line("Grid square", services.setting("me.grid", ""))};
        // Some phones can't find a radio by its name.
        const std::string number =
            network.get("cable", false) ? network.get("cable_address", "") : network.get("address", "");
        if (is_built("web.on"))
            look.lines.push_back(
                line("In a browser", number.empty() ? display.known.address()
                                                    : tr("{1} or {2}", {display.known.address(), number})));
        if (clock.known() && clock.get("set_by", "").empty())
            look.lines.push_back({tr("Clock"), tr("Not set yet"), true, false});
        ready_.show(std::move(look));
    }

    int step_ = wifi;
    Drawn<TitleLook> title_;
    Drawn<StepsLook> steps_;
    Drawn<ButtonTileLook> button_tile_;
    std::vector<Drawn<NetworkLook>> tiles_;
    Drawn<std::string> note_, under_;
    Drawn<ReadyLook> ready_;

    Look networks_;
    NetworkSearch search_;
    int chosen_ = router_button, first_ = 0, in_range_ = 0;
    std::string name_;  // of the chosen network
    bool began_ = false;

    std::unique_ptr<TextEntry> call_;
    std::unique_ptr<TownEntry> town_;
    std::optional<std::string> typed_call_, typed_town_;
    bool by_gps_ = false;
};
}  // namespace

std::unique_ptr<Screen> make_first_set_up(Display& display) {
    return std::make_unique<FirstSetUp>(display);
}

void open_first_set_up(Display& display, const Values&, const Setting&) {
    display.open(make_first_set_up(display));
}
}  // namespace ox
