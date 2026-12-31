// SPDX-License-Identifier: GPL-3.0-only
// The rain over the whole screen, and the letters: Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
// Where each of the two comes from, and what was changed, is in rain.hpp.
#include "rain.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>

#include "moment.hpp"
#include "theme.hpp"

LV_FONT_DECLARE(ox_rain_20)

namespace ox {
namespace {
constexpr int big_w = FullRain::cell_w, big_h = FullRain::cell_h, small_w = Rain::cell_w,
              small_h = Rain::cell_h;

// The film's set: the half-width katakana, the digits and a few signs.
constexpr char marks[] = ":.=*+-<>|";
constexpr int kana = 0xFF9D - 0xFF66 + 1, signs = kana + 10 + int(sizeof marks) - 1;

uint32_t code_of(int sign) {
    if (sign < kana) return uint32_t(0xFF66 + sign);
    sign -= kana;
    return uint32_t(sign < 10 ? '0' + sign : marks[sign - 10]);
}

uint32_t rnd(uint32_t& seed, int n) {
    uint32_t s = seed ? seed : 0x1D872B41;
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    seed = s;
    return s % uint32_t(n);
}

// Every letter from the font, as how much of each dot it covers: the set on one baseline in the middle of the
// cell, centred across, mirrored.
std::vector<uint8_t> big_letters() {
    lv_font_glyph_dsc_t g{};
    int top = 0, bottom = 0;  // the set's ink above and below the baseline
    for (int i = 0; i < signs; ++i) {
        if (!lv_font_get_glyph_dsc(&ox_rain_20, &g, code_of(i), 0)) {
            fprintf(stderr, "The rain's font has no letter %04x\n", unsigned(code_of(i)));
            exit(1);
        }
        top = std::max(top, g.box_h + g.ofs_y);
        bottom = std::min<int>(bottom, g.ofs_y);
    }
    const int base = (big_h - (top - bottom)) / 2 + top;  // the baseline's row in the cell
    std::vector<uint8_t> out(size_t(signs * big_w * big_h));
    for (int i = 0; i < signs; ++i) {
        lv_font_get_glyph_dsc(&ox_rain_20, &g, code_of(i), 0);
        auto* room = lv_draw_buf_create(g.box_w, g.box_h, LV_COLOR_FORMAT_A8, 0);
        const auto* drawn = static_cast<const lv_draw_buf_t*>(lv_font_get_glyph_bitmap(&g, room));
        const int x0 = (big_w - g.box_w) / 2, y0 = base - (g.box_h + g.ofs_y);
        for (int y = 0; y < g.box_h; ++y)
            for (int x = 0; x < g.box_w; ++x) {
                const int cx = big_w - 1 - (x0 + x), cy = y0 + y;
                if (cx >= 0 && cx < big_w && cy >= 0 && cy < big_h)
                    out[size_t((i * big_h + cy) * big_w + cx)] =
                        drawn->data[uint32_t(y) * drawn->header.stride + uint32_t(x)];
            }
        lv_draw_buf_destroy(room);
    }
    return out;
}

std::vector<uint8_t> small_letters() {
    const auto big = big_letters();
    std::vector<uint8_t> out;
    for (int i = 0; i < signs; ++i)
        for (int y = 0; y < small_h; ++y)
            for (int x = 0; x < small_w; ++x) {
                // the mean of what is under the small dot, a little stronger: thin strokes stay strokes
                const float x0 = float(x) * float(big_w) / small_w, x1 = x0 + float(big_w) / small_w;
                const float y0 = float(y) * float(big_h) / small_h, y1 = y0 + float(big_h) / small_h;
                float sum = 0, area = 0;
                for (int v = int(y0); v < big_h && float(v) < y1; ++v)
                    for (int u = int(x0); u < big_w && float(u) < x1; ++u) {
                        const float a = (std::min(x1, float(u + 1)) - std::max(x0, float(u))) *
                                        (std::min(y1, float(v + 1)) - std::max(y0, float(v)));
                        sum += a * big[size_t((i * big_h + v) * big_w + u)];
                        area += a;
                    }
                sum = sum / area * 1.35f;
                out.push_back(sum > 255 ? 255 : uint8_t(sum));
            }
    return out;
}

// The colour of a dot by how much of it a letter covers, for each kind of letter: the first one of a column,
// one that's fading. none leaves the dot as it is.
constexpr int kinds = 16, shades = 16;
using Shades = std::array<std::array<Rgb, shades>, kinds>;

// Letters of one size, all drawn in one go. Their colours are already mixed with the ground, to the last bit
// as the originals mix them, and the graphics chip only looks them up: its own mixing would round another
// way.
class Letters {
public:
    // cells has w x h dots for each letter. colours is asked again when the theme changes.
    Letters(int w, int h, const std::vector<uint8_t>& cells, Shades (*colours)());
    // Of a letter that doesn't fit, only w x h dots from its top left.
    void add(int x, int y, int w, int h, int letter, int kind);
    void draw(const Place& place);

private:
    struct Corner {
        float x, y, u, v, kind;
    };
    void recolour();

    static constexpr int across_ = 256;  // of the sheet with the letters
    const int w_, h_, in_a_row_ = across_ / w_, down_;
    Shades (*const make_colours_)();
    const void* theme_ = nullptr;  // the one the colours were made for
    std::vector<Corner> corners_;
    GLuint program_, sheet_, table_, buffer_;
    GLint place_;
};

Letters::Letters(int w, int h, const std::vector<uint8_t>& cells, Shades (*colours)())
    : w_(w),
      h_(h),
      down_((int(cells.size()) / (w * h) + in_a_row_ - 1) / in_a_row_ * h),
      make_colours_(colours) {
    program_ = make_program("rain", R"(
        attribute vec4 spot;
        attribute float kind;
        uniform mat3 place;
        varying vec2 at;
        varying float row;
        void main() {
            gl_Position = vec4((place * vec3(spot.xy, 1.0)).xy, 0.0, 1.0);
            at = spot.zw;
            row = kind;
        })",
                            R"(
        precision mediump float;
        uniform sampler2D sheet;
        uniform sampler2D table;
        varying vec2 at;
        varying float row;
        void main() { gl_FragColor = texture2D(table, vec2(texture2D(sheet, at).a, row)); })",
                            {"spot", "kind"});
    place_ = glGetUniformLocation(program_, "place");
    glUseProgram(program_);
    glUniform1i(glGetUniformLocation(program_, "sheet"), 0);
    glUniform1i(glGetUniformLocation(program_, "table"), 1);
    glGenBuffers(1, &buffer_);

    std::vector<uint8_t> sheet(size_t(across_ * down_));
    for (int i = 0; i < int(cells.size()); ++i) {
        const int letter = i / (w * h), x = letter % in_a_row_ * w + i % w,
                  y = letter / in_a_row_ * h + i / w % h;
        // The middle of its shade, so that it can be looked up with it as it is.
        sheet[size_t(y * across_ + x)] = uint8_t((cells[size_t(i)] & 0xF0) + 8);
    }
    sheet_ = make_texture(GL_NEAREST, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, across_, down_, 0, GL_ALPHA, GL_UNSIGNED_BYTE, sheet.data());
    table_ = make_texture(GL_NEAREST, GL_CLAMP_TO_EDGE);
}

void Letters::recolour() {
    if (theme_ == &theme()) return;
    theme_ = &theme();
    std::vector<uint8_t> bytes;
    for (const auto& kind : make_colours_())
        for (const Rgb c : kind) {
            if (c == none)
                bytes.insert(bytes.end(), 4, 0);
            else
                bytes.insert(bytes.end(), {uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c), 255});
        }
    glBindTexture(GL_TEXTURE_2D, table_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, shades, kinds, 0, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());
}

void Letters::add(int x, int y, int w, int h, int letter, int kind) {
    const int u = letter % in_a_row_ * w_, v = letter / in_a_row_ * h_;
    const float x0 = float(x), x1 = float(x + w), y0 = float(y), y1 = float(y + h);
    const float u0 = float(u) / across_, u1 = float(u + w) / across_, v0 = float(v) / float(down_),
                v1 = float(v + h) / float(down_), k = (float(kind) + .5f) / kinds;
    const Corner c[] = {{x0, y0, u0, v0, k}, {x1, y0, u1, v0, k}, {x0, y1, u0, v1, k}, {x1, y1, u1, v1, k}};
    corners_.insert(corners_.end(), {c[0], c[1], c[2], c[2], c[1], c[3]});
}

void Letters::draw(const Place& place) {
    if (corners_.empty()) return;
    recolour();
    glUseProgram(program_);
    glUniformMatrix3fv(place_, 1, GL_FALSE, place.data());
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, table_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sheet_);
    glBindBuffer(GL_ARRAY_BUFFER, buffer_);
    // glBufferData gives the driver a fresh buffer each time, so it never waits for the last use of this one.
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(corners_.size() * sizeof(Corner)), corners_.data(),
                 GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(Corner), nullptr);
    glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, sizeof(Corner),
                          reinterpret_cast<void*>(offsetof(Corner, kind)));
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(corners_.size()));
    corners_.clear();
}

// ---- behind the signals

Rgb mix(Rgb under, Rgb over, uint32_t a) {
    const uint32_t rb = ((under & 0xFF00FF) * (255 - a) + (over & 0xFF00FF) * a + 0x800080) >> 8 & 0xFF00FF;
    const uint32_t g = ((under & 0x00FF00) * (255 - a) + (over & 0x00FF00) * a + 0x008000) >> 8 & 0x00FF00;
    return rb | g;
}

constexpr int levels = 8;  // of a letter: 1 at the end of a drop to 7, its first

Shades behind_colours() {
    Shades out;
    for (auto& kind : out) kind.fill(none);
    const Rgb ground = colour(Colour::panel);
    for (const bool sending : {false, true})
        for (int l = 1; l < levels; ++l)
            for (int a = 1; a < shades; ++a)
                out[size_t(sending ? levels + l : l)][size_t(a)] =
                    mix(ground, colour(sending ? Colour::err : Colour::saver),
                        uint32_t(a * 255 / (shades - 1) * l * (sending ? 13 : 9) / 255));
    return out;
}

// ---- over the whole screen

constexpr uint32_t frame_ms = 66;
constexpr int fade = 4;  // the last letters of a trail, fading into the ground

constexpr int strength(int faded) {  // of 255
    return faded ? 255 - faded * 215 / fade : 255;
}

// LVGL 8's sum, as the original draws with it: a letter this strong, covering so much of a dot, on black.
Rgb on_black(Rgb c, int cover, int strong) {
    const int a = strong == 255 ? cover : cover == 255 ? strong : cover * strong >> 8;
    if (a <= 2) return none;
    const auto part = [&](int shift) { return Rgb(int(c >> shift & 255) * a / 255) << shift; };
    return part(16) | part(8) | part(0);
}

// In 1-bit a letter covers a dot or it doesn't. The last one of a trail isn't drawn, and the one before it
// has every second dot left out.
Rgb in_one_bit(Rgb c, int cover, int strong) {
    return strong < 64 || cover * 2 < strong ? none : c;
}
bool dotted(int faded) {
    return theme().one_bit && strength(faded) < 112;
}

constexpr int head = 0, trail = 1;  // which kind: a letter that faded by n is trail + n

Shades full_colours() {
    Shades out;
    for (auto& kind : out) kind.fill(none);
    const auto dot = theme().one_bit ? in_one_bit : on_black;
    for (int a = 1; a < shades; ++a) {
        const auto shade = size_t(a);
        out[head][shade] = dot(colour(Colour::saver_head), a * 17, 255);
        for (int faded = 0; faded <= fade; ++faded)
            out[size_t(trail + faded)][shade] = dot(colour(Colour::saver), a * 17, strength(faded));
    }
    return out;
}

Letters& small() {
    static Letters made(small_w, small_h, small_letters(), behind_colours);
    return made;
}

Letters& big() {
    static Letters made = [] {
        auto cells = big_letters();
        // All of them once more, with every second dot left out.
        for (size_t i = 0, all = cells.size(); i < all; ++i)
            cells.push_back((i % big_w + i / big_w) % 2 ? 0 : cells[i]);
        return Letters(big_w, big_h, cells, full_colours);
    }();
    return made;
}
}  // namespace

// About one column in five has a drop, a short one, and it moves a row every 0.15 to 0.4 s. While sending
// there are more of them, longer and faster.
void Rain::drop_new(Column& c, uint32_t now, int rows, bool first) {
    const int gap = rows * (sending_ ? 1 : 7);
    const int len = sending_ ? 4 + int(rnd(seed_, rows)) : 3 + int(rnd(seed_, rows / 2 + 1));
    c.len = uint8_t(len);
    c.head = int16_t(first ? int(rnd(seed_, gap + rows + len)) - gap : -int(rnd(seed_, gap)));
    c.period = uint16_t(sending_ ? 90 + rnd(seed_, 190) : 150 + rnd(seed_, 250));
    c.due = now + rnd(seed_, c.period);
    if (first)
        for (auto& sign : c.sign) sign = uint8_t(rnd(seed_, signs));
}

void Rain::fall(int h, bool sending) {
    const uint32_t now = now_ms();
    const int rows = std::min(h / cell_h + 1, most_rows);
    // Another height, or sending began or ended: a new rain.
    const bool all = h != h_ || sending != sending_;
    h_ = h;
    sending_ = sending;
    for (Column& c : columns_) {
        if (all) drop_new(c, now, rows, true);
        // Not drawn for a while: on from here. It's never due more than a step from now, so anything beyond
        // that is long ago. The original takes it for a time to come, and stands still after 25 days.
        if (now - c.due + c.period > 2000u + c.period) c.due = now;
        for (; int32_t(now - c.due) >= 0; c.due += c.period) {
            ++c.head;
            if (c.head >= 0 && c.head < rows) c.sign[size_t(c.head)] = uint8_t(rnd(seed_, signs));
            if (!rnd(seed_, 4)) {
                // First the letter, then its row: C leaves the order open, and GCC's is the original's.
                const auto sign = uint8_t(rnd(seed_, signs));
                c.sign[rnd(seed_, rows)] = sign;
            }
        }
        if (c.head - c.len >= rows) drop_new(c, now, rows, false);
    }
}

void Rain::draw(const Place& place, Box box, bool sending) {
    if (box.w <= 0 || box.h <= 0 || box.h > 480) return;
    fall(box.h, sending);
    const int w = std::min(box.w, 800);
    for (int i = 0; i * cell_w < w; ++i) {
        const Column& c = columns_[size_t(i)];
        for (int row = std::max(0, c.head - c.len + 1); row <= std::min<int>((box.h - 1) / cell_h, c.head);
             ++row) {
            const int behind = c.head - row,
                      level = behind ? 1 + (levels - 3) * (c.len - behind) / c.len : levels - 1;
            const int x = i * cell_w, y = row * cell_h;
            small().add(box.x + x, box.y + y, std::min(cell_w, w - x), std::min(cell_h, box.h - y),
                        c.sign[size_t(row)], sending ? levels + level : level);
        }
    }
    small().draw(place);
}

void FullRain::reset(Column& c, uint32_t now, bool first) {
    c.head = int16_t(-int(rnd(seed_, first ? rows * 2 : rows / 2)));
    c.len = uint8_t(fade + 3 + rnd(seed_, 10));
    c.period = uint16_t((45 + int(rnd(seed_, 100))) * slow_);
    c.due = now + rnd(seed_, c.period);
    c.waits = !first;
    for (auto& sign : c.sign) sign = uint8_t(rnd(seed_, signs));
}

void FullRain::start(int slow) {
    slow_ = slow;
    moved_ = now_ms();
    seed_ ^= moved_;
    for (Column& c : columns_) reset(c, moved_, true);
    step(moved_);
    begins_ = true;
}

bool FullRain::move() {
    if (std::exchange(begins_, false)) return true;
    if (now_ms() - moved_ < frame_ms) return false;
    moved_ = now_ms();
    return step(moved_);
}

// The columns that are due move a row, two at most.
bool FullRain::step(uint32_t now) {
    bool seen = false;
    for (Column& c : columns_) {
        const int from = c.head;
        int moved = 0;
        for (; moved < 2 && int32_t(now - c.due) >= 0; ++moved) {
            c.due += c.period;
            ++c.head;
            if (c.head >= 0 && c.head < rows) c.sign[size_t(c.head)] = uint8_t(rnd(seed_, signs));
            // Now and then a letter turns over, just behind the first one or in the fading end.
            const int turns = rnd(seed_, 2) ? c.head - 1 : c.head - c.len + int(rnd(seed_, fade));
            if (turns >= 0 && turns < rows && !rnd(seed_, 3))
                c.sign[size_t(turns)] = uint8_t(rnd(seed_, signs));
        }
        if (int32_t(now - c.due) >= 0) c.due = now + c.period;  // fell behind: catch up
        if (!moved) continue;
        c.waits = false;
        seen = seen || (c.head >= 0 && from - c.len < rows);
        if (c.head - c.len >= rows) reset(c, now, false);  // all of it below the screen: again from the top
    }
    return seen;
}

void FullRain::draw(const Place& place) const {
    glClearColor(0, 0, 0, 1);  // on black in every theme
    glClear(GL_COLOR_BUFFER_BIT);
    for (int i = 0; i < columns; ++i) {
        const Column& c = columns_[size_t(i)];
        // The original only draws what a step changes, so one that comes back in the top row isn't seen
        // before its first step.
        if (c.waits) continue;
        for (int row = std::max(0, c.head - c.len); row <= std::min<int>(rows - 1, c.head); ++row) {
            const int behind = c.head - row, faded = std::max(0, behind - (c.len - fade));
            big().add(i * cell_w, row * cell_h, cell_w, cell_h,
                      c.sign[size_t(row)] + (dotted(faded) ? signs : 0), behind ? trail + faded : head);
        }
    }
    big().draw(place);
}
}  // namespace ox
