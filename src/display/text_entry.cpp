#include "text_entry.hpp"

#include <cstdlib>
#include <string_view>

#include "display.hpp"
#include "letters.hpp"
#include "moment.hpp"
#include "words.hpp"

namespace ox {
constexpr int gap = 6, wide = 92, most_tiles = 40;
constexpr uint32_t readable_ms = 1000;

// ---- the keys

TextEntry::Rows TextEntry::rows_of(Letters letters, Page page) {
    const auto row = [](std::string_view all) {
        std::vector<Cap> out;
        for (size_t i = 0, next; i < all.size(); i = next) {
            next = i + place_of_letter(all.substr(i), 1);
            out.push_back({std::string(all.substr(i, next - i))});
        }
        return out;
    };
    const auto with_del = [](std::vector<Cap> out, const char* before) {
        if (*before) out.push_back({before, wide});
        out.push_back({"", wide});
        return out;
    };
    if (letters == Letters::digits) return {row("1234567890"), with_del({}, "")};
    if (page == Page::signs && letters == Letters::morse)
        return {row("/?.,="),
                {{"{MY}", wide}, {"{TO}", wide}, {"{RST}", wide}, {"{NAME}", wide}},
                with_del({}, " ")};
    if (page == Page::signs)
        return {row("!\"#$%&'()*"), row("+,-./:;<=>"), row("?@[\\]^_`{"), with_del(row("|}~£€"), " ")};
    if (page == Page::small)
        return {row("1234567890"), row("qwertyuiop"), row("asdfghjkl"), with_del(row("zxcvbnm"), " ")};
    const bool reference = letters == Letters::reference;
    return {row("1234567890"), row("QWERTYUIOP"), row(reference ? "ASDFGHJKL-" : "ASDFGHJKL"),
            with_del(row("ZXCVBNM"), reference || letters == Letters::callsign ? "/" : " ")};
}

TextEntry::TextEntry(Display& display, lv_obj_t* parent, Shape shape, Rules rules)
    : display_(display),
      shape_(shape),
      rules_(rules),
      box_(parent, {32, shape.field, 736, text_height}, draw_text_box),
      real_keyboard_(parent, {32, shape.keys + 8, 736, real_keyboard_height}, draw_real_keyboard) {
    tiles_.reserve(most_tiles);
    for (int i = 0; i < most_tiles; ++i) tiles_.emplace_back(parent, Box{0, 0, 1, 1}, draw_tile);
    const bool small = rules.letters == Letters::text || rules.letters == Letters::name;
    open_page(small ? Page::small : Page::capitals);
    row_ = rules.letters == Letters::digits ? 0 : 1;
    column_ = 4;  // T, or 5
}

void TextEntry::put(std::string text) {
    text_ = std::move(text);
    behind_ = 0;
    fresh_ = 0;
    if (rules_.letters == Letters::name) open_page(text_.empty() ? Page::capitals : Page::small);
}

void TextEntry::open_page(Page page) {
    const int x = rows_.empty() ? 400 : middle_of(row_, column_);
    page_ = page;
    rows_ = rows_of(rules_.letters, page);
    go_to(std::min(row_, int(rows_.size()) - 1), x);
    lay_out();
}

static int width_of_row(int keys, int widths) {
    return widths + gap * (keys - 1);
}

int TextEntry::middle_of(int row, int column) const {
    const auto& caps = rows_[size_t(row)];
    int all = 0, before = 0;
    for (int i = 0; i < int(caps.size()); ++i) {
        if (i == column) before = all + caps[size_t(i)].width / 2 + gap * i;
        all += caps[size_t(i)].width;
    }
    return 400 - width_of_row(int(caps.size()), all) / 2 + before;
}

void TextEntry::go_to(int row, int x) {
    row_ = row;
    column_ = 0;
    for (int i = 1; i < int(rows_[size_t(row)].size()); ++i)
        if (std::abs(middle_of(row, i) - x) < std::abs(middle_of(row, column_) - x)) column_ = i;
}

void TextEntry::lay_out() {
    size_t n = 0;
    for (int row = 0; row < int(rows_.size()); ++row)
        for (int i = 0; i < int(rows_[size_t(row)].size()); ++i, ++n) {
            const int w = rows_[size_t(row)][size_t(i)].width;
            tiles_[n].place(
                {middle_of(row, i) - w / 2, shape_.keys + shape_.row_step * row, w, shape_.key_height});
        }
}

bool TextEntry::keys_shown() const {
    return knob_ || !display_.have_keyboard();
}

// ---- what is on the screen

std::string TextEntry::shown_text() const {
    if (!rules_.secret || readable_) return text_;
    const int count = letters_in(text_), last = count - behind_ - 1;
    const bool fresh = fresh_ && now_ms() - fresh_ < readable_ms;
    std::string out;
    for (int i = 0; i < count; ++i) {
        const size_t at = place_of_letter(text_, i);
        out += fresh && i == last ? text_.substr(at, place_of_letter(text_, i + 1) - at) : "·";
    }
    return out;
}

void TextEntry::show(bool in_front, const std::string& hint) {
    blinked_ = blinking();
    was_fresh_ = fresh_ && now_ms() - fresh_ < readable_ms;
    box_.hide(hidden_);
    // Blanked means the whole box: even the number of letters says something, and so does the chosen key.
    box_.show({blanked_ ? "" : shown_text(), blanked_ ? "" : hint, blinked_, false, blanked_ ? 0 : behind_});
    real_keyboard_.hide(keys_shown() || hidden_);
    real_keyboard_.show({rules_.enter, rules_.escape});
    const bool keys = keys_shown() && !hidden_;
    size_t n = 0;
    for (int row = 0; row < int(rows_.size()); ++row)
        for (int i = 0; i < int(rows_[size_t(row)].size()); ++i, ++n) {
            const std::string& types = rows_[size_t(row)][size_t(i)].types;
            const bool word = types.empty() || types == " " || types.size() > 4;
            const bool chosen = in_front && !blanked_ && row == row_ && i == column_;
            tiles_[n].hide(!keys);
            tiles_[n].show({.name = types.empty()  ? tr("Del")
                                    : types == " " ? tr("Space")
                                                   : types,
                            .is = chosen ? Is::chosen : Is::plain,
                            .role = word ? Role::list : Role::text,
                            .centred = true});
        }
    for (; n < tiles_.size(); ++n) tiles_[n].hide(true);
}

void TextEntry::hide(bool hidden) {
    hidden_ = hidden;
}

bool TextEntry::moves() const {
    if (blinking() != blinked_) return true;
    return rules_.secret && was_fresh_ && now_ms() - fresh_ >= readable_ms;
}

// ---- typing

void TextEntry::add(const std::string& letters) {
    if (letters_in(text_) + letters_in(letters) > rules_.most)
        return display_.say(tr("{1} letters is the most.", {std::to_string(rules_.most)}),
                            MessageLook::Kind::info);
    text_.insert(place_of_letter(text_, letters_in(text_) - behind_), letters);
    fresh_ = std::max(now_ms(), 1u);
    if (rules_.letters == Letters::name && page_ == Page::capitals && letters_in(text_) == 1)
        open_page(Page::small);
}

void TextEntry::erase() {
    const int at = letters_in(text_) - behind_;
    if (at == 0) return;
    size_t from = place_of_letter(text_, at - 1);
    const size_t end = place_of_letter(text_, at);
    if (rules_.letters == Letters::morse &&
        text_[from] == '}')  // {MY} came with one press, and goes with one
        if (const size_t open = text_.rfind('{', from); open != text_.npos) from = open;
    text_.erase(from, end - from);
    fresh_ = 0;
    if (text_.empty() && rules_.letters == Letters::name && page_ == Page::small) open_page(Page::capitals);
}

// What a real keyboard types is made to fit: nobody holds Shift for a callsign.
static char32_t fitting(char32_t letter, Letters letters) {
    const auto one_of = [letter](std::string_view all) {
        return letter < 0x80 && all.find(char(letter)) != all.npos;
    };
    const bool digit = letter >= '0' && letter <= '9';
    if (letters == Letters::digits) return digit ? letter : 0;
    if (letters == Letters::text || letters == Letters::name) return letter;
    if (letter >= 'a' && letter <= 'z') letter -= 'a' - 'A';
    if (letter >= 0xE0 && letter <= 0xFE && letter != 0xF7) letter -= 0x20;
    if (letters == Letters::capitals) return letter;
    if (digit || (letter >= 'A' && letter <= 'Z')) return letter;
    return one_of(letters == Letters::callsign    ? "/"
                  : letters == Letters::reference ? "/-"
                                                  : " /?.,={}")
               ? letter
               : 0;
}

bool TextEntry::type(char32_t letter) {
    lv_font_glyph_dsc_t glyph{};
    letter = fitting(letter, rules_.letters);
    if (letter >= ' ' && lv_font_get_glyph_dsc(font(Role::big), &glyph, letter, 0)) add(to_text(letter));
    return true;
}

bool TextEntry::turn(const Turn& turn) {
    if (!keys_shown()) {  // the first turn only brings them back
        knob_ = true;
        return true;
    }
    if (turn.knob == Knob::inner) {
        const int x = middle_of(row_, column_), rows = int(rows_.size());
        go_to(((row_ + turn.clicks) % rows + rows) % rows, x);
        return true;
    }
    int left = turn.clicks;
    for (; left > 0; --left) {
        if (++column_ < int(rows_[size_t(row_)].size())) continue;
        if (row_ + 1 == int(rows_.size())) return --column_, false;
        ++row_, column_ = 0;
    }
    for (; left < 0; ++left) {
        if (--column_ >= 0) continue;
        if (row_ == 0) return column_ = 0, false;
        column_ = int(rows_[size_t(--row_)].size()) - 1;
    }
    return true;
}

void TextEntry::choose(bool last) {
    row_ = last ? int(rows_.size()) - 1 : 0;
    column_ = last ? int(rows_[size_t(row_)].size()) - 1 : 0;
}

bool TextEntry::press(const Press& press) {
    const int count = letters_in(text_);
    switch (press.key) {
        case Key::knob: {
            if (!keys_shown()) return knob_ = true;
            const std::string types = rows_[size_t(row_)][size_t(column_)].types;
            const bool held = press.how == How::hold;
            if (!types.empty())
                add(held ? capitals(types) : types);
            else if (held)
                put("");
            else
                erase();
            return true;
        }
        case Key::erase:
            return erase(), true;
        case Key::left:
            return behind_ = std::min(behind_ + 1, count), fresh_ = 0, true;
        case Key::right:
            return behind_ = std::max(behind_ - 1, 0), fresh_ = 0, true;
        case Key::up:
            return behind_ = count, fresh_ = 0, true;
        case Key::down:
            return behind_ = 0, true;
        default:
            return false;
    }
}

// ---- its two buttons

Button TextEntry::letters_button() {
    const bool small = rules_.letters == Letters::text || rules_.letters == Letters::name;
    if (!keys_shown() || (!small && rules_.letters != Letters::morse)) return {};
    const char* now = page_ == Page::small ? "abc" : page_ == Page::capitals ? "ABC" : "#+=";
    const Page next = page_ == Page::small      ? Page::capitals
                      : page_ == Page::capitals ? Page::signs
                      : small                   ? Page::small
                                                : Page::capitals;
    return Button(tr("Letters"), now, [this, next](const Press&) { open_page(next); });
}

Button TextEntry::reveal_button() {
    if (!rules_.secret) return {};
    return Button(readable_ ? tr("Hide") : tr("Show"), "", [this](const Press&) { readable_ = !readable_; });
}
}  // namespace ox
