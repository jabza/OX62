#include "message.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

#include "../display.hpp"
#include "../moment.hpp"
#include "../rows.hpp"
#include "../words.hpp"
#include "common/morse.hpp"
#include "keyboard.hpp"

namespace ox {
namespace {
// What Sound begins with: the names, and the texts for the button Usual text.
constexpr std::array usual_names{"CQ", "Answer", "Report", "73", "My own"};
constexpr std::array usual{"CQ CQ DE {MY} {MY} K", "{TO} DE {MY} {MY} K", "UR {RST} {RST} {TO} DE {MY} K",
                           "TU 73 {TO} DE {MY} E E", ""};

std::string stands_for() {
    return tr("{1} is you, {2} is them, {3} is the report", {"{MY}", "{TO}", "{RST}"});
}

bool in_morse(const Display& display) {
    const std::string mode = display.known.radio.get("mode", "");
    return mode == "cw" || mode == "cw-r";
}

std::string my_call(const Display& display) {
    const std::string call = display.services.setting("me.call", "");
    return call.empty() ? "" : call + display.services.setting("me.ending", "");
}

std::string swapped(std::string text, const std::string& word, const std::string& by) {
    for (size_t at = 0; !by.empty() && (at = text.find(word, at)) != text.npos; at += by.size())
        text.replace(at, word.size(), by);
    return text;
}

TheirCall their;

// For them to be sure of, or for you when nobody could read it.
void ask_their_call(Display& display, const std::string& help, const std::string& button, int least,
                    std::function<void(const std::string& call, const Press& press)> then = {}) {
    const Whom now = their_call(display);
    ask_text(display, {.title = tr("Callsign"),
                       .help = now.certain || now.call.empty() ? help : tr("Read only once, so check it"),
                       .text = now.call,
                       .least = least,
                       .most = 15,
                       .letters = Letters::callsign,
                       .button = button,
                       .done = [&display, then = std::move(then)](const std::string& call, const Press& by) {
                           their.typed(call, display.known.radio.get("hz", 0.));
                           if (then) then(call, by);
                       }});
}

// 3 to 20 one by one, to 60 by fives, then by thirties to 300.
constexpr int waits = 34;
int wait_at(int place) {
    return place < 18 ? 3 + place : place < 26 ? 25 + 5 * (place - 18) : 90 + 30 * (place - 26);
}
int place_of_wait(int seconds) {
    int place = 0;
    while (place + 1 < waits && wait_at(place + 1) <= seconds) ++place;
    return place;
}

struct WordsLook {
    struct Line {
        std::string left, right;
        int middle = 0;
        Colour colour = Colour::text_dim;
        bool operator==(const Line&) const = default;
    };
    std::vector<Line> lines;
    int level = -1;  // thousandths of the bar for the microphone
    bool operator==(const WordsLook&) const = default;
};
constexpr int bar_middle = 226;

void draw_words(Canvas& c, const WordsLook& look) {
    for (const auto& line : look.lines) {
        const int right =
            c.words(line.right, Role::list, Colour::text_dim, 772, float(line.middle), {Side::right});
        c.words(line.left, Role::list, line.colour, 28, float(line.middle), {Side::left, 724 - right});
    }
    if (look.level < 0) return;
    const Box bar{28, bar_middle - 9, 560, 18};
    c.fill(bar, Colour::track, 5);
    c.fill({bar.x, bar.y, bar.w * std::min(look.level, 1000) / 1000, bar.h}, Colour::fill, 5);
    c.frame(bar, Colour::track_line, 1, 5);
}

class MessagePage : public Screen {
public:
    MessagePage(Display& d, int n, std::optional<bool> side)
        : Screen(d, {"message", Around::panels}),
          n_(n),
          side_(side),
          path_(root, path_box, draw_path),
          text_(root, {12, 112, 776, setting_height}, draw_setting),
          name_(root, {}, draw_setting),
          repeat_(root, {}, draw_setting),
          wait_(root, {}, draw_setting),
          call_(root, {}, draw_setting),
          words_(root, {0, 104, 800, 320}, draw_words) {}

    ~MessagePage() override {
        if (recording() || starts_recording())
            display.services.change("Sound", "message_record_stop", {{"keep", false}});
        if (playing()) display.services.listen("Sound", "play_stop");  // you'd hear it and not the receiver
    }

    void update() override {
        morse_ = side_.value_or(in_morse(display));
        if (!morse_ && row_ == Row::text) row_ = Row::name;
        if (row_ == Row::call && !has_call()) row_ = Row::wait;
        path_.show({tr("MSG"), name(), morse_ ? stands_for() : tr("What you say, up to 60 seconds")});
        const bool talking = recording(), rows = !talking && messages_.known();
        show_rows(rows);
        words_.show(!messages_.known() ? starting() : talking ? microphone() : morse_ ? on_air() : voice());
    }

    Buttons buttons() override {
        const auto back = [this](const Press&) { display.back(); };
        if (recording())
            return {Button(tr("Cancel"), "", [this](const Press&) { stop_recording(false); }), Button(),
                    Button(), Button(),
                    Button(tr("Stop"), "", [this](const Press&) { stop_recording(true); })};
        Buttons out{Button(tr("Back"), "", back)};
        if (morse_) {
            out[3] = Button(tr("Usual text"), "", [this](const Press&) { back_to_usual(); });
            if (text() == usual[size_t(n_ - 1)]) out[3].cannot(tr("It has the usual text."));
        } else {
            out[1] = play_button();
            out[3] = Button(tr("Delete"), "", [this](const Press&) { ask_to_delete(); });
            if (seconds() <= 0)
                for (const size_t i : {1, 3}) out[i].cannot(tr("Nothing is recorded yet."));
            out[4] = Button(tr("Record"), "",
                            [this](const Press&) { change("Sound", "message_record", {{"n", n_}}); });
        }
        if (!display.known.sound.known())
            for (const size_t i : {1, 3, 4})
                if (!out[i].name.empty()) out[i].cannot(tr("Sound is restarting."));
        return out;
    }

    std::optional<Button> choice() override {
        if (recording()) return std::nullopt;
        if (!messages_.known() || row_ == Row::wait) return Button();
        const std::string what = row_ == Row::text   ? tr("Text")
                                 : row_ == Row::name ? tr("Name")
                                 : row_ == Row::call ? tr("Callsign")
                                                     : tr("Repeat");
        return Button(tr("Change"), what, [this](const Press&) { change_row(); });
    }

    bool turn(const Turn& turn) override {
        if (recording()) return true;
        if (turn.knob == Knob::outer) {
            const int first = morse_ ? 0 : 1;
            row_ = Row(std::clamp(int(row_) + turn.clicks, first, int(has_call() ? Row::call : Row::wait)));
        } else if (row_ == Row::wait) {
            const int next = wait_at(std::clamp(place_of_wait(wait_s()) + turn.clicks, 0, waits - 1));
            if (next != wait_s()) wish({{"wait_s", next}});
        } else if (row_ == Row::repeat && turn.clicks % 2) {
            wish({{"repeat", !repeats()}});
        }
        return true;
    }

    // The big knob, the volume and the front buttons do what they always do; the dial isn't locked here.
    bool press(const Press& press) override { return press.key == Key::knob && recording(); }

private:
    enum class Row { text, name, repeat, wait, call };

    // ---- what is known of it

    // What was just changed here counts for a second, while Sound's answers to earlier clicks still come in.
    template <class T>
    T about(const char* what, T otherwise) const {
        if (wished_.contains(what) && now_ms() - wished_at_ < 1000) return wished_.value(what, otherwise);
        return field(messages_.row(n_ - 1), what, otherwise);
    }
    std::string name() const { return about("name", std::string(tr(usual_names[size_t(n_ - 1)]))); }
    std::string text() const { return about("text", std::string()); }
    bool has_call() const { return morse_ && text().find("{TO}") != std::string::npos; }
    bool repeats() const { return about("repeat", false); }
    int wait_s() const { return about("wait_s", 10); }
    double seconds() const { return field(messages_.row(n_ - 1), "seconds", 0.); }

    const json& now() const { return display.known.sound["message"]; }
    bool recording() const { return field(now(), "state", "") == "recording" && field(now(), "n", 0) == n_; }
    // The microphone was asked for and isn't there yet.
    bool starts_recording() const {
        return field(now(), "state", "") == "starting" && field(now(), "n", 0) == n_;
    }
    bool playing() const { return field(display.known.sound["playing"], "message", 0) == n_; }

    void wish(json what) {
        json args = what;
        args["n"] = n_;
        if (now_ms() - wished_at_ >= 1000) wished_ = json::object();
        wished_.update(what);
        wished_at_ = now_ms();
        change("Sound", "message_change", args);
    }

    // ---- what is on it

    void show_rows(bool there) {
        const int second = morse_ ? 168 : 112;
        name_.place({12, second, setting_width, setting_height});
        repeat_.place({12, second + 56, setting_width, setting_height});
        wait_.place({406, second, setting_width, setting_height});
        call_.place({406, second + 56, setting_width, setting_height});
        call_.hide(!there || !has_call());
        text_.hide(!there || !morse_);
        for (auto* row : {&name_, &repeat_, &wait_}) row->hide(!there);
        const auto is = [this](Row row) { return row == row_ ? Is::chosen : Is::plain; };
        text_.show({.name = tr("Text"), .value = text(), .is = is(Row::text)});
        name_.show({.name = tr("Name"), .value = name(), .is = is(Row::name)});
        repeat_.show({.name = tr("Repeat"),
                      .value = repeats() ? tr("On") : tr("Off"),
                      .is = is(Row::repeat),
                      .control = SettingLook::Control::on_off,
                      .on = repeats()});
        wait_.show({.name = tr("Wait between"),
                    .value = tr("{1} s", {std::to_string(wait_s())}),
                    .is = is(Row::wait),
                    .control = SettingLook::Control::slider,
                    .slider = place_of_wait(wait_s()) * 1000 / (waits - 1)});
        const std::string call = their_call(display).words();
        call_.show({.name = tr("Callsign"),
                    .value = call.empty() ? tr("Not read yet") : call,
                    .quiet = call.empty(),
                    .is = is(Row::call)});
    }

    static WordsLook starting() { return {{{tr("Starting Sound..."), "", 226}}}; }

    WordsLook voice() const {
        if (seconds() <= 0) return {{{tr("Nothing is recorded yet."), "", 254}}};
        const std::string long_ = tr("{1} s", {number(std::max(seconds(), 1.))});
        const auto when = field(messages_.row(n_ - 1), "recorded", int64_t(0));
        return {
            {{when ? tr("Recorded {1}, {2}", {date_words(local(when)), long_}) : tr("Recorded, {1}", {long_}),
              "", 254}}};
    }

    WordsLook on_air() const {
        if (text().empty()) return {{{tr("This message is empty."), "", 310}}};
        const std::string out = spelled(display, text());
        // What isn't known yet is as long as a callsign.
        const std::string whole =
            spelled(display, swapped(swapped(text(), "{MY}", my_call(display).empty() ? "N0CALL" : ""),
                                     "{TO}", their_call(display).call.empty() ? "N0CALL" : ""));
        const int wpm = display.services.setting("morse.wpm", 18);
        std::chrono::duration<double> length{0};
        for (const auto& step : morse_steps(whole, wpm, display.services.setting("morse.dash", 3.)))
            length += step.down + step.up;
        const std::string seconds = number(std::round(length.count())), speed = std::to_string(wpm);
        return {{{tr("Goes out as:"),
                  length.count() < 1.5 ? tr("1 second at {1} wpm", {speed})
                                       : tr("{1} seconds at {2} wpm", {seconds, speed}),
                  310},
                 {out, "", 336, Colour::text_value}}};
    }

    WordsLook microphone() const {
        const int left = std::clamp(int(std::lround(field(now(), "left_s", 60.))), 0, 60), gone = 60 - left;
        char time[32];
        snprintf(time, sizeof time, "%d:%02d", gone / 60, gone % 60);
        WordsLook look{{{tr("Talk now, into the hand microphone"), "", 180, Colour::text_value},
                        {"", tr("{1} of {2}", {time, "1:00"}), bar_middle}}};
        // From -60 dB, which is a quiet room, up to as loud as it goes.
        look.level = std::clamp(int((field(now(), "level_db", -100.) + 60) * 1000 / 60), 0, 1000);
        return look;
    }

    // ---- what its buttons do

    Button play_button() {
        if (!playing())
            return Button(tr("Play"), tr("Only to you"),
                          [this](const Press&) { listen("Sound", "play", {{"message", n_}}); });
        const json& heard = display.known.sound["playing"];
        const double left = field(heard, "of_s", 0.) - field(heard, "at_s", 0.);
        return Button(tr("Stop"), left > 0 ? tr("{1} s", {number(std::ceil(left))}) : "",
                      [this](const Press&) { listen("Sound", "play_stop"); });
    }

    void change_row() {
        if (row_ == Row::repeat) return wish({{"repeat", !repeats()}});
        if (row_ == Row::call) return ask_their_call(display, tr("Empty for the next one read"), "", 0);
        const bool its_text = row_ == Row::text;
        ask_text(display, {.title = its_text ? tr("Text of {1}", {name()}) : tr("Name"),
                           .help = its_text ? stands_for() : tr("1 to 12 letters"),
                           .text = its_text ? text() : name(),
                           .most = its_text ? 64 : 12,
                           .letters = its_text ? Letters::morse : Letters::name,
                           .done = [this, its_text](const std::string& typed, const Press&) {
                               wish({{its_text ? "text" : "name", typed}});
                           }});
    }

    void back_to_usual() { wish({{"text", usual[size_t(n_ - 1)]}}); }

    void ask_to_delete() {
        Card card;
        card.look.title = tr("Delete this recording?");
        card.look.lines = {tr("You'll have to say it again.")};
        card.deed = tr("Delete");
        card.then = [this](const Press&) { change("Sound", "message_clear", {{"n", n_}}); };
        display.ask(std::move(card));
    }

    void stop_recording(bool keep) { change("Sound", "message_record_stop", {{"keep", keep}}); }

    const int n_;
    const std::optional<bool> side_;
    Drawn<PathLook> path_;
    Drawn<SettingLook> text_, name_, repeat_, wait_, call_;
    Drawn<WordsLook> words_;
    Look messages_{display.services, "Sound", "messages", [this] { changed(); }};
    Row row_ = Row::text;
    bool morse_ = false;
    json wished_ = json::object();
    uint32_t wished_at_ = 0;
};

// The five, three at the left and two at the right, as in Settings.
class MessagesPage : public Screen {
public:
    explicit MessagesPage(Display& d)
        : Screen(d, {"messages", Around::panels}), morse_(in_morse(d)), path_(root, path_box, draw_path) {
        for (int i = 0; i < count; ++i)
            rows_.emplace_back(root, Box{i < 3 ? 12 : 406, 112 + 56 * (i % 3), setting_width, setting_height},
                               draw_setting);
    }

    void update() override {
        path_.show({.parent = tr("MSG"),
                    .name = morse_ ? tr("Morse") : tr("Voice"),
                    .help = morse_ ? tr("Text, sent as Morse") : tr("Recordings of your voice")});
        for (int i = 0; i < count; ++i) {
            const json& message = messages_.row(i);
            const std::string text = field(message, "text", "");
            const double seconds = field(message, "seconds", 0.);
            const bool empty = morse_ ? text.empty() : !(seconds > 0);
            rows_[size_t(i)].show({.name = name(i),
                                   .value = !messages_.known() ? ""
                                            : empty            ? tr("Empty")
                                            : morse_           ? spelled(display, text)
                                                               : tr("{1} s", {number(std::max(seconds, 1.))}),
                                   .quiet = empty,
                                   .is = i == chosen_ ? Is::chosen : Is::plain,
                                   .opens = true});
        }
    }

    Buttons buttons() override {
        const auto side = [this](const std::string& words, bool morse) {
            Button button(words, "", [this, morse](const Press&) {
                morse_ = morse;
                changed();
            });
            return morse == morse_ ? button.looks(ButtonLook::Is::chosen) : button;
        };
        return {Button(tr("Back"), "", [this](const Press&) { display.back(); }), side(tr("Voice"), false),
                Button(), side(tr("Morse"), true), Button()};
    }

    std::optional<Button> choice() override {
        return Button(tr("Open"), name(chosen_),
                      [this](const Press&) { open_message(display, chosen_ + 1, morse_); });
    }

    bool turn(const Turn& turn) override {
        if (turn.knob == Knob::outer) chosen_ = std::clamp(chosen_ + turn.clicks, 0, count - 1);
        return true;
    }

private:
    static constexpr int count = 5;
    std::string name(int i) const {
        return field(messages_.row(i), "name", std::string(tr(usual_names[size_t(i)])));
    }

    bool morse_;
    int chosen_ = 0;
    Drawn<PathLook> path_;
    std::vector<Drawn<SettingLook>> rows_;
    Look messages_{display.services, "Sound", "messages", [this] { changed(); }};
};
}  // namespace

void open_message(Display& display, int n, std::optional<bool> morse) {
    display.open(std::make_unique<MessagePage>(display, std::clamp(n, 1, 5), morse));
}

void open_messages(Display& display) {
    if (display.front().kind.name != "messages") display.open(std::make_unique<MessagesPage>(display));
}

Whom their_call(const Display& display) {
    const auto& known = display.known;
    return their.follow(
        {.hz = known.radio.get("hz", 0.),
         .from = in_morse(display) && known.reading.known() ? known.reading["from"] : json(),
         .live = in_morse(display) && known.reading.get("live", false),
         .activity = known.here.get("kind", "") == "activity" ? known.here.get("name", "") : "",
         .mine = my_call(display)});
}

void called_anyone(const Display& display) {
    if (in_morse(display)) their.sent("CQ", "", display.known.radio.get("hz", 0.));
}

bool names_them(const json& message) {
    return field(message, "text", "").find("{TO}") != std::string::npos;
}

std::string spelled(const Display& display, std::string text) {
    const auto put = [&text](const char* word, const std::string& known, const char* otherwise) {
        text = swapped(std::move(text), word, known.empty() ? otherwise : known);
    };
    put("{MY}", my_call(display), "MY");
    put("{TO}", their_call(display).call, "TO");
    put("{RST}", "599", "RST");
    put("{NAME}", capitals(display.services.setting("me.name", "")), "NAME");
    return text;
}

void send_message(Display& display, const Press& press, const json& message, const Whom& shown) {
    const int n = field(message, "n", 0);
    const std::string text = field(message, "text", "");
    const bool morse = in_morse(display);
    const auto send = [&display, n, morse, text](const std::string& his, const Press& by) {
        // Another VFO or a band key while the keyboard was open: this would be a recording of your voice.
        if (in_morse(display) != morse)
            return display.say(tr("Not sent. The radio has left Morse."), MessageLook::Kind::warn);
        json args{{"n", n}};
        if (!his.empty()) args["his"] = his;
        display.services.send(by, "Sound", "message_send", args, [&display, morse, text, his](const json&) {
            if (morse) their.sent(text, his, display.known.radio.get("hz", 0.));
        });
    };
    if (!morse || !names_them(message)) return send("", press);
    const bool under_way = field(display.known.sound["message"], "n", 0) == n;  // then this ends it
    if (shown.certain || under_way) return send(shown.call, press);
    if (my_call(display).empty() && text.find("{MY}") != std::string::npos)
        return display.say(tr("Add your callsign first, in Settings, System."), MessageLook::Kind::warn);
    // A repeating CQ would go out over them while you look.
    if (display.known.sound["message"].is_object()) display.services.end("Sound", "message_stop");
    ask_their_call(display, field(message, "name", ""), tr("Send"), 3, send);
}
}  // namespace ox
