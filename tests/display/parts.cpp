// Shows the parts that the finished screens don't use yet, so that a picture is kept of each: "type 1" to
// "type 7" in screen.py, and "type t", "type p" and "type a" for a town, a password and an address, and "type
// l" for a contact from Activity. "type b", "type u" and "type w" are for what comes in by itself. An app
// that needs one can copy it from here.
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <numbers>

#include "contact_form.hpp"
#include "control.hpp"
#include "display.hpp"
#include "door.hpp"
#include "frame.hpp"
#include "graph.hpp"
#include "growing_text.hpp"
#include "list.hpp"
#include "map.hpp"
#include "moment.hpp"
#include "rows.hpp"
#include "screens/keyboard.hpp"
#include "screens/number_pad.hpp"
#include "screens/screens.hpp"
#include "sound_view.hpp"
#include "typing.hpp"
#include "words.hpp"

using namespace ox;

namespace {
template <class T>
struct Shown : Drawn<T> {
    Shown(lv_obj_t* parent, Box box, typename Drawn<T>::Draw draw, T look) : Drawn<T>(parent, box, draw) {
        this->show(std::move(look));
    }
};

struct Sheet : Screen {
    using Screen::Screen;
    void update() override {}
    bool type(char32_t letter) override;  // opens another
};

// Settings: headings, rows with every kind of control, tiles and keys.
struct Rows : Sheet {
    explicit Rows(Display& d) : Sheet(d, {"parts", Around::panels}) {
        path.show({"Display", "Waterfall", "Lines, colours and how it moves"});
        head(0, 0, {Icon::adjustments_horizontal, "Lines"});
        row(0, 0,
            {.name = "Line speed",
             .value = "Normal",
             .is = Is::chosen,
             .control = SettingLook::Control::choices});
        row(0, 1, {.name = "Peaks", .control = SettingLook::Control::on_off, .on = true});
        row(0, 2, {.name = "Names on it", .control = SettingLook::Control::on_off});
        row(0, 3,
            {.name = "Brightness",
             .value = "70%",
             .is = Is::changing,
             .control = SettingLook::Control::slider,
             .slider = 684});
        head(1, 0, {Icon::antenna, "Frequency line"});
        row(1, 0,
            {.name = "Beside the middle",
             .value = "-3 dB",
             .control = SettingLook::Control::slider,
             .slider = 350,
             .middle = 500});
        row(1, 1,
            {.name = "Colour",
             .value = "Green",
             .control = SettingLook::Control::swatch,
             .swatch = Colour::ok});
        row(1, 2, {.name = "Filters", .value = "Changed", .opens = true});
        row(1, 3,
            {.name = "A name that is far too long for its row",
             .value = "Not with this mode",
             .is = Is::blocked});
        const char* names[] = {"Digital modes", "Weather", "1", "Delete"};
        for (int i = 0; i < 4; ++i)
            tiles.emplace_back(root, Box{9 + 197 * i, 372, 191, 52}, draw_tile,
                               TileLook{names[i], i == 1 ? "Charts, warnings" : "", Icon::none,
                                        i == 0   ? Is::chosen
                                        : i == 3 ? Is::blocked
                                                 : Is::plain,
                                        Role::list, i > 1});
    }
    void head(int column, int y, HeadingLook look) {
        heads.emplace_back(root, Box{12 + 394 * column, 110 + y, setting_width, heading_height}, draw_heading,
                           std::move(look));
    }
    void row(int column, int n, SettingLook look) {
        rows.emplace_back(root, Box{12 + 394 * column, 140 + 56 * n, setting_width, setting_height},
                          draw_setting, std::move(look));
    }
    Buttons buttons() override {
        return {Button("Back", "", {}), Button("Search", "", {}),
                Button("Tab", "Open", {}).looks(ButtonLook::Is::chosen),
                Button("Long name here", "And a long value too", {}), Button("Default", "", {}).cannot("No")};
    }
    Drawn<PathLook> path{root, path_box, draw_path};
    std::vector<Shown<HeadingLook>> heads;
    std::vector<Shown<SettingLook>> rows;
    std::vector<Shown<TileLook>> tiles;
};

struct World : Sheet {
    explicit World(Display& d, int zoom_km = 0, std::time_t time = utc_now()) : Sheet(d, {"parts"}) {
        FrameLook look;
        look.title = "Activity";
        look.part = "Heard";
        look.right = "00:14 UTC";
        look.status = "9,560 km, 41 degrees";
        look.count = "2 of 5";
        frame.show(look);
        MapLook at;
        at.time = time;
        at.zoom_km = zoom_km;
        at.you = Position{51.52, -0.12};
        at.marks = {{{40.7, -74.0}},
                    {{35.7, 139.7}, Colour::warn},
                    {{-33.9, 18.4}, Colour::ok, false},
                    {{-36.8, 174.8}, Colour::accent},
                    {{64.1, -21.9}, Colour::err}};
        at.chosen = 1;
        at.chosen_name = "Japan";
        at.path = true;
        map.show(at);
    }
    AppFrame frame{root};
    Map map{root, app_box()};
};

struct Chart : Sheet {
    explicit Chart(Display& d) : Sheet(d, {"parts"}) {
        FrameLook look;
        look.title = "Antenna check";
        look.right = "Lowest 1.2 at 14.180";
        look.status = "14.180 MHz  SWR 1.2";
        look.count = "Two sweeps";
        frame.show(look);
        GraphLook g;
        for (int i = 0; i <= 5; ++i) g.across.push_back({float(i) / 5, mhz(14.0e6 + 7e4 * i, 2)});
        for (int i = 1; i <= 4; ++i) g.up.push_back({float(i - 1) / 3, std::to_string(i), i < 4});
        g.zones = {{0, .2f, Colour::ok}, {.2f, .6f, Colour::warn}, {.6f, 1, Colour::err}};
        GraphLook::Curve now, before;
        for (int i = 0; i < 60; ++i) {
            const float x = float(i - 34) / 34;
            now.heights.push_back(i == 10 ? -1 : .06f + x * x * .8f);
            before.heights.push_back(.2f + x * x * .5f);
        }
        now.colours = {Colour::accent};
        before.colours = {Colour::text_dim};
        before.behind = true;
        g.curves = {before, now};
        g.marker = .58f;
        g.tuned = .3f;
        graph.show(g);
    }
    AppFrame frame{root};
    Drawn<GraphLook> graph{root, graph_box, draw_graph};
};

// Fifty thousand stations, which have to be as quick as seven.
struct Stations : Sheet {
    explicit Stations(Display& d) : Sheet(d, {"parts"}) { list.choose(49'990); }
    void update() override {
        FrameLook look;
        look.title = "Broadcasts";
        look.part = "Global";
        look.right = "00:14 UTC";
        look.headings = {{"Station", 90}, {"MHz", 470, Side::middle}, {"Signal", 717, Side::middle}};
        look.status =
            "On air: 00:00 to 02:00, in English, to Europe and the Middle East, every day but Sunday";
        look.count = tr("{1} of {2}", {std::to_string(list.chosen() + 1), "50000"});
        look.two_lines = true;
        look.second = "Best heard on 9.410 now";
        look.second_right = "Not on air";
        look.status_colour = Colour::ok;
        frame.show(look);
        list.show(50'000, [this](int i) {
            ++asked;
            if (i % 10 == 0) return Row{{"Group " + std::to_string(i / 10)}, true, false};
            const char* flags[] = {"gb", "us", "xx", "jp"};
            return Row{{i % 3 ? "1" : "0", flags[i % 4],
                        i % 4 == 2 ? "Radio with a name that is much too long" : "Radio " + std::to_string(i),
                        mhz(5e6 + 5e3 * i, 3), std::to_string(i % 5)},
                       false,
                       i == 49'992};
        });
    }
    Buttons buttons() override {
        return {Button("Back", "", {}), Button("Show", "Map", {}), Button("Sort", "By time", {})};
    }
    std::optional<Button> choice() override {
        const int hz = 5'000'000 + 5'000 * list.chosen();
        return Button("Listen to", mhz(hz, 3),
                      [this, hz](const Press&) { listen("Radio", "tune", {{"hz", hz}}); });
    }
    bool turn(const Turn& turn) override { return list.turn(turn.clicks); }
    static std::vector<Column> columns() {
        using enum Column::Kind;
        return {{38, mark},
                {64, flag},
                {90, left, 280, Colour::text},
                {470, point, 120, Colour::accent},
                {700, bars}};
    }
    int asked = 0;
    AppFrame frame{root};
    List list{root, columns(), app_box(true)};
};

struct Nothing : Sheet {
    explicit Nothing(Display& d) : Sheet(d, {"parts"}) {
        FrameLook look;
        look.title = "Logbook";
        look.right = "Finding contacts";
        look.progress = 430;
        frame.show(look);
        list.empty("No contacts yet.", "They come here by themselves when you use Digital modes.");
        list.show(0, {});
        text.show({"N0CALL and more words than fit in this one box, so that the end stays in sight", "", true,
                   false});
        hint.show({"", "Name or frequency", true, false});
        wrong.show({"14.35O", "", true, true});
        steps.show({4, 1});
    }
    AppFrame frame{root};
    List list{root, {}, {16, 173, 767, 90}};
    Drawn<TextLook> text{root, {40, 268, 360, text_height}, draw_text_box},
        hint{root, {420, 268, 340, text_height}, draw_text_box},
        wrong{root, {40, 328, 360, text_height}, draw_text_box};
    Drawn<StepsLook> steps{root, {500, 350, 268, 6}, draw_steps};
};

struct Cards : Sheet {
    explicit Cards(Display& d) : Sheet(d, {"parts"}) {
        Card card;
        card.rank = Card::Rank::wait;
        card.look = {
            "Updating to OX62 1.2",
            "",
            {"The radio starts again by itself. Your settings, memories and contacts stay as they are.",
             "Don't switch it off."},
            {},
            400,
            "Writing",
            "40%"};
        card.safe = "Stop";
        card.otherwise = [&d] { d.say("Stopped."); };
        d.ask(card);
    }
};

// The Sound view, on a sound that is made here: a steady tone, one that goes up and down, and noise. As at
// the radio there's next to nothing beside the filter, which is 100 to 2600 Hz here. It needs
// display.sound_view to be on.
struct Hearing : Sheet {
    explicit Hearing(Display& d) : Sheet(d, {"parts"}), view(d.services, d.known, root, [] {}) {}
    void update() override {
        view.show(249);
        if (view.on() && !std::exchange(heard, true)) hear();
    }
    void paint(const Place& place) override { view.paint(place, 0); }
    void hear() {
        std::vector<float> sound(6 * SoundView::rate);
        uint32_t dice = 62;
        const auto chance = [&dice] {  // 0 to 1
            dice = dice * 1664525 + 1013904223;
            return double(dice >> 16) / 65536;
        };
        std::array<std::pair<double, double>, 100> noise;  // many soft tones
        for (size_t i = 0; i < noise.size(); ++i)
            noise[i] = {2 * std::numbers::pi * (100 + 25 * (double(i) + chance())), 7 * chance()};
        double turn = 0;
        for (size_t i = 0; i < sound.size(); ++i) {
            const double now = double(i) / SoundView::rate;
            turn += 2 * std::numbers::pi * (1800 + 500 * std::sin(3 * now)) / SoundView::rate;
            double all =
                .1 * std::sin(2 * std::numbers::pi * 700 * now) + .05 * std::sin(turn) + 3e-5 * chance();
            for (const auto& [speed, phase] : noise) all += .0005 * std::sin(speed * now + phase);
            sound[i] = float(all);
        }
        view.hear(sound);
    }
    SoundView view;
    bool heard = false;
};

// In place of the Morse app until there is one, for what the main screen does with Chat: open it, and hand
// over what was typed on a keyboard.
struct Chat : Sheet {
    explicit Chat(Display& d) : Sheet(d, {"morse"}) {}
    bool type(char32_t letter) override { return typed += char(letter), true; }
    std::string typing() const override { return typed; }
    std::string typed = "Chat ";
};

std::unique_ptr<Screen> make_chat(Display& display, const std::string& at) {
    if (at != "chat") return nullptr;
    return std::make_unique<Chat>(display);
}

// And of Scanner, for Scan in Broadcasts.
std::unique_ptr<Screen> make_scanner(Display& display, const std::string& at) {
    if (at != "aircraft") return nullptr;
    return std::make_unique<Sheet>(display, Screen::Kind{"scanner"});
}

// Rows and lines that come in by themselves, to look at how the others make room. 'a' brings the next one,
// 'l' too while the oldest goes, 'm' one between the others, and 'f' fifty. 'd' takes one from between them
// away, 'o' is another order. 'n' says how often the list has been drawn since the last time it was asked.
struct Coming : Sheet {
    Coming(Display& d, List::Newest at) : Sheet(d, {"parts"}), newest(at), list(root, columns(), box, 7, at) {
        for (int i = 0; i < 12; ++i) add();
        lv_display_add_event_cb(lv_display_get_default(), drawn, LV_EVENT_INVALIDATE_AREA, this);
    }
    ~Coming() override { lv_display_remove_event_cb_with_user_data(lv_display_get_default(), drawn, this); }
    static void drawn(lv_event_t* event) {
        const auto& area = *static_cast<const lv_area_t*>(lv_event_get_param(event));
        if (area.y1 >= box.y && area.y2 < box.y + box.h)
            ++static_cast<Coming*>(lv_event_get_user_data(event))->times;
    }
    static std::string name(int number) { return "N0CALL/" + std::to_string(number); }
    bool at_the_top() const { return newest == List::Newest::top; }
    void add() { numbers.insert(at_the_top() ? numbers.begin() : numbers.end(), last++); }
    int middle() const { return at_the_top() ? 3 : int(numbers.size()) - 3; }

    void update() override {
        list.show(
            int(numbers.size()),
            [this](int i) {
                const int number = numbers[size_t(i)];
                return Row{.cells = {name(number), std::string(size_t(number % 20 + 3), 'E')},
                           .key = name(number)};
            },
            turned_round ? "oldest first" : "");
    }
    std::optional<Button> choice() override {
        if (list.chosen() < 0) return Button(tr("Open"), "", {}).cannot("Choose first.");
        const std::string who = name(numbers[size_t(list.chosen())]);
        return Button(tr("Open"), who, [this, who](const Press&) { display.say(who); });
    }
    bool turn(const Turn& turn) override { return list.turn(turn.clicks), true; }
    bool type(char32_t letter) override {
        if (letter == 'a' || letter == 'l') add();
        if (letter == 'l') numbers.erase(at_the_top() ? numbers.end() - 1 : numbers.begin());
        if (letter == 'm') numbers.insert(numbers.begin() + middle(), last++);
        if (letter == 'd') numbers.erase(numbers.begin() + middle());
        for (int i = 0; letter == 'f' && i < 50; ++i) add();
        if (letter == 'o') turned_round = !turned_round, std::reverse(numbers.begin(), numbers.end());
        if (letter == 'n') display.say(std::to_string(std::exchange(times, 0)));
        return true;
    }
    static std::vector<Column> columns() {
        return {{40, Column::left, 200, Colour::accent}, {260, Column::left, 400, Colour::text}};
    }
    static constexpr Box box = app_box(true);
    const List::Newest newest;
    List list;
    std::vector<int> numbers;
    int last = 1, times = 0;
    bool turned_round = false;
};

// 'a', 'l', 'f' and 'n' as above, 'c' is one letter more, and 'o' another text.
struct Page : Sheet {
    explicit Page(Display& d) : Sheet(d, {"parts"}) {
        for (int i = 0; i < 4; ++i) add();
        text.show(lines);
    }
    void add() {
        const std::string words = "Line " + std::to_string(last++) + " from ";
        lines.push_back({{0, words, Colour::text}, {width_of(words, Role::text), "N0CALL", Colour::accent}});
    }
    bool type(char32_t letter) override {
        if (letter == 'o') lines.clear(), last += 100;
        if (letter == 'c') lines.back().back().text += 'E';
        if (letter == 'l') lines.erase(lines.begin());
        if (letter == 'a' || letter == 'l' || letter == 'o') add();
        for (int i = 0; letter == 'f' && i < 50; ++i) add();
        text.show(lines);
        return true;
    }
    GrowingText text{root, {180, 204, 440, 144}, 24, Role::text};
    std::vector<TextLine> lines;
    int last = 1;
};

bool Sheet::type(char32_t letter) {
    std::unique_ptr<Screen> next;
    switch (letter) {
        case '1':
            next = std::make_unique<Rows>(display);
            break;
        case '2':
            next = std::make_unique<World>(display);
            break;
        // Around you, at eight in the morning: the day begins across Europe.
        case '8':
            next = std::make_unique<World>(display, 2000, 1'798'704'000);
            break;
        case '9':
            next = std::make_unique<World>(display, 8000, 1'798'704'000);
            break;
        case '3':
            next = std::make_unique<Chart>(display);
            break;
        case '4':
            next = std::make_unique<Stations>(display);
            break;
        case '5':
            next = std::make_unique<Nothing>(display);
            break;
        case '6':
            next = std::make_unique<Cards>(display);
            break;
        case '7':
            next = std::make_unique<Hearing>(display);
            break;
        // Rows that come in: at the bottom, at the top, and lines of a text.
        case 'b':
            next = std::make_unique<Coming>(display, List::Newest::bottom);
            break;
        case 'u':
            next = std::make_unique<Coming>(display, List::Newest::top);
            break;
        case 'w':
            next = std::make_unique<Page>(display);
            break;
        // The keyboards for what no app here asks: a town, a password and an address.
        case 't':
            find_town(display);
            return true;
        case 'p':
            ask_text(display,
                     {.title = "Password for Home",
                      .help = "8 to 63 letters",
                      .least = 8,
                      .most = 63,
                      .letters = Letters::text,
                      .secret = true,
                      .button = "Join",
                      .done = [this](const std::string& typed, const Press&) { display.say(typed); }});
            return true;
        case 'a':
            ask_number(display, {.now = "192.168.1.62",
                                 .points = "...",
                                 .most = 15,
                                 .done = [this](const std::string& typed) { display.say(typed); }});
            return true;
        // A contact from Activity's list, which begins with what is known of the station there.
        case 'l':
            open_new_contact(
                display, {{"call", "DL0CALL"}, {"hz", 7'144'000}, {"mode", "lsb"}, {"reference", "DE-0123"}});
            return true;
        default:
            return false;
    }
    display.open(std::move(next));
    return true;
}
}  // namespace

int main() {
    try {
        for (App& app : apps) {
            if (app.name == std::string("morse") && !app.make) app.make = make_chat;
            if (app.name == std::string("scanner") && !app.make) app.make = make_scanner;
        }
        Loop loop;
        Bus bus(loop);
        Display display(loop, bus, Display::Shows::files);
        DisplayDoor door(bus, display);
        Control control(loop, display, std::getenv("OX62_PICTURES"));
        display.open(std::make_unique<Sheet>(display, Screen::Kind{"sheets"}));
        return loop.run();
    } catch (const std::exception& error) {
        std::cerr << error.what() << "\n";
        return 1;
    }
}
