#pragma once
// A screen: one level of what is open. docs/display.md shows how to write one.
#include <memory>
#include <optional>
#include <string>

#include "buttons.hpp"
#include "common/ring.hpp"
#include "gl.hpp"
#include "known.hpp"
#include "services.hpp"

namespace ox {
class Display;

class Screen {
public:
    enum class Around {
        all,
        panels,
        nothing
    };  // what stays: also the frequency bar, only the top panels, or nothing
    struct Kind {
        std::string name;  // for org.ox62.Display's state: "memories"
        Around around = Around::all;
        bool see_through = false;  // the screen under it goes on behind a veil
    };
    // Between what stays and the five buttons.
    static Box own_box(Around around);
    Screen(Display& display, Kind kind);
    virtual ~Screen();
    Screen(const Screen&) = delete;
    Screen& operator=(const Screen&) = delete;

    // Puts what is known on the screen. Called before the next picture whenever something changed, and never
    // while the screen is behind another.
    virtual void update() = 0;
    virtual Buttons buttons() { return {}; }
    // What a press of the double knob does with the chosen thing: "Open", "Listen to", "Play". It's on the
    // middle button as well, where one of the five is free, and on the left one when the screen has no other.
    // Button() is nothing at the moment.
    virtual std::optional<Button> choice() { return std::nullopt; }

    // Any key it may take from the radio, or the double knob from choice(), by saying true. The five buttons
    // don't come here: they have their own functions.
    virtual bool press(const Press&) { return false; }
    virtual bool turn(const Turn&) { return false; }
    virtual bool type(char32_t) { return false; }
    // Whether press() does something else with this key when it's held. It then acts when it comes up.
    virtual bool has_hold(Key) const { return false; }
    // The big knob is about to tune. A card that would be in the way closes.
    virtual void tuning() {}

    // For what the graphics chip draws. hear() gets every line of the spectrum, also behind another screen.
    virtual void hear(const Line&) {}
    virtual void paint(const Place&) {}

    // It shows what the Morse service reads.
    virtual bool reads_morse() const { return false; }

    // The title of what is being typed here. The web page then has a box for it, and what's typed there comes
    // to type().
    virtual std::string typing() const { return ""; }

    // It has just been opened, and may open another one over itself.
    virtual void opened() {}
    // Another one is about to be opened over it.
    virtual void covered() {}

    // Playback: how strong the moment was that's heard now. Nothing is live.
    virtual std::optional<Strength> past_strength() const { return {}; }

    // Where a short message over it ends, from the top of the screen. One with keys to type on has it above
    // them.
    virtual int message_foot() const { return 410; }

    // Something on it moves by itself, so every picture begins with update().
    virtual bool moves() const { return false; }

    // A picture or a chart is coming in: the rain waits, and the screen doesn't go dark.
    virtual bool keeps_awake() const { return false; }

    // It stays until the next picture, but nothing that comes in reaches it: with two quick presses, the
    // second answer would close the screen under it too.
    void close();

    // A picture is about to be saved: nothing in it may show a password or a key.
    virtual void hide_secrets(bool) {}

    const Kind kind;
    lv_obj_t* const root;

protected:
    void changed();  // give this to a Look, and call it after changing something yourself

    // Requests. A refusal is shown by itself, and an answer that comes after this screen has closed is
    // dropped.
    using Done = Services::Done;
    void listen(const std::string& service, const std::string& action, const json& args = json::object(),
                Done done = {});
    void change(const std::string& service, const std::string& action, const json& args = json::object(),
                Done done = {});
    void send(const Press& press, const std::string& service, const std::string& action,
              json args = json::object(), Done done = {});

    // Radio's borrow. It's given back when this screen closes, however it closes, and taken again if Radio
    // has restarted. The arguments are those in docs/services.md: why, vfo, speaker, touch, no_sending.
    void borrow(const json& args);

    Display& display;

private:
    Done while_open(Done done);
    struct Borrowed;
    std::unique_ptr<Borrowed> borrowed_;
    std::shared_ptr<char> open_ = std::make_shared<char>();
};
}  // namespace ox
