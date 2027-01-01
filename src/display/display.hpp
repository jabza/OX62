#pragma once
// Everything the screen does goes through here: which screens are open, where each press goes, what lies over
// them, and when a picture is made.
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "around.hpp"
#include "cards.hpp"
#include "hand_mic.hpp"
#include "input.hpp"
#include "jobs.hpp"
#include "known.hpp"
#include "left_alone.hpp"
#include "notices.hpp"
#include "pictures.hpp"
#include "screen.hpp"
#include "talk.hpp"
#include "ui.hpp"
#include "volume.hpp"
#include "window.hpp"

namespace ox {
// Something over the screen that has to be answered with the five buttons: 1 is always the safe one.
struct Card {
    // A higher one is in front of a lower one, and there is one of each at most.
    enum class Rank { wait, question, code, battery, count } rank = Rank::question;
    CardLook look;
    std::string safe, deed;  // buttons 1 and 5; no words for button 1 is Cancel, for button 5 nothing
    bool danger = true;      // the deed can't be undone, or sends
    std::function<void(const Press&)> then;  // the deed
    std::string other;                       // another answer, on button 4: "Don't save", "Delete all"
    bool other_danger = false;
    std::function<void(const Press&)> other_then;
    std::function<void()> otherwise;  // the safe one was chosen, or its time was up
    int seconds = 0;                  // how long it stays, with a bar that says so; 0 is until it's answered
    int hold_ms = 0;                  // so long button 5 has to be held down for the deed
    // Button 1 is empty and does nothing: it goes when what it tells of is over. With an otherwise, GEN still
    // takes it away.
    bool no_way_out = false;
};

class Display {
public:
    enum class Shows { radio, computer, files };
    Display(Loop& loop, Bus& bus, Shows where);
    ~Display();
    Display(const Display&) = delete;
    Display& operator=(const Display&) = delete;

    // ---- for screens
    Services services;
    Known known;
    VolumeKnob volume{services, known};

    void open(std::unique_ptr<Screen> screen);
    void back();                           // closes the one in front
    void main_screen(Key row = Key::gen);  // closes everything, and shows that button's row
    // at is a place in it, as in screens.hpp. False when there is no such app yet.
    bool open_app(const std::string& name, const std::string& at = "");

    // It stays for stays_ms, or for as long as it takes to read it. It's about the screen that is open: when
    // another one opens it goes, unless it was said by the same press.
    void say(const std::string& text, MessageLook::Kind kind = MessageLook::Kind::ok, uint32_t stays_ms = 0);
    // The same about the radio itself, whatever is open.
    void say_anywhere(const std::string& text, MessageLook::Kind kind = MessageLook::Kind::ok,
                      uint32_t stays_ms = 0);
    // What was said about the screen goes. It does by itself when another one opens, so this is for one that
    // shows another page of its own.
    void unsay();
    void ask(Card card);
    void answered(Card::Rank rank);  // takes it away without calling anything
    bool asks(Card::Rank rank) const { return cards_[size_t(rank)].has_value(); }

    void changed() { changed_ = true; }  // show it with the next picture
    void repaint() { repaint_ = true; }  // only what the graphics chip draws has changed
    void take_screenshot();

    // ---- for what brings presses
    void press(const Press& press);
    void turn(const Turn& turn);
    void type(char32_t letter, bool at_radio = true);
    Hands& hands() { return hands_; }
    uint32_t untouched_ms() const { return left_alone_.untouched_ms(); }  // since anybody was at the radio
    void touched_now();  // counts from here again, and so does what was said
    // Whether a real keyboard is there: the keys on the screen aren't needed then. The one answer for all.
    bool have_keyboard() const;
    std::optional<bool> pretend_keyboard;  // for tests, and for a computer
    // Whether what is typed comes from the hand microphone.
    bool at_hand_mic() const { return hand_mic_.pressed(); }
    // Learning a Morse key in the USB socket: while there is a function here it gets every press of such a
    // device, by its maker and product ("1a86:e026") and the kernel's number of the key.
    std::function<void(const std::string& device, int code)> usb_key_pressed;
    bool have_usb_key() const;
    bool is_morse_key(const std::string& device, int code) const;
    bool pretend_usb_key = false;

    // ---- for the door and the tests
    const Screen& front() const { return *levels_.back(); }
    std::string app() const;  // the name of what was opened from the main screen, or nothing
    std::function<void()> front_changed, pictures_changed;
    std::vector<uint8_t> picture();  // what is on the screen now
    bool resting() const;            // nothing waits for an answer or for the next picture
    LeftAlone::Shows shows() const { return left_alone_.shows(); }  // the screen, the rain or nothing
    int light() const { return light_; }                            // of its lamps, in percent
    // For the tests, the words of what lies over the screen: "Delete this? | You can't bring it back."
    std::string words_over() const;
    bool says_something() const { return said_.has_value(); }  // a message, that goes away by itself
    const Notices& notices() const { return notices_; }
    Notices& notices() { return notices_; }
    bool sent_by_talk(int64_t id) const { return talk_.was(id); }
    Pictures& pictures() { return pictures_; }

private:
    friend class Screen;
    lv_obj_t* new_level();
    Screen& top() { return *levels_.back(); }
    void leave(size_t how_many);  // so many levels stay

    void tick();
    void hear();
    void send_turns();
    void in_time();  // what changes by itself: the clock, a message, a code
    void catch_up();
    void know_buttons();
    void update();
    void read_morse(bool wanted);
    void show_over();
    void draw();
    void save_picture();

    void touched(bool at_once = false);
    bool only_wakes(bool at_radio);
    bool covered() const { return left_alone_.shows() != LeftAlone::Shows::screen; }
    bool busy();
    LeftAlone::Wishes left_alone_wishes() const;
    bool only_takes_over(Key key, bool stops = false);
    bool is_locked(bool at_radio) const;
    bool locked(bool at_radio);  // and says so
    std::optional<size_t> stop_meant(const Press& press);
    bool stops_message(const Press& press);
    void power_button();
    bool works_while_locked(const Press& press);
    bool just_stopped(size_t which) const;
    void press_button(size_t which, const Press& press);
    void use(const Button& button, const Press& press);
    Card* card();
    std::optional<MessageLook> standing_message() const;

    Loop& loop_;
    Hands hands_;
    std::unique_ptr<Window> window_;
    std::unique_ptr<RadioInput> input_;
    Ui ui_;
    Holding holding_;
    Talk talk_;
    HandMic hand_mic_;
    RingReader spectrum_;
    Pictures pictures_;

    lv_obj_t *below_, *above_;  // the levels, and what lies over them
    Around around_;
    Drawn<KnobLook> volume_line_;
    Drawn<CardLook> card_;
    Drawn<MessageLook> message_;
    Drawn<std::string> curtain_;  // over everything: "Switching off..."

    // One that was closed goes with the next picture, as it may be closing itself from one of its own
    // functions.
    std::vector<std::unique_ptr<Screen>> levels_, gone_;
    Buttons buttons_;
    std::array<std::optional<uint32_t>, 5> stopped_;  // when that button stopped something from being sent
    std::optional<Key> down_, too_soon_;              // too_soon_: it came down right after that
    bool other_buttons_ = false;  // a front button brought them, so what was under Stop is somewhere else
    std::optional<Press> held_;   // button 5 of a card that wants it to be held
    uint32_t held_since_ = 0;

    struct Turned {
        int clicks = 0;
        uint32_t last = 0;
    };
    std::array<Turned, 4> turned_;

    struct Shown {
        Card card;
        uint32_t since;
    };
    std::array<std::optional<Shown>, size_t(Card::Rank::count)> cards_;
    struct Said {
        MessageLook look;
        uint32_t since, at;  // since when it's on the screen, and when it was said
        uint32_t stays;
        bool anywhere;  // it isn't about the screen that was open
        uint32_t event;
    };
    std::optional<Said> said_;

    bool begun_ = false, changed_ = true, repaint_ = true, metered_ = false, painted_ = false, shoot_ = false;
    bool volume_shown_ = false, reads_morse_ = false;
    int light_ = -1;
    uint32_t touched_ = 0;
    std::time_t second_ = 0;
    // Counts presses, turns, letters and ticks: what happens in the same one belongs together.
    uint32_t event_ = 0;

    LeftAlone left_alone_;
    Look power_button_{services, "Radio", "power_button", [this] { power_button(); }};
    std::optional<int> power_presses_;
    RestOfTouch rest_of_touch_;
    LeftAlone::Wishes wishes_;
    Jobs jobs_{*this};
    Notices notices_{*this};  // the last one, as it may have something to say at once
};

// Switches MCP on or off, and says so. Quiet: only when it's of no use yet, for a button that shows its
// value.
void switch_mcp(Display& display, bool quiet = false);

// What a key of the radio itself does, wherever you are.
void radio_key(Display& display, const Press& press);
bool has_hold(Key key);
}  // namespace ox
