#pragma once
// The keyboard on the screen, for every text that is asked for.
#include <functional>
#include <string>

#include "../text_entry.hpp"

namespace ox {
class Display;
class Press;

struct TextWish {
    std::string title, help;  // "Password for Home Wi-Fi", "8 to 63 letters"
    std::string text;         // what's there already
    int least = 1, most = 20;
    Letters letters = Letters::text;
    bool secret = false;
    std::string button;  // the word on button 5: "Join". Without one it's Done
    // Why the text can't be used yet, as a sentence, or nothing. Asked after each letter.
    std::function<std::string(const std::string& text)> check;
    // The screen has closed by then. press is the one that ended it, to hand on to something that sends. It
    // isn't called when the text was given up, however that happened.
    std::function<void(const std::string& text, const Press& press)> done;
};
void ask_text(Display& display, TextWish wish);

// "Find by town": sets me.grid to that of the town that's chosen, and says so.
void find_town(Display& display);
}  // namespace ox
