#pragma once
// Sends running text: letters go in, and the sound of all of them comes out.
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "digital/modes.hpp"
#include "olivia_code.hpp"
#include "teletype.hpp"

namespace ox::digital::text {
struct Typed {
    Wave wave;                   // no text in it: nothing of what was typed can be sent
    std::vector<double> out_at;  // for each character of its text: how far into the sound it's out
};

// The sound of a text. What the mode can't send is left out.
Typed rtty_sound(const RttyKind& kind, const std::string& text);
Typed psk_sound(float baud, const std::string& text);
Typed olivia_sound(const OliviaKind& kind, const std::string& text);

using MakeSound = std::function<Typed(const std::string& text)>;
// When each character goes out, told on the loop before the sound is handed over.
using Timing = std::function<void(std::vector<double> out_at)>;
std::unique_ptr<Sender> text_sender(const Start& start, MakeSound make, Timing timing);
}  // namespace ox::digital::text
