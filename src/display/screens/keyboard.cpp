#include "keyboard.hpp"

#include "../display.hpp"
#include "../letters.hpp"
#include "../words.hpp"
#include "around_text.hpp"

namespace ox {
namespace {
class Keyboard : public Screen {
public:
    Keyboard(Display& d, TextWish wish)
        : Screen(d, {"keyboard", Around::panels}),
          wish_(std::move(wish)),
          ground_(root, text_ground, draw_text_ground),
          entry_(d, root, TextEntry::alone, {wish_.letters, wish_.most, wish_.secret, wish_.button}) {
        entry_.put(wish_.text);
    }

    void update() override {
        entry_.show();
        ground_.show({wish_.title, wish_.help});
    }

    Buttons buttons() override {
        Button done(wish_.button, "", [this](const Press& press) { finish(press); });
        if (const std::string why = why_not(); !why.empty()) done.cannot(why);
        return {Button(tr("Cancel"), "", [this](const Press&) { display.back(); }), entry_.letters_button(),
                Button(), entry_.reveal_button(), std::move(done)};
    }

    bool press(const Press& press) override {
        switch (press.key) {
            case Key::enter:
                if (const std::string why = why_not(); !why.empty())
                    display.say(why, MessageLook::Kind::warn);
                else
                    finish(press);
                return true;
            case Key::gen:
            case Key::app:
                display.back();
                return true;
            case Key::key:
            case Key::msg:
            case Key::dfn:
            case Key::dfl:
            case Key::mic_input:
            case Key::mic_memories:
                return true;
            default:
                return entry_.press(press);
        }
    }
    bool has_hold(Key key) const override { return entry_.wants_hold(key); }

    bool turn(const Turn& turn) override {
        if (!entry_.turn(turn)) entry_.choose(turn.clicks < 0);  // round to the other end
        return true;
    }
    bool type(char32_t letter) override { return entry_.type(letter); }
    bool moves() const override { return entry_.moves(); }
    std::string typing() const override { return wish_.title; }
    int message_foot() const override { return TextEntry::alone.field - 4; }
    void hide_secrets(bool hidden) override { entry_.hide_secrets(hidden); }

private:
    std::string why_not() const {
        const std::string& text = entry_.text();
        if (wish_.check)
            if (std::string why = wish_.check(text); !why.empty()) return why;
        if (letters_in(text) >= wish_.least) return "";
        return wish_.least == 1 ? tr("Type something first.")
                                : tr("It needs at least {1} letters.", {std::to_string(wish_.least)});
    }

    void finish(const Press& press) {
        display.back();
        if (wish_.done) wish_.done(entry_.text(), press);  // this screen stays until the next picture
    }

    TextWish wish_;
    Drawn<TextGroundLook> ground_;
    TextEntry entry_;
};
}  // namespace

void ask_text(Display& display, TextWish wish) {
    if (wish.button.empty()) wish.button = tr("Done");
    display.open(std::make_unique<Keyboard>(display, std::move(wish)));
}
}  // namespace ox
