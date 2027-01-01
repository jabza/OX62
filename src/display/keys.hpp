#pragma once
// What a person does with their hands, whatever they do it with.
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>

namespace ox {
// clang-format off
enum class Key {
    none,
    gen, app, key, msg, dfn, dfl,                            // the six front buttons
    f1, f2, f3, f4, f5,                                      // the five under the screen
    band_down, band_up,
    am, cw, ssb, ab, atu, fst,                               // on top
    volume, knob,                                            // the volume knob and the double knob, pressed
    mic_f1, mic_f2, mic_f3, mic_up, mic_down,                // on the hand microphone
    mic_input, mic_mode, mic_memories,                       // there it says F-INP, MODE and V/M
    talk,                                                    // the radio's own talk button
    enter, escape, erase, up, down, left, right, screenshot  // only on a keyboard
};
// clang-format on
enum class Knob { big, volume, outer, inner };
std::optional<Key> key_named(const std::string& name);    // "band_up", as Display's door has them
std::optional<Knob> knob_named(const std::string& name);  // "outer"

struct Turn {
    Knob knob = Knob::big;
    int clicks = 0;      // to the right is more
    bool quick = false;  // turned quickly
    bool at_radio = true;
};

enum class How {
    press,  // a short press
    hold,   // kept down for a second
    again,  // still down, for the keys that repeat
    down,   // the moment it goes down and comes up, for talking and for showing a button as pressed
    up,
};

// Who is behind something that sends. Only a Press can make one, and only one that is allowed to send.
class Sender {
public:
    const std::string user, name;  // the Linux user it came through, and the device; empty at the radio

private:
    friend class Press;
    Sender(std::string u, std::string n) : user(std::move(u)), name(std::move(n)) {}
};

// A press carries its own right to send with it. One from the web page has it only when it came through
// Display's Send door, and there is no way to give it to another press: whatever it opens is answered by a
// press of its own.
class Press {
public:
    static Press by_hand(Key key, How how) { return Press(key, how, Sender("", ""), true); }
    static Press from_page(Key key, How how) { return Press(key, how, std::nullopt, false); }
    static Press from_page_to_send(Key key, How how, std::string user, std::string name) {
        return Press(key, how, Sender(std::move(user), std::move(name)), false);
    }

    Key key;
    How how;
    bool at_radio;                                                          // or from the web page
    const Sender* sender() const { return sender_ ? &*sender_ : nullptr; }  // nothing: it can't send
    Press as(How other) const {
        Press out = *this;
        out.how = other;
        return out;
    }

private:
    Press(Key k, How h, std::optional<Sender> s, bool radio)
        : key(k), how(h), at_radio(radio), sender_(std::move(s)) {}
    std::optional<Sender> sender_;
};

// Turns down and up into a press, a hold, and again and again. A key that means something else when it's held
// acts when it comes up, and every other one acts at once.
class Holding {
public:
    struct Rules {
        std::function<bool(Key)> has_hold, repeats;
        std::function<void(const Press&)> act;
    };
    explicit Holding(Rules rules) : rules_(std::move(rules)) {}
    void down(Key key);
    void up(Key key);
    void tick();    // now and then, for what goes by time
    void let_go();  // events were lost: nothing is down any more

private:
    struct Held {
        uint32_t since, next;  // when it went down, and when something happens next
        bool waits;            // for the hold, so the press hasn't been told yet
    };
    Rules rules_;
    std::map<Key, Held> held_;
};
}  // namespace ox
