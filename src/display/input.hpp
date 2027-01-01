#pragma once
// Where presses and turns come from: the radio's own buttons and knobs and any keyboard plugged in, a window
// on a computer, or a test.
#include <functional>
#include <map>
#include <memory>
#include <string>

#include "common/loop.hpp"
#include "keys.hpp"

struct xkb_context;
struct xkb_keymap;
struct xkb_state;

namespace ox {
struct Hands {
    std::function<void(Key, bool down)> key;
    std::function<void(Knob, int clicks)> turn;
    std::function<void(char32_t letter)> type;
    std::function<void()> lost;  // the kernel dropped events: nothing is down any more
    // A key of something in the USB socket went down. True: it's a Morse key, or is being learnt as one, so
    // it does nothing else.
    std::function<bool(const std::string& device, int code)> usb_key;
    // Before all of the others, and for every key on a keyboard but Print Screen: true if Terminal took it.
    std::function<bool(xkb_state* keyboard, int code)> terminal;
};

// Everything in /dev/input, also what is plugged in later.
class RadioInput {
public:
    RadioInput(Loop& loop, Hands hands);
    ~RadioInput();
    RadioInput(const RadioInput&) = delete;
    RadioInput& operator=(const RadioInput&) = delete;
    void set_layout(const std::string& layout);  // of keyboards, as in system.keyboard: "de"
    bool keyboard() const;                       // one is plugged in or paired
    bool usb_device() const;                     // anything with keys is in the USB socket

private:
    struct Device;
    void open_all();
    void read(int fd);
    void take(Device& device, int type, int code, int value);
    void take_keyboard(Device& device, int code, int value);

    Loop& loop_;
    Hands hands_;
    std::map<int, std::unique_ptr<Device>> devices_;  // by file descriptor
    xkb_context* xkb_ = nullptr;
    xkb_keymap* keymap_ = nullptr;
    int news_ = -1;  // tells when something appears in /dev/input
    Loop::Id watch_ = 0;
};
}  // namespace ox
