#include "number_pad.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "../display.hpp"
#include "../rows.hpp"
#include "../typing.hpp"
#include "../words.hpp"

namespace ox {
namespace {
constexpr double highest_mhz = 137;  // a whole number above it can only be kHz
constexpr const char* keys = "1234567890";

bool is_digit(char32_t letter) {
    return letter >= '0' && letter <= '9';
}

struct PadLook {
    std::string number, unit;
    bool typed = false, cursor = false, wide = false;  // wide: an address, in smaller letters
    bool operator==(const PadLook&) const = default;
};

void draw_pad(Canvas& c, const PadLook& look) {
    using enum Colour;
    draw_veil(c);
    const int corner = theme().card_corner;
    const Box card{120, 128, 560, 288}, field{145, 150, 510, 72};
    c.fill(card, dialog, corner);
    c.frame(card, control_border, 1, corner);
    c.fill(field, bg, theme().row_corner);
    c.frame(field, control_border, 2, theme().row_corner);

    // The number, the cursor and the unit stand in the middle together.
    constexpr float middle = 186;
    const Role role = look.wide ? Role::title : Role::pad;
    const int letter = width_of("0", Role::title) + 4;
    const auto cell = look.wide ? Theme::Cell{letter, letter} : theme().pad;
    int number = 0;
    for (const char one : look.number) number += one == '.' ? cell.dot : cell.digit;
    constexpr int beside = 3;  // the empty dots beside a digit in its cell, which the eye doesn't count
    const int cursor = number + 5 - beside, unit = cursor + 3 + 14;
    const int end = look.unit.empty() ? cursor + 3 : unit + width_of(look.unit, Role::text);
    const int left = 400 - (beside + end) / 2;
    c.digits(look.number, role, cell, look.typed ? text_value : text_mute, left + number, middle);
    if (look.cursor) c.fill({left + cursor, 165, 3, 42}, accent);
    c.words(look.unit, Role::text, text_dim, float(left + unit), middle);
}

class NumberPad : public Screen {
public:
    // What stays around the pad is what's around the screen under it.
    NumberPad(Display& d, NumberWish wish)
        : Screen(d, {"number_pad", d.front().kind.around, true}),
          wish_(std::move(wish)),
          pad_(root, own_box(kind.around), draw_pad),
          real_keyboard_(root, {145, 244, 510, real_keyboard_height}, draw_real_keyboard) {
        for (int i = 0; i < 10; ++i)
            tiles_.emplace_back(root, Box{145 + 104 * (i % 5), 236 + 84 * (i / 5), 94, 74}, draw_tile);
    }

    void update() override {
        blinked_ = blinking();
        const bool shown = keys_shown();
        real_keyboard_.hide(shown);
        real_keyboard_.show({wish_.button, tr("Cancel")});
        pad_.show({text_.empty() ? now() : text_, unit(), !text_.empty(), blinked_, wish_.points.size() > 2});
        for (int i = 0; i < 10; ++i) {
            tiles_[size_t(i)].hide(!shown);
            tiles_[size_t(i)].show({.name = std::string(1, keys[i]),
                                    .is = i == chosen_ ? Is::chosen : Is::plain,
                                    .role = Role::title,
                                    .centred = true});
        }
    }
    bool moves() const override { return blinking() != blinked_; }

    Buttons buttons() override {
        const char next = next_point();
        const std::string name = !next || next == '.' ? tr("Point") : std::string(1, next);
        const bool nothing = text_.empty() && !(wish_.can_be_empty && !wish_.now.empty());
        Button point(name, "", [this](const Press&) { add_point(); });
        if (!next)
            point.cannot(!wish_.form.empty()        ? tr("That comes by itself.")
                         : wish_.points.size() == 1 ? tr("There's a point already.")
                                                    : tr("That's all."));
        Button erase(
            tr("Delete"), "", [this](const Press&) { this->erase(); },
            [this](const Press&) { text_.clear(); });
        if (nothing) erase.cannot(tr("Nothing is typed yet."));
        Button go(wish_.button, "", [this](const Press&) { finish(); });
        if (const std::string why = why_not(); !why.empty()) go.cannot(why);
        return {Button(tr("Cancel"), "", [this](const Press&) { display.back(); }), std::move(point),
                std::move(erase), Button(), std::move(go)};
    }

    bool press(const Press& press) override {
        switch (press.key) {
            case Key::knob:
                if (std::exchange(knob_, true) || !display.have_keyboard()) add(keys[chosen_]);
                return true;
            case Key::enter:
            case Key::mic_input:
                if (const std::string why = why_not(); !why.empty())
                    display.say(why, MessageLook::Kind::warn);
                else
                    finish();
                return true;
            case Key::erase:
                erase();
                return true;
            case Key::gen:
            case Key::app:
                display.back();
                return true;
            case Key::key:
            case Key::msg:
            case Key::dfn:
            case Key::dfl:
            case Key::mic_memories:
            case Key::up:
            case Key::down:
            case Key::left:
            case Key::right:
                return true;
            case Key::band_up:
            case Key::band_down:
                display.back();
                return false;  // and it does its own job
            default:
                return false;
        }
    }

    bool turn(const Turn& turn) override {
        if (!keys_shown()) return knob_ = true;
        if (turn.knob == Knob::outer)
            chosen_ = ((chosen_ + turn.clicks) % 10 + 10) % 10;
        else if (turn.clicks % 2)
            chosen_ = (chosen_ + 5) % 10;
        return true;
    }

    bool type(char32_t letter) override {
        if (is_digit(letter))
            add(char(letter));
        else if (letter == '.' || letter == ',' || letter == ':' || letter == '-' || letter == '/')
            add_point();
        return true;
    }

    void tuning() override { display.back(); }
    int message_foot() const override { return 126; }  // above the pad

protected:
    virtual std::string now() const { return wish_.now; }
    virtual std::string unit() const { return wish_.unit; }
    virtual std::string why_not() const {
        if (text_.empty() && wish_.can_be_empty) return wish_.now.empty() ? "" : tr("Nothing is typed yet.");
        if (wish_.check) return wish_.check(text_);
        return text_.empty() ? tr("Nothing is typed yet.") : "";
    }
    virtual void finish() {
        display.back();
        if (wish_.done) wish_.done(text_);  // this screen stays until the next picture
    }
    virtual bool fits(char) const { return true; }

    const std::string& text() const { return text_; }

private:
    bool keys_shown() const { return knob_ || !display.have_keyboard(); }

    // What Point types now: each one of them once, in their order.
    char next_point() const {
        const auto digits = std::count_if(text_.begin(), text_.end(), [](char c) { return is_digit(c); });
        const size_t used = text_.size() - size_t(digits);
        return wish_.form.empty() && used < wish_.points.size() ? wish_.points[used] : 0;
    }
    void add_point() {
        if (const char point = next_point()) add(point);
    }
    void add(char letter) {
        const size_t at = text_.size();
        if (is_digit(letter) && at < wish_.form.size() && wish_.form[at] != '0') text_ += wish_.form[at];
        if (int(text_.size()) < wish_.most && fits(letter)) text_ += letter;
    }
    void erase() {
        if (!text_.empty())
            text_.pop_back();
        else if (wish_.can_be_empty)
            wish_.now.clear();
    }

    NumberWish wish_;
    Drawn<PadLook> pad_;
    Drawn<RealKeyboardLook> real_keyboard_;
    std::vector<Drawn<TileLook>> tiles_;
    std::string text_;
    int chosen_ = 0;
    bool knob_ = false, blinked_ = false;
};

// ---- where to go

std::string shortest(int64_t hz) {
    std::string out = mhz(double(hz), 0);
    if (out.back() == '.') out.pop_back();
    return out;
}

class GoTo : public NumberPad {
public:
    explicit GoTo(Display& d) : NumberPad(d, {.button = tr("Go")}) {}

protected:
    std::string now() const override { return mhz(display.known.radio.get("hz", 0.)); }
    std::string unit() const override {
        const auto typed = typed_frequency(text(), most_mhz());
        return typed && typed->khz ? tr("kHz") : tr("MHz");
    }
    // Six digits after the point are single hertz.
    bool fits(char) const override {
        const size_t point = text().find('.');
        return point == std::string::npos || text().size() - point <= 6;
    }

    // Radio knows where it can go. Until it has said so, it's asked, and its refusal is shown.
    std::string why_not() const override {
        const json& tunes = bands_["tunes"];
        const auto typed = typed_frequency(text(), most_mhz());
        if (!text().empty() && !typed) return tr("Nothing is typed yet.");  // only a point
        if (!typed || !tunes.is_array()) return "";
        std::string all;
        for (const json& range : tunes) {
            const auto from = field(range, "from_hz", int64_t(0)), to = field(range, "to_hz", int64_t(0));
            if (typed->hz >= from && typed->hz <= to) return "";
            const std::string one = tr("{1} to {2} MHz", {shortest(from), shortest(to)});
            all = all.empty() ? one : tr("{1} and {2}", {all, one});
        }
        return tr("The radio tunes {1}.", {all});
    }

    void finish() override {
        const auto typed = typed_frequency(text(), most_mhz());
        if (!typed) return display.back();
        if (!display.known.chip.get("answering", true))
            return display.say(tr("The radio chip isn't answering."), MessageLook::Kind::warn);
        // Memories and Digital modes stay open, and from any other app you go to the main screen.
        const std::string app = display.app();
        const bool stays = app == "memories" || app == "digital" || app == kind.name;
        listen("Radio", "tune", {{"hz", typed->hz}},
               [this, stays](const json&) { stays ? display.back() : display.main_screen(); });
    }

private:
    double most_mhz() const {
        double most = highest_mhz;
        for (const std::string which : {"transverter.1", "transverter.2"})
            if (display.services.setting(which + ".on", false))
                most = std::max(most, display.services.setting(which + ".to_hz", 0.) / 1e6);
        return most;
    }

    Look bands_{display.services, "Radio", "bands", [this] { changed(); }};
};
}  // namespace

std::optional<TypedFrequency> typed_frequency(const std::string& text, double most_mhz) {
    if (std::none_of(text.begin(), text.end(), [](char c) { return is_digit(c); })) return std::nullopt;
    int64_t hz = 0;
    int after = -1;  // digits after the point
    for (const char one : text) {
        if (one == '.') {
            if (after >= 0) return std::nullopt;
            after = 0;
        } else if (!is_digit(one) || after == 6 || hz > 1'000'000'000'000) {
            return std::nullopt;
        } else {
            hz = hz * 10 + (one - '0');
            if (after >= 0) ++after;
        }
    }
    const bool khz = after < 0 && double(hz) > most_mhz;
    for (int i = std::max(after, 0); i < (khz ? 3 : 6); ++i) hz *= 10;
    return TypedFrequency{hz, khz};
}

void ask_number(Display& display, NumberWish wish) {
    if (wish.button.empty()) wish.button = tr("Done");
    display.open(std::make_unique<NumberPad>(display, std::move(wish)));
}

void go_to_frequency(Display& display) {
    display.open(std::make_unique<GoTo>(display));
}
}  // namespace ox
