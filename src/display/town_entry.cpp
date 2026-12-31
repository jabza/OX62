#include "town_entry.hpp"

#include <algorithm>

#include "display.hpp"
#include "letters.hpp"
#include "words.hpp"

namespace ox {
constexpr int most = 3;

void draw_town(Canvas& c, const TownLook& look) {
    ground(c, c.box, look.is, theme().row_corner);
    const float x = float(c.box.x) + 16, middle = float(c.box.y) + float(c.box.h) / 2;
    const int room = c.box.w - 22;
    c.words(look.name, Role::list, on(look.is, Colour::text), x, middle - 11.5f, {Side::left, room});
    const int grid =
        c.words(look.grid, Role::note, on(look.is, Colour::text_value), x, middle + 13, {Side::left, room});
    c.words(look.country, Role::note, on(look.is, Colour::text_dim), x + float(grid) + 10, middle + 13,
            {Side::left, room - grid - 10});
}

static void draw_none(Canvas& c, const std::string& words) {
    c.words(words, Role::small, Colour::text_dim, float(c.box.x), float(c.box.y) + float(c.box.h) / 2,
            {Side::left, c.box.w});
}

TownEntry::TownEntry(Display& display, lv_obj_t* parent, Shape shape, std::string enter, std::string escape,
                     std::function<void()> changed)
    : entry_(display, parent, shape.text,
             {Letters::capitals, 30, false, std::move(enter), std::move(escape)}),
      none_(parent, {32, shape.tiles, 736, 62}, draw_none),
      towns_(display.services, "Stations", "find_town", std::move(changed), {{"text", ""}, {"max", most}}) {
    for (int i = 0; i < most; ++i)
        tiles_.emplace_back(parent, Box{32 + 249 * i, shape.tiles, 238, 62}, draw_town);
}

// "IO91" or "IO91WM"
static bool is_square(const std::string& text) {
    const auto between = [&](size_t from, char first, char last) {
        return text[from] >= first && text[from] <= last && text[from + 1] >= first && text[from + 1] <= last;
    };
    return (text.size() == 4 || text.size() == 6) && between(0, 'A', 'R') && between(2, '0', '9') &&
           (text.size() == 4 || between(4, 'A', 'X'));
}

int TownEntry::towns() const {
    const bool asked = letters_in(entry_.text()) >= 2 && !is_square(entry_.text());
    return asked ? std::min(towns_.rows(), most) : 0;
}

// With a real keyboard there are no keys for the ring to be on, so Enter takes the best town.
int TownEntry::chosen() const {
    const int tile = keys_shown() ? on_tile_ : std::max(on_tile_, 0);
    return std::min(tile, towns() - 1);
}

std::optional<TownEntry::Found> TownEntry::found() const {
    if (is_square(entry_.text())) return Found{entry_.text(), ""};
    if (chosen() < 0) return std::nullopt;
    const json& town = towns_.row(chosen());
    return Found{field(town, "grid", ""), field(town, "name", "")};
}

std::string TownEntry::why_not() const {
    if (letters_in(entry_.text()) < 2) return tr("Type a grid square or a town first.");
    if (towns() > 0) return tr("Choose one of the towns above the keys.");
    return towns_.known() ? tr("No town like that. Try a bigger one nearby.") : tr("One moment...");
}

void TownEntry::ask() {
    on_tile_ = -1;
    towns_.ask({{"text", entry_.text()}, {"max", most}});
}

void TownEntry::show() {
    entry_.show(chosen() < 0);
    for (int i = 0; i < most; ++i) {
        const bool there = i < towns();
        const json& town = towns_.row(i);
        tiles_[size_t(i)].hide(!there);
        if (there)
            tiles_[size_t(i)].show({field(town, "name", ""), field(town, "grid", ""),
                                    field(town, "country", ""), i == chosen() ? Is::chosen : Is::plain});
    }
    const bool searched = letters_in(entry_.text()) >= 2 && !is_square(entry_.text());
    const bool none = searched && towns_.known() && towns() == 0;
    none_.show(none ? tr("No town like that. Try a bigger one nearby.") : "");
}

// The towns are above the keys, so the ring goes from the first key to the last town.
bool TownEntry::turn(const Turn& turn) {
    if (!keys_shown()) return entry_.turn(turn);
    if (turn.knob == Knob::inner) {
        on_tile_ = -1;
        return entry_.turn(turn);
    }
    if (chosen() < 0) {
        if (entry_.turn(turn)) return true;
        if (turn.clicks < 0 && towns() > 0) on_tile_ = towns() - 1;
        return true;
    }
    const int to = chosen() + turn.clicks;
    on_tile_ = to < towns() ? std::max(to, 0) : -1;
    if (on_tile_ < 0) entry_.choose(false);
    return true;
}

bool TownEntry::press(const Press& press, const std::function<void(const Found&)>& pick) {
    const int tile = chosen();
    if (press.key == Key::knob && tile >= 0 && keys_shown()) {
        if (const auto town = found()) pick(*town);
        return true;
    }
    if (!keys_shown() && towns() > 0 && (press.key == Key::left || press.key == Key::right)) {
        on_tile_ = std::clamp(tile + (press.key == Key::right ? 1 : -1), 0, towns() - 1);
        return true;
    }
    const std::string before = entry_.text();
    const bool taken = entry_.press(press);
    if (entry_.text() != before) ask();
    return taken;
}

bool TownEntry::type(char32_t letter) {
    entry_.type(letter);
    ask();
    return true;
}
}  // namespace ox
