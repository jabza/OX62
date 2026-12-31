#include "marks.hpp"

#include <algorithm>
#include <cmath>

#include "moment.hpp"
#include "words.hpp"

namespace ox {
constexpr int above = 3, row_high = 17, rows = 2, most_wide = 160;
constexpr int around = 6;  // the words
constexpr uint32_t again_ms = 60'000;  // stations come and go

struct KindOfMark {
    const char* kind;
    const char* setting;
    Colour with;
};
// Who is first here gets room first.
constexpr KindOfMark kinds_of_marks[] = {{"memory", "display.mark_memories", Colour::accent},
                                         {"local", "display.mark_names", Colour::text},
                                         {"broadcast", "display.mark_names", Colour::text},
                                         {"volmet", "display.mark_names", Colour::text},
                                         {"utility", "display.mark_names", Colour::text},
                                         {"special", "display.mark_names", Colour::text},
                                         {"aircraft", "display.mark_names", Colour::text},
                                         {"activity", "display.mark_activity", Colour::warn},
                                         {"calling", "display.mark_calling", Colour::text_dim},
                                         {"digital", "display.mark_calling", Colour::text_dim},
                                         {"birdie", "display.mark_birdies", Colour::err}};

MarksLook marks_of(const json& names, const json& here, const View& view, double tuned_hz, int right, RedLine red) {
    struct Wants {
        int rank;
        double away;
        MarksLook::Mark mark;
    };
    std::vector<Wants> all;
    if (!names.is_array() || !view.sane()) return {};
    for (const json& name : names) {
        const double hz = field(name, "hz", -1.);
        const double x = view.x_of(hz, {0, 0, 800, 0});
        if (!(x >= 0 && x < right)) continue;
        const std::string kind = field(name, "kind", ""), words = field(name, "name", "");
        const auto* is = std::find_if(std::begin(kinds_of_marks), std::end(kinds_of_marks),
                                      [&](const KindOfMark& k) { return kind == k.kind; });
        if (is == std::end(kinds_of_marks)) continue;
        if (field(here, "name", "") == words && std::abs(field(here, "hz", tuned_hz) - hz) < 1) continue;
        all.push_back(
            {int(is - std::begin(kinds_of_marks)),
             std::abs(hz - tuned_hz),
             {.x = int(x),
              .text = kind == "birdie" ? tr("Birdie") : cut(words, Role::strip, most_wide),
              .with = is->with}});
    }
    std::stable_sort(all.begin(), all.end(), [](const Wants& a, const Wants& b) {
        return std::pair(a.rank, a.away) < std::pair(b.rank, b.away);
    });

    // What is taken of each of the two rows. A name in the second also needs its line through the first.
    std::vector<std::pair<int, int>> taken[rows];
    const auto is_free = [&](int row, int from, int to) {
        return from >= 0 && to <= right &&
               std::none_of(taken[row].begin(), taken[row].end(),
                            [&](const auto& t) { return from < t.second && t.first < to; });
    };
    if (red.to > red.from)
        for (auto& row : taken) row.emplace_back(red.from, red.to);
    MarksLook look;
    for (auto& [rank, away, mark] : all) {
        if (mark.text.empty()) continue;
        const int wide = width_of(mark.text, Role::strip) + around;
        mark.tuned = red.to > red.from && mark.x >= red.from - 2 && mark.x < red.to + 2;
        // Its line and the dark edges, or the red line, which is there already.
        const RedLine own = mark.tuned ? red : RedLine{mark.x - 1, mark.x + 2};
        bool placed = false;
        for (int row = 0; row < rows && !placed; ++row) {
            if (row > 0 && !mark.tuned && !is_free(0, own.from, own.to)) break;
            for (const bool left : {false, true}) {
                const int words = left ? own.from - wide : own.to,
                          from = left ? words : mark.tuned ? own.to : own.from,
                          to = left ? mark.tuned ? own.from : own.to : words + wide;
                if (!is_free(row, from, to)) continue;
                mark.row = row;
                mark.left = left;
                mark.words = words;
                taken[row].emplace_back(from - 3, to + 3);
                if (row > 0 && !mark.tuned) taken[0].emplace_back(own.from - 1, own.to + 1);
                placed = true;
                break;
            }
        }
        // A line with no name says nothing, so one there is no room for isn't drawn at all.
        if (placed) look.marks.push_back(std::move(mark));
    }
    return look;
}

// The lines begin at the coloured strip, the words a little under it. Every line has a dark edge of one dot on both
// sides, all the way down, so it can be told from whatever it stands on.
void draw_marks(Canvas& c, const MarksLook& look) {
    const int ground = theme().knob_box_opacity, high = row_high - 2;
    for (const auto& mark : look.marks) {
        const int y = c.box.y + above + mark.row * row_high, wide = width_of(mark.text, Role::strip) + around,
                  down = y + high - c.box.y;
        c.fill({mark.words, y, wide, high}, Colour::dialog, 0, ground);
        if (theme().one_bit) {  // the line is a side of the frame
            const int more = mark.tuned ? 0 : 2;
            c.frame({mark.left ? mark.words : mark.words - more, y, wide + more, high}, Colour::control_border);
        }
        if (!mark.tuned) {
            c.fill({mark.x - 1, c.box.y, 1, down}, Colour::dialog, 0, ground);
            c.fill({mark.x + 1, c.box.y, 1, down}, Colour::dialog, 0, ground);
            c.fill({mark.x, c.box.y, 1, down}, mark.with);
        }
        c.words(mark.text, Role::strip, mark.with, float(mark.words + (mark.left ? 4 : 2)), float(y) + float(high) / 2);
    }
}

Marks::Marks(Services& services, const Known& known, lv_obj_t* parent, const std::function<void()>& changed)
    : services_(services),
      known_(known),
      names_(services, "Stations", "names", changed,
             {{"from", 0}, {"to", 0}, {"kinds", json::array({"memory"})}, {"max", 100}}),
      shown_(parent, {0, 0, 800, above + row_high * rows}, draw_marks) {}

json Marks::kinds() const {
    json out = json::array();
    for (const auto& kind : kinds_of_marks)
        if (services_.setting(kind.setting, true)) out.push_back(kind.kind);
    return out;
}

void Marks::show(const View& view, double tuned_hz, int y, int right, RedLine red) {
    const json wanted = kinds();
    shown_.place({0, y, 800, above + row_high * rows});
    if (wanted.empty() || !view.sane()) return shown_.show({});
    // Three times what is on the screen, in steps of one: turning the knob asks only now and then.
    const double step = std::floor(view.centre_hz / view.span_hz);
    const auto hz = [&](double steps) { return int64_t(std::max(steps * view.span_hz, 0.)); };
    names_.ask({{"from", hz(step - 1)}, {"to", hz(step + 2)}, {"kinds", wanted}, {"max", 100}});
    if (now_ms() - asked_ms_ > again_ms || memories_ != *known_.memories) {
        asked_ms_ = now_ms();
        memories_ = *known_.memories;
        names_.again();
    }
    // One that was just switched off goes at once.
    json names = json::array();
    if ((*names_).is_array())
        for (const json& name : *names_)
            if (std::find(wanted.begin(), wanted.end(), field(name, "kind", "")) != wanted.end())
                names.push_back(name);
    const bool in_the_bar =
        services_.setting("display.mark_names", true) && known_.here.get("kind", "band") != "band";
    shown_.show(marks_of(names, in_the_bar ? *known_.here : json(), view, tuned_hz, right, red));
}
}  // namespace ox
