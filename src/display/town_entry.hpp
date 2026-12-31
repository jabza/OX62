#pragma once
// Finding a town by its name: the box, the three best towns and the keys. For "Find by town" and the first
// switch-on. A grid square can be typed as well.
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "services.hpp"
#include "text_entry.hpp"

namespace ox {
struct TownLook {
    std::string name, grid, country;
    Is is = Is::plain;
    bool operator==(const TownLook&) const = default;
};
void draw_town(Canvas& canvas, const TownLook& look);

class TownEntry {
public:
    struct Shape {
        TextEntry::Shape text;
        int tiles;  // their upper edge
    };
    static constexpr Shape alone{{116, 246, 38, 44}, 176}, first_set_up{TextEntry::with_towns, 166};
    // enter and escape are what these keys do there. changed is called when the towns have come.
    TownEntry(Display& display, lv_obj_t* parent, Shape shape, std::string enter, std::string escape,
              std::function<void()> changed);

    void put(std::string text) { entry_.put(std::move(text)); }
    const std::string& text() const { return entry_.text(); }

    // What counts now: the square that was typed, or the town that is chosen. Nothing while there's neither.
    struct Found {
        std::string grid, name;  // no name for a square
    };
    std::optional<Found> found() const;
    std::string why_not() const;  // while there's neither

    void show();  // from update()
    bool moves() const { return entry_.moves(); }
    // Hand these on from the screen.
    bool turn(const Turn& turn);
    bool press(const Press& press, const std::function<void(const Found&)>& pick);  // a town was pressed
    bool type(char32_t letter);
    bool wants_hold(Key key) const { return on_tile_ < 0 && entry_.wants_hold(key); }
    bool keys_shown() const { return entry_.keys_shown(); }

private:
    void ask();
    int towns() const;
    int chosen() const;  // the tile, or -1 while the ring is among the keys

    TextEntry entry_;
    std::vector<Drawn<TownLook>> tiles_;
    Drawn<std::string> none_;
    Look towns_;
    int on_tile_ = -1;
};
}  // namespace ox
