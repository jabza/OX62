#pragma once
// A text being typed: its box, and the keys on the screen to type it with. The keyboard's own screen is made
// of it (screens/keyboard.hpp), and so is a page that has more around it: the towns, the first switch-on.
#include <string>
#include <vector>

#include "buttons.hpp"
#include "rows.hpp"
#include "typing.hpp"
#include "words.hpp"

namespace ox {
class Display;

enum class Letters {
    text,       // small, capitals and signs
    name,       // the same, and it begins with a capital
    capitals,   // capitals, digits and a space
    callsign,   // capitals, digits and /
    reference,  // capitals, digits, / and -
    morse,      // capitals, digits, / ? . , = and {MY} {TO} {RST} {NAME}
    digits,
};

class TextEntry {
public:
    struct Shape {
        int field, keys, key_height, row_step;  // the upper edges of the box and of the first row of keys
    };
    static constexpr Shape alone{116, 184, 46, 52}, with_towns{104, 240, 38, 44};
    struct Rules {
        Letters letters = Letters::text;
        int most = 20;
        bool secret = false;
        std::string enter = tr("Done"), escape = tr("Cancel");  // what they do, for a real keyboard
    };
    TextEntry(Display& display, lv_obj_t* parent, Shape shape, Rules rules);

    const std::string& text() const { return text_; }
    void put(std::string text);  // in place of what was typed, with the cursor at its end

    // From update(). in_front is false while the outer ring is somewhere else on the page.
    void show(bool in_front = true, const std::string& hint = "");
    void hide(bool hidden);
    void hide_secrets(bool hidden) { blanked_ = hidden && rules_.secret; }
    bool moves() const;  // for the screen's own moves(): the cursor blinks, a letter becomes a dot

    // Hand these on from the screen. turn() is false when the outer ring is past the first or the last key.
    bool turn(const Turn& turn);
    bool press(const Press& press);
    bool type(char32_t letter);
    bool wants_hold(Key key) const { return key == Key::knob && keys_shown(); }
    void choose(bool last);  // the last key, or the first

    // While a real keyboard is there the keys on the screen are hidden, until the double knob is used.
    bool keys_shown() const;

    Button letters_button();  // for button 2: "Letters, abc". Nothing where there is only one set
    Button reveal_button();   // "Show" or "Hide" for a password, otherwise nothing

private:
    enum class Page { small, capitals, signs };
    struct Cap {
        std::string types;  // nothing is Del
        int width = 62;
    };
    using Rows = std::vector<std::vector<Cap>>;
    static Rows rows_of(Letters letters, Page page);

    void open_page(Page page);
    void lay_out();
    int middle_of(int row, int column) const;
    void go_to(int row, int x);  // the key of that row nearest to x
    void add(const std::string& letters);
    void erase();
    std::string shown_text() const;

    Display& display_;
    const Shape shape_;
    const Rules rules_;
    Drawn<TextLook> box_;
    Drawn<RealKeyboardLook> real_keyboard_;
    std::vector<Drawn<TileLook>> tiles_;
    Rows rows_;
    Page page_ = Page::small;
    int row_ = 0, column_ = 0;

    std::string text_;
    int behind_ = 0;  // letters after the cursor
    bool readable_ = false, blanked_ = false, hidden_ = false, knob_ = false;
    uint32_t fresh_ = 0;  // when the letter before the cursor was typed, or 0
    bool blinked_ = false, was_fresh_ = false;
};
}  // namespace ox
