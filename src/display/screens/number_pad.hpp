#pragma once
// The number pad: a card over the screen you're on.
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace ox {
class Display;

// Go to frequency: tunes there and closes. With F-INP on the hand microphone, from anywhere.
void go_to_frequency(Display& display);

// The same pad for the numbers in Settings.
struct NumberWish {
    std::string now;   // shown dimly until something is typed
    std::string unit;  // "MHz", or nothing
    // What Point types, the first time, the second time and so on: "." for a frequency, ":" for a time, "--"
    // for a date, ".../" for an address with its mask.
    std::string points = ".";
    std::string form;  // "0000-00-00": its signs come by themselves between the digits
    int most = 11;
    bool can_be_empty = false;  // Delete takes away what's there, and Done with nothing is an answer then
    std::string button;         // the word on button 5. Without one it's Done
    std::function<std::string(const std::string& text)> check;  // why it can't be used yet, or nothing
    std::function<void(const std::string& text)> done;          // the pad has closed by then
};
void ask_number(Display& display, NumberWish wish);

// What was typed, in Hz. A whole number of more than most_mhz is read as kHz, because that's how shortwave
// stations are listed: 6070 is 6.070 MHz.
struct TypedFrequency {
    int64_t hz = 0;
    bool khz = false;
};
std::optional<TypedFrequency> typed_frequency(const std::string& text, double most_mhz);
}  // namespace ox
