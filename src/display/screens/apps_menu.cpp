#include <algorithm>

#include "../display.hpp"
#include "../rows.hpp"
#include "../words.hpp"
#include "screens.hpp"
#include "setting_values.hpp"

namespace ox {
std::vector<App> apps{
    {"digital", "Digital modes", "FT8, PSK, SSTV", Icon::app_digital, nullptr, "Digital"},
    {"morse", "Morse", "Learn, read, send", Icon::app_morse, nullptr, "Morse"},
    {"scanner", "Scanner", "Stops on signals", Icon::app_scanner, nullptr, "Scanner"},
    {"antenna", "Antenna check", "Sweep, transmits", Icon::app_antenna, nullptr, "Antenna"},
    {"bands", "Bands", "What's open now", Icon::app_bands, nullptr, "Activity"},
    {"activity", "Activity", "Who's on air now", Icon::app_activity, nullptr, "Activity"},
    {"broadcasts", "Broadcasts", "Stations by name", Icon::app_broadcasts, make_broadcasts, "Stations"},
    {"flights", "Flights", "Aircraft around", Icon::app_flights, nullptr, "Activity"},
    {"weather", "Weather", "Charts, warnings", Icon::app_weather, nullptr, "Activity"},
    {"memories", "Memories", "Saved frequencies", Icon::app_memories, make_memories, "Settings"},
    {"logbook", "Logbook", "Contacts, heard", Icon::app_logbook, make_logbook, "Settings"},
    {"settings", "Settings", "GPS, clock, all", Icon::app_settings, make_settings, "Settings"},
    {"guide", "Field guide", "Learn about radio", Icon::app_guide, nullptr},
    {"explore", "Explore", "What to hear now", Icon::app_explore, nullptr},
    {"cb", "CB channels", "The 27 MHz band", Icon::app_cb, nullptr, "Stations"},
    {"watch", "Watch", "Listens for hours", Icon::app_watch, nullptr},
    {"noise", "Noise finder", "Tracks down buzz", Icon::app_noise, nullptr},
    {"birdies", "Birdies", "False signals", Icon::app_birdies, nullptr},
    {"terminal", "Terminal", "Type commands", Icon::app_terminal, nullptr},
};

static const App* app_named(const std::string& name) {
    const auto it = std::ranges::find(apps, name, &App::name);
    return it == apps.end() ? nullptr : &*it;
}

bool have_app(const std::string& name) {
    const App* app = app_named(name);
    return app && app->make;
}

std::unique_ptr<Screen> make_app(Display& display, const std::string& name, const std::string& at) {
    if (name == "apps") return make_apps_menu(display);
    return have_app(name) ? app_named(name)->make(display, at) : nullptr;
}

std::string service_of_app(const std::string& name) {
    const App* app = app_named(name);
    return app ? app->service : "";
}

namespace {
constexpr int a_page = 12;

class AppsMenu : public Screen {
public:
    explicit AppsMenu(Display& d)
        : Screen(d, {"apps", Around::panels}), ground_(root, {2, 66, 796, 358}, draw_ground) {
        const int count = int(apps.size());
        for (int i = 0; i < count; ++i)
            if (there(i)) pages_ = i / a_page + 1;
        const std::string last = d.services.setting("display.last_app", "");
        for (int i = 0; i < a_page; ++i)
            tiles_.emplace_back(root, Box{7 + 198 * (i % 4), 71 + 118 * (i / 4), 192, 112}, draw_tile);
        for (int i = 0; i < count; ++i)
            if (last == apps[size_t(i)].name && there(i)) choose(i);
        if (chosen_ < 0) step(1);
    }

    void update() override {
        const int first = page_ * a_page;
        for (int i = 0; i < a_page; ++i) {
            const int n = first + i;
            tiles_[size_t(i)].hide(!there(n));
            if (!there(n)) continue;
            const App& app = apps[size_t(n)];
            const bool stopped = display.notices().not_working(app.service);
            tiles_[size_t(i)].show(
                {.name = tr(app.title),
                 .line = stopped ? tr("Not working") : tr(app.line),
                 .icon = app.icon,
                 .is = n == chosen_ ? Is::chosen
                       : stopped    ? Is::blocked
                                    : Is::plain,
                 .news = std::string_view(app.name) == "settings" && display.known.new_version()});
        }
        // The frequency bar is covered, so a new frequency is told.
        const auto& radio = display.known.radio;
        const auto hz = radio.get("hz", 0.);
        if (std::exchange(hz_, hz) != hz && hz_known_)
            display.say(tr("{1} {2}", {dial(hz), mode_words(radio.get("mode", ""))}), MessageLook::Kind::info,
                        2000);
        hz_known_ = radio.known();
    }

    Buttons buttons() override {
        const auto& known = display.known;
        Button bluetooth = on_off("Bluetooth", "bluetooth.on");
        if (known.bluetooth["devices"].is_array())
            for (const json& device : known.bluetooth["devices"])
                if (field(device, "connected", false))
                    bluetooth.value = field(device, "name", bluetooth.value);
        Button mcp(tr("MCP"), display.services.setting("mcp.on", false),
                   [this](const Press&) { switch_mcp(display, true); });
        if (known.mcp.get("connected", false) && known.mcp.get("on", false)) mcp.value = tr("In use");
        return {Button(tr("Apps"), tr("{1} of {2}", {std::to_string(page_ + 1), std::to_string(pages_)}),
                       [this](const Press&) { turn_page(); }),
                wifi(), std::move(bluetooth), std::move(mcp), on_off("RX only", "transmit.rx_only")};
    }

    bool turn(const Turn& turn) override {
        if (turn.knob != Knob::outer) return false;
        for (int i = 0; i < std::abs(turn.clicks); ++i) step(turn.clicks > 0 ? 1 : -1);
        return true;
    }

    std::optional<Button> choice() override {
        if (chosen_ < 0) return Button();
        return Button(tr("Open"), "", [this](const Press&) { display.open_app(apps[size_t(chosen_)].name); });
    }

private:
    static bool there(int n) { return n >= 0 && n < int(apps.size()) && apps[size_t(n)].make; }

    void choose(int n) {
        chosen_ = n;
        page_ = n / a_page;
    }
    void step(int by) {
        // On a page with nothing to choose it begins at the page's edge.
        const int from = chosen_ >= 0 ? chosen_ : by > 0 ? page_ * a_page - 1 : (page_ + 1) * a_page;
        for (int n = from + by; n >= 0 && n < pages_ * a_page; n += by)
            if (there(n)) return choose(n);
    }
    void turn_page() {
        page_ = (page_ + 1) % pages_;
        chosen_ = -1;
        for (int n = page_ * a_page; n < (page_ + 1) * a_page && chosen_ < 0; ++n)
            if (there(n)) chosen_ = n;
    }

    // As in Settings, with what the web page may not change there.
    Button on_off(const char* title, const char* name) {
        const bool on = display.services.setting(name, false);
        return Button(tr(title), on, [this, name, on](const Press& press) {
            if (const Setting* setting = setting_named(name))
                SettingValues(display).set(*setting, !on, press.at_radio);
        });
    }

    Button wifi() {
        Button out = on_off("Wi-Fi", "wifi.on");
        const auto& network = display.known.network;
        const std::string state = network.get("state", "");
        if (state == "joined" || state == "hotspot")
            out.value = network.get("name", out.value);
        else if (state == "joining")
            out.value = tr("Joining");
        else if (network.get("cable", false))
            out.value = tr("Cable");
        else if (state == "not_joined")
            out.value = tr("Not joined");
        return out;
    }

    static void draw_ground(Canvas& canvas, const bool&) {
        canvas.fill(canvas.box, Colour::dialog, theme().panel_corner);
        canvas.frame(canvas.box, Colour::strip_border, 1, theme().panel_corner);
    }

    Drawn<bool> ground_;
    std::vector<Drawn<TileLook>> tiles_;
    int pages_ = 1, page_ = 0;
    int chosen_ = -1;  // counts through all pages; -1 on an empty page
    double hz_ = 0;
    bool hz_known_ = false;
};
}  // namespace

std::unique_ptr<Screen> make_apps_menu(Display& display) {
    return std::make_unique<AppsMenu>(display);
}
}  // namespace ox
