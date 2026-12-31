#include "list.hpp"

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "moment.hpp"

namespace ox {
using enum Colour;

static void draw_mark(Canvas& c, int x, int y, bool on_air, bool chosen) {
    const Box dot{x, y, 10, 10};
    const bool one_bit = theme().one_bit;
    if (one_bit && !on_air)
        c.frame(dot, chosen ? sel_text : air_off, 2, LV_RADIUS_CIRCLE);
    else
        c.fill(dot, one_bit && chosen ? sel_text : on_air ? ok : air_off, LV_RADIUS_CIRCLE);
}

void draw_bars(Canvas& c, int x, int foot, int strength, bool chosen) {
    for (int k = 0; k < 4; ++k) {
        const int h = k < strength ? 5 + 4 * k : 3;
        const Colour with = chosen ? sel_text : k < strength ? strength_on : strength_off;
        const bool faint = chosen && k >= strength && !theme().one_bit;  // strength_off goes away in that row
        c.fill({x + 9 * k, foot - h, 6, h}, with, 0, faint ? 45 : 100);
    }
}

void List::draw_row(Canvas& c, const Shown& shown) {
    const Row& row = shown.row;
    if (row.cells.empty()) return;
    const Box box{c.box.x, c.box.y - shown.hidden, c.box.w, shown.high};
    const float middle = float(box.y) + float(box.h) / 2;
    if (row.heading) {
        const int taken = row.cells.size() > 1
                              ? c.words(row.cells[1], Role::list, text_mute, 765, middle, {Side::right, 200})
                              : 0;
        c.words(row.cells[0], Role::list, text_head, 28, middle, {Side::left, 720 - taken});
        return;
    }
    if (shown.chosen) {
        c.fill(box, sel_bg);
        c.frame(box, sel_border, theme().chosen_border);
    } else if (row.near) {
        c.fill(box, near_bg);
        if (theme().one_bit) {
            c.frame(box, text);
            c.pale({box.x, box.y, box.w, 1});
            c.pale({box.x, box.y + box.h - 1, box.w, 1});
            c.pale({box.x, box.y, 1, box.h});
            c.pale({box.x + box.w - 1, box.y, 1, box.h});
        }
    }
    if (row.progress >= 0) {
        const Box line{box.x + 12, box.y + box.h - 4, box.w - 27, 2};
        if (!theme().one_bit || !shown.chosen) c.fill(line, track);
        c.fill({line.x, line.y, line.w * std::min(row.progress, 1000) / 1000, 2},
               shown.chosen ? sel_text : fill);
    }
    const std::vector<Column>& columns = row.columns.empty() ? shown.columns : row.columns;
    for (size_t i = 0; i < std::min(row.cells.size(), columns.size()); ++i) {
        const std::string& cell = row.cells[i];
        const Column& column = columns[i];
        if (cell.empty()) continue;
        const Colour with = shown.chosen ? sel_text : column.colour;
        using enum Column::Kind;
        switch (column.kind) {
            case mark:
                draw_mark(c, column.x, box.y + 10, cell == "1", shown.chosen);
                break;
            case bars:
                draw_bars(c, column.x, box.y + box.h - 6, cell[0] - '0', shown.chosen);
                break;
            case flag:
                draw_flag(c, column.x, box.y + 9, cell);
                break;
            case lock:
                if (cell == "1")
                    c.icon(Icon::lock, shown.chosen ? sel_text : text_mute, float(column.x), middle,
                           Side::left);
                else
                    c.words(cell, Role::list, shown.chosen ? sel_text : text_mute, float(column.x), middle);
                break;
            case point: {
                const int before = width_of(std::string_view(cell).substr(0, cell.find('.')), Role::list);
                c.words(cell, Role::list, with, float(column.x - before), middle, {Side::left, column.width});
                break;
            }
            default:
                c.words(cell, Role::list, with, float(column.x), middle,
                        {column.kind == right     ? Side::right
                         : column.kind == centred ? Side::middle
                                                  : Side::left,
                         column.width});
        }
    }
}

void List::draw_scroll(Canvas& c, const Scroll& scroll) {
    // Over the chosen row it has that row's colour, or it goes away in it.
    const int end = scroll.y + scroll.h, from = std::clamp(scroll.chosen_from, scroll.y, end),
              to = std::clamp(scroll.chosen_to, scroll.y, end);
    const bool one_bit = theme().one_bit;
    c.fill({c.box.x, scroll.y, c.box.w, from - scroll.y}, text_dim, 2, one_bit ? 100 : 55);
    c.fill({c.box.x, from, c.box.w, to - from}, sel_text, 2, one_bit ? 100 : 70);
    c.fill({c.box.x, to, c.box.w, end - to}, text_dim, 2, one_bit ? 100 : 55);
}

void List::draw_nothing(Canvas& c, const Nothing& nothing) {
    // In the middle of what the rows above it leave.
    const float x = float(c.box.x) + float(c.box.w) / 2,
                middle = float(c.box.y) + float(nothing.above + c.box.h) / 2;
    const int most = c.box.w - 27;
    const float apart = nothing.help.empty() ? 0 : 12;
    c.words(nothing.what, Role::list, text_dim, x, middle - apart, {Side::middle, most});
    c.words(nothing.help, Role::small, text_dim, x, middle + apart, {Side::middle, most});
}

List::Window::Window(lv_obj_t* parent, Box box) : object(lv_obj_create(parent)) {
    lv_obj_remove_style_all(object);
    lv_obj_set_scrollable(object, false);
    lv_obj_set_pos(object, box.x, box.y);
    lv_obj_set_size(object, box.w, box.h);
}

List::List(lv_obj_t* parent, std::vector<Column> columns, Box box, int rows, Newest newest)
    : columns_(std::move(columns)),
      box_(box),
      rows_shown_(rows),
      high_(box.h / rows),
      newest_(newest),
      window_(parent, box),
      glide_([this] {
          if (!glide_.moves()) settle();
          draw_rows();
      }),
      scroll_(parent, {box.x + box.w - 9, box.y + 1, 4, box.h - 2}, draw_scroll),
      nothing_(parent, box, draw_nothing),
      chosen_(newest == Newest::bottom ? -1 : 0) {
    // A whole screenful can be on its way out while the next one comes in, and one more is half in sight.
    for (int i = 0; i < 2 * rows + 2; ++i) {
        rows_.emplace_back(window_.object, Box{0, 0, box.w, high_}, draw_row);
        rows_.back().hide(true);
    }
    nothing_.hide(true);
}

void List::show(int count, std::function<Row(int)> row, const std::string& of) {
    count_ = count;
    row_ = std::move(row);
    if (std::exchange(of_, of) != of) {
        places_.clear();
        chosen_key_.clear();
        if (newest_ == Newest::bottom) chosen_ = -1;
    }
    follow_the_chosen();
    refresh();
}

void List::empty(std::string what, std::string help, int beside) {
    beside_ = beside;
    nothing_.show({std::move(what), std::move(help), beside * high_});
}

void List::columns(std::vector<Column> columns) {
    columns_ = std::move(columns);
    refresh();
}

void List::hide(bool hidden) {
    hidden_ = hidden;
    refresh();
}

void List::choose(int row) {
    chosen_ = std::max(row, newest_ == Newest::bottom ? -1 : 0);
    chosen_key_.clear();
    touched_ = true;
    if (row < count_) refresh();
}

bool List::turn(int clicks) {
    const int way = clicks < 0 ? -1 : 1, before = chosen_;
    const bool lets_go = newest_ == Newest::bottom;
    touched_ = true;
    if (chosen_ < 0) {  // the first click takes the lowest one in view
        chosen_ = std::min(first_ + rows_shown_, count_) - 1;
        while (heading(chosen_)) --chosen_;
        clicks = 0;
    } else if (std::abs(int64_t(clicks)) >= count_) {  // to the end, without a look at each row
        chosen_ = way < 0 ? 0 : lets_go ? -1 : std::max(count_ - 1, 0);
        if (way < 0) first_ = 0;
        clicks = 0;
    }
    for (; clicks != 0; clicks -= way) {
        int next = chosen_ + way;
        while (heading(next)) next += way;
        if (next < 0 || next >= count_) {
            if (way < 0) first_ = 0;  // a heading above the first row comes into sight
            if (way > 0 && lets_go) chosen_ = -1;
            break;
        }
        chosen_ = next;
    }
    refresh();
    return chosen_ != before;
}

// As in OpenX6X00 (src/dialog_broadcasts.c, stride): by how many of the last eight clicks were just now.
int List::stride(int way) {
    if (way != std::exchange(way_, way)) clicked_ = {};
    const uint32_t now = now_ms() | 1;  // 0 is for none
    clicked_[clicks_++ % clicked_.size()] = now;
    const auto quick =
        std::count_if(clicked_.begin(), clicked_.end(), [&](uint32_t t) { return t && now - t < 250; });
    return quick < 5 ? 1 : quick < 8 ? 3 : 10;
}

bool List::turn(const Turn& turn) {
    if (count_ < 50) return this->turn(turn.clicks);
    const int way = turn.clicks < 0 ? -1 : 1;
    int rows = 0;
    for (int left = std::abs(turn.clicks); left && std::abs(rows) < count_; --left) rows += way * stride(way);
    return this->turn(rows);
}

// Where the row with this key is now, or -1. Only near where it was, as a look at fifty thousand would take
// too long, and not past one that hasn't come from its service yet.
int List::look_for(const std::string& key, int near) const {
    constexpr int far = 200;
    for (const int way : {1, -1})
        for (int row = near; row >= 0 && row < count_ && std::abs(row - near) <= far; row += way) {
            const Row there = row_(row);
            if (there.key == key) return row;
            if (there.cells.empty()) break;
        }
    return -1;
}

void List::follow_the_chosen() {
    if (chosen_ < 0 || chosen_key_.empty() || !count_) return;
    const int now = look_for(chosen_key_, std::min(chosen_, count_ - 1));
    if (now < 0) {
        if (newest_ == Newest::bottom) chosen_ = -1;
        return;
    }
    // Where rows come in by themselves it also stays where it is on the screen. Only above the very first one
    // the newest comes into sight.
    if (newest_ == Newest::bottom || (newest_ == Newest::top && chosen_ > 0)) first_ += now - chosen_;
    chosen_ = now;
}

void List::refresh() {
    // The rows may have changed since: what was chosen can be gone, or be a heading now. In an empty list it
    // waits for the rows to come back.
    if (count_) chosen_ = std::clamp(chosen_, newest_ == Newest::bottom ? -1 : 0, count_ - 1);
    if (heading(chosen_)) {
        int next = chosen_;
        while (heading(next)) ++next;
        if (next == count_)
            for (next = chosen_; heading(next);) --next;
        chosen_ = next;
    }
    if (chosen_ < 0)
        first_ = newest_ == Newest::bottom ? count_ : 0;
    else if (middle_)
        first_ = std::max(chosen_ - rows_shown_ / 2, 0);
    else
        first_ = std::clamp(first_, chosen_ - rows_shown_ + 1, chosen_);
    // The heading of the first row comes along with it.
    if (first_ > 0 && first_ == chosen_ && heading(first_ - 1)) --first_;
    first_ = std::clamp(first_, 0, std::max(count_ - rows_shown_, 0));
    if (count_) chosen_key_ = chosen_ >= 0 && (touched_ || newest_ != Newest::top) ? row_(chosen_).key : "";

    lay_out();
    draw_rows();
    nothing_.hide(hidden_ || count_ > beside_);
}

// These rows, each where it belongs now.
std::vector<List::Place> List::places(int from, int to) const {
    std::vector<Place> out;
    for (int i = std::max(from, 0); i < std::min(to, count_); ++i) {
        Row row = row_(i);
        std::string key = row.key.empty() ? "\n" + std::to_string(i) : row.key;  // which no key is
        const int y = (i - first_) * high_;
        out.push_back({i, std::move(row), std::move(key), y, y, false});
    }
    return out;
}

// Where each row goes, from where it is at this moment.
void List::lay_out() {
    if (hidden_) return glide_.stop(), places_.clear();
    std::vector<Place> next = places(first_, first_ + rows_shown_);
    const auto seen = [this](const Place& place) { return in_view(place); };
    const auto begin = std::find_if(places_.begin(), places_.end(), seen),
               end = std::find_if_not(begin, places_.end(), seen);
    const auto same = [](const Place& a, const Place& b) { return a.key == b.key && a.to == b.to; };
    if (std::equal(next.begin(), next.end(), begin, end, same)) {
        if (!glide_.moves()) return void(places_ = std::move(next));
        const int by = next[0].row - begin->row;  // some that are out of sight are gone
        for (Place& place : places_) {
            place.row += by;
            place.shown = place.row >= 0 && place.row < count_ ? row_(place.row) : Row{};
        }
        return;  // what's on its way goes on
    }
    if (places_.empty()) return places_ = std::move(next), glide_.stop();
    // Also those that go out of sight.
    std::vector<Place> all = places(first_ - rows_shown_, first_ + 2 * rows_shown_);
    find_ways(all);
    places_ = glide_.moves() ? std::move(all) : std::move(next);
}

void List::find_ways(std::vector<Place>& all) {
    std::vector<std::optional<int>> ways(all.size());
    int longest = 0;
    for (size_t i = 0; i < all.size(); ++i)
        for (const Place& was : places_) {
            if (was.key != all[i].key) continue;
            ways[i] = y_of(was) - all[i].to;
            all[i].in_gap = was.in_gap;
            longest = std::max(longest, std::abs(*ways[i]));
        }
    // One that is new comes in together with its neighbours, or stands in the gap when they move apart.
    for (size_t i = 0; i < all.size(); ++i) {
        std::optional<int> above, below;
        for (size_t k = i; k < all.size() && !(above = ways[k]); --k) {
        }
        for (size_t k = i; k < all.size() && !(below = ways[k]); ++k) {
        }
        all[i].in_gap |= !ways[i] && above && below && above != below;
        if (!all[i].in_gap || ways[i]) all[i].from += above.value_or(below.value_or(0));
    }
    std::erase_if(all, [this](const Place& p) {
        return std::min(p.from, p.to) >= box_.h || std::max(p.from, p.to) + high_ <= 0;
    });
    // More than a screenful is no way that anybody could follow.
    glide_.start(longest <= rows_shown_ * high_ && all.size() < rows_.size() ? longest : 0);
}

// Everything is where it belongs, and what went out of sight is gone.
void List::settle() {
    std::erase_if(places_, [this](const Place& place) { return !in_view(place); });
    for (Place& place : places_) place.from = place.to, place.in_gap = false;
}

void List::draw_rows() {
    std::vector<bool> used(rows_.size());
    for (size_t i = 0; i < places_.size(); ++i) {
        const Place& place = places_[i];
        const int y = y_of(place);
        int top = y, foot = y + high_;
        if (place.in_gap) {
            size_t above = i, below = i;
            while (above < places_.size() && places_[above].in_gap) --above;
            while (below < places_.size() && places_[below].in_gap) ++below;
            if (below < places_.size()) foot = std::clamp(y_of(places_[below]), top, foot);
            if (above < places_.size()) top = std::clamp(y_of(places_[above]) + high_, top, foot);
        }
        const bool chosen = place.row == this->chosen();
        const size_t which = chosen ? rows_.size() - 1 : i;
        rows_[which].place({0, top, box_.w, foot - top});
        rows_[which].hide(top == foot);
        rows_[which].show({place.shown, columns_, chosen, high_, top - y});
        used[which] = true;
    }
    for (size_t i = 0; i < rows_.size(); ++i)
        if (!used[i]) rows_[i].hide(true);
    draw_scroll_mark();
}

void List::draw_scroll_mark() {
    Scroll scroll;
    if (!hidden_ && count_ > rows_shown_) {
        const int room = box_.h - 2;
        scroll.h = std::max(room * rows_shown_ / count_, 8);
        scroll.y = box_.y + 1 + int(int64_t(room - scroll.h) * first_ / (count_ - rows_shown_));
        for (const Place& place : places_) {
            if (place.row != chosen()) continue;
            scroll.chosen_from = box_.y + y_of(place);
            scroll.chosen_to = scroll.chosen_from + high_;
        }
    }
    scroll_.show(scroll);
}
}  // namespace ox
