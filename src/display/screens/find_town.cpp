#include "../display.hpp"
#include "../town_entry.hpp"
#include "../words.hpp"
#include "around_text.hpp"
#include "keyboard.hpp"

namespace ox {
namespace {
class FindTown : public Screen {
public:
    explicit FindTown(Display& d)
        : Screen(d, {"find_town", Around::panels}),
          ground_(root, text_ground, draw_text_ground),
          entry_(d, root, TownEntry::alone, tr("Done"), tr("Cancel"), [this] { changed(); }) {}

    void update() override {
        entry_.show();
        ground_.show({tr("Find by town"), tr("Your town, or a bigger one nearby")});
    }

    Buttons buttons() override {
        Button done(tr("Done"), "", [this](const Press&) { finish(); });
        if (!entry_.found()) done.cannot(entry_.why_not());
        return {Button(tr("Cancel"), "", [this](const Press&) { display.back(); }), Button(), Button(),
                Button(), std::move(done)};
    }

    bool press(const Press& press) override {
        switch (press.key) {
            case Key::enter:
                if (entry_.found())
                    finish();
                else
                    display.say(entry_.why_not(), MessageLook::Kind::warn);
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
                return entry_.press(press, [this](const TownEntry::Found& town) { take(town); });
        }
    }
    bool has_hold(Key key) const override { return entry_.wants_hold(key); }
    bool turn(const Turn& turn) override { return entry_.turn(turn); }
    bool type(char32_t letter) override { return entry_.type(letter); }
    bool moves() const override { return entry_.moves(); }
    int message_foot() const override { return TownEntry::alone.text.field - 4; }

private:
    void finish() {
        if (const auto found = entry_.found()) take(*found);
    }
    void take(const TownEntry::Found& found) {
        display.services.set("me.grid", found.grid);
        display.say(found.name.empty() ? tr("{1}.", {found.grid})
                                       : tr("{1}, {2}.", {found.name, found.grid}));
        display.back();
    }

    Drawn<TextGroundLook> ground_;
    TownEntry entry_;
};
}  // namespace

void find_town(Display& display) {
    display.open(std::make_unique<FindTown>(display));
}
}  // namespace ox
