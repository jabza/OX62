#include "traces.hpp"

#include <algorithm>

#include "theme.hpp"

namespace ox {
namespace {
struct Origin {
    float centre, span;
};

struct Program {
    GLuint id;
    GLint place, lay, across, depth, view, pen, inks;
};

constexpr char vertex[] = R"(
    attribute vec4 spot;       // column, row, side of the line, 1 at the top and 0 at the foot
    attribute vec4 level;      // of the column to the left, this one and the one to the right
    attribute vec2 from;       // centre and span of this row, in Hz
    uniform mat3 place;
    uniform vec3 lay;          // foot, height, how far back row 0 is
    uniform vec2 across;       // left and right side
    uniform vec4 depth;        // shrink, rise, fade, 1 / (columns - 1)
    uniform vec2 view;         // centre on the screen in Hz, pixels per Hz
    uniform mediump vec4 pen;  // half the width, opacity. The same precision in both shaders, or they don't link
    uniform vec2 inks;         // where the body's and the line's colours are
    varying vec2 ink;
    varying vec2 cell;
    varying vec2 edge;
    void main() {
        float back = spot.y + lay.z;
        float size = 1.0 - back * depth.x;
        float height = lay.y * size;
        float wide = from.y * view.y;
        float middle = (across.x + across.y) / 2.0;
        float x = middle + (from.x - view.x) * view.y + (spot.x * depth.w - 0.5) * wide;
        // What tuning moved off the side folds up on the edge, where it covers nothing.
        float seen = clamp(x, across.x, across.y);
        vec2 along = vec2(2.0 * depth.w * wide * size, (level.x - level.z) * height);
        float side = spot.z * (pen.x + 1.0);
        vec2 point = vec2(mix(middle, seen, size), lay.x - back * depth.y - level.y * height * spot.w);
        point += vec2(-along.y, along.x) * (side * inversesqrt(dot(along, along))) * step(abs(x - seen), 0.0);
        gl_Position = vec4((place * vec3(point, 1.0)).xy, 0.0, 1.0);
        ink = vec2(level.y * spot.w * (255.0 / 256.0) + (0.5 / 256.0), mix(inks.x, inks.y, abs(spot.z)));
        cell = point / 2.0;
        edge = vec2(side, 1.0 - back * depth.z);
    })";

Program make(const char* name, const char* fragment) {
    Program p;
    p.id = make_program(name, vertex, fragment, {"spot", "level", "from"});
    const auto at = [&](const char* uniform) { return glGetUniformLocation(p.id, uniform); };
    p.place = at("place"), p.lay = at("lay"), p.across = at("across"), p.depth = at("depth"),
    p.view = at("view"), p.pen = at("pen"), p.inks = at("inks");
    glUseProgram(p.id);
    glUniform1i(at("table"), 0);
    glUniform1i(at("pattern"), 1);
    return p;
}

// Smooth edges, darker towards the back.
const Program& shades() {
    static const Program made = make("traces", R"(
        precision mediump float;
        uniform sampler2D table;
        uniform vec4 pen;
        varying vec2 ink;
        varying vec2 edge;
        void main() {
            vec4 colour = texture2D(table, ink);
            float cover = clamp(pen.x + 0.5 - abs(edge.x), 0.0, 1.0) * pen.y;
            gl_FragColor = vec4(colour.rgb * edge.y, colour.a) * cover;
        })");
    return made;
}

// For 1-bit: hard edges, and a pattern of dots where a body isn't solid.
const Program& ink_only() {
    static const Program made = make("traces in ink", R"(
        precision mediump float;
        uniform sampler2D table;
        uniform sampler2D pattern;
        uniform vec4 pen;
        varying vec2 ink;
        varying vec2 cell;
        varying vec2 edge;
        void main() {
            gl_FragColor = texture2D(table, ink) * step(abs(edge.x), pen.x) * texture2D(pattern, cell).a;
        })");
    return made;
}

GLuint pattern(bool dots) {
    static const std::array<GLuint, 2> made = [] {
        std::array<GLuint, 2> out;
        constexpr uint8_t patterns[2][4] = {{255, 255, 255, 255}, {255, 0, 0, 0}};
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        for (size_t i = 0; i < 2; ++i) {
            out[i] = make_texture(GL_NEAREST, GL_REPEAT);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, 2, 2, 0, GL_ALPHA, GL_UNSIGNED_BYTE, patterns[i]);
        }
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        return out;
    }();
    return made[dots];
}
}  // namespace

Traces::Traces(int columns, int most, int kept)
    : columns_(columns),
      most_(most),
      kept_(kept),
      piece_((columns - 1) * 6),
      at_once_(std::min(most, 65536 / (columns * corners_))),  // numbers of corners have 16 bits
      packed_(size_t(columns * corners_ * 4)),
      origins_(size_t(kept + most - 1)) {
    // The oldest row first, so that a nearer one covers the ones behind it.
    std::vector<int16_t> shape;
    for (int row = 0; row < most; ++row)
        for (int c = 0; c < columns; ++c) {
            const auto column = int16_t(c), age = int16_t(most - 1 - row);
            shape.insert(shape.end(),
                         {column, age, 0, 1, column, age, 0, 0, column, age, -1, 1, column, age, 1, 1});
        }
    std::vector<uint16_t> order;
    for (int row = 0; row < at_once_; ++row)
        for (const int part : {0, 2})
            for (int c = 0; c < columns - 1; ++c)
                for (const int corner : {0, 1, corners_, corners_, 1, corners_ + 1})
                    order.push_back(uint16_t((row * columns + c) * corners_ + part + corner));
    GLuint buffers[4];
    glGenBuffers(4, buffers);
    shape_ = buffers[0], levels_ = buffers[1], from_ = buffers[2], order_ = buffers[3];
    glBindBuffer(GL_ARRAY_BUFFER, shape_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(shape.size() * sizeof shape[0]), shape.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, order_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(order.size() * sizeof order[0]), order.data(),
                 GL_STATIC_DRAW);
    // The rows are a ring, and the first ones are there again after its end. So whatever is shown is always
    // one piece in the right order, and the same indices work every time. The driver reads through indices it
    // hasn't seen, which is slow.
    const size_t corners = size_t(columns * (kept + most - 1) * corners_);
    const std::vector<uint8_t> empty(corners * 4);
    glBindBuffer(GL_ARRAY_BUFFER, levels_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(empty.size()), empty.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, from_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(corners * sizeof(Origin)), nullptr, GL_DYNAMIC_DRAW);
    clear();
}

void Traces::clear() {
    std::fill(origins_.begin(), origins_.end(), View());
    // A span of 1 Hz is too narrow to see.
    const std::vector<Origin> nowhere(origins_.size() * size_t(columns_ * corners_), {0, 1});
    glBindBuffer(GL_ARRAY_BUFFER, from_);
    glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(nowhere.size() * sizeof(Origin)), nowhere.data());
}

void Traces::add(const std::vector<uint8_t>& levels, const View& from) {
    newest_ = (newest_ + 1) % kept_;
    auto* out = packed_.data();
    for (int c = 0; c < columns_; ++c) {
        const uint8_t one[4] = {levels[size_t(std::max(c - 1, 0))], levels[size_t(c)],
                                levels[size_t(std::min(c + 1, columns_ - 1))], 0};
        for (int corner = 0; corner < corners_; ++corner, out += 4) std::copy_n(one, 4, out);
    }
    if (zero_ == 0) zero_ = from.centre_hz;
    const auto size = GLsizeiptr(packed_.size());
    for (int slot = newest_; slot < kept_ + most_ - 1; slot += kept_) {
        glBindBuffer(GL_ARRAY_BUFFER, levels_);
        glBufferSubData(GL_ARRAY_BUFFER, slot * size, size, packed_.data());
        // The centre and span only change while someone is tuning, so mostly the right ones are still there.
        auto& known = origins_[size_t(slot)];
        if (known == from) continue;
        known = from;
        const std::vector<Origin> same(size_t(columns_ * corners_),
                                       {float(from.centre_hz - zero_), float(from.span_hz)});
        glBindBuffer(GL_ARRAY_BUFFER, from_);
        glBufferSubData(GL_ARRAY_BUFFER, slot * size * 2, size * 2, same.data());
    }
}

void Traces::draw_all(const Place& place, const Lay& lay, const View& view, GLuint table, int rows,
                      int back) const {
    for (int row = most_ - rows; row < most_; row += at_once_)
        draw(place, lay, view, table, {Ink::ridge, Ink::body, 1, 1, false}, back,
             {row, std::min(at_once_, most_ - row), 0, piece_ * 2});
}

void Traces::draw_body(const Place& place, const Lay& lay, const View& view, GLuint table, Ink ink,
                       bool dots) const {
    draw(place, lay, view, table, {ink, ink, 1, 1, dots}, 0, {most_ - 1, 1, 0, piece_});
}

void Traces::draw_line(const Place& place, const Lay& lay, const View& view, GLuint table, Ink ink,
                       float width, float opacity) const {
    // In 1-bit there is no lighter ink for the held peaks, so theirs is a line of dots.
    draw(place, lay, view, table, {ink, ink, width, opacity, ink == Ink::peak}, 0,
         {most_ - 1, 1, piece_, piece_});
}

void Traces::draw(const Place& place, const Lay& lay, const View& view, GLuint table, const Pen& pen,
                  int back, const Part& part) const {
    const bool one_bit = theme().one_bit;
    const Program& p = one_bit ? ink_only() : shades();
    const auto row = [](Ink ink) { return (float(ink) + .5f) / float(Ink::count); };
    glUseProgram(p.id);
    glUniformMatrix3fv(p.place, 1, GL_FALSE, place.data());
    glUniform3f(p.lay, lay.foot, lay.height, lay.first);
    glUniform2f(p.across, lay.left, lay.left + lay.width);
    glUniform4f(p.depth, lay.shrink, lay.rise, lay.fade, 1 / float(columns_ - 1));
    glUniform2f(p.view, float(view.centre_hz - zero_), float(lay.width / view.span_hz));
    glUniform4f(p.pen, pen.width / 2, pen.opacity, 0, 0);
    glUniform2f(p.inks, row(pen.body), row(pen.line));
    if (one_bit) {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, pattern(pen.dots));
        glActiveTexture(GL_TEXTURE0);
    }
    glBindTexture(GL_TEXTURE_2D, table);
    const int oldest = (newest_ - back - (most_ - 1) + 2 * kept_) % kept_;
    const auto offset = size_t(oldest + part.row) * packed_.size();
    const auto shape = size_t(part.row * columns_ * corners_) * 4 * sizeof(int16_t);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glBindBuffer(GL_ARRAY_BUFFER, shape_);
    glVertexAttribPointer(0, 4, GL_SHORT, GL_FALSE, 0, reinterpret_cast<void*>(shape));
    glBindBuffer(GL_ARRAY_BUFFER, levels_);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, 0, reinterpret_cast<void*>(offset));
    glBindBuffer(GL_ARRAY_BUFFER, from_);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 0, reinterpret_cast<void*>(offset * 2));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, order_);
    glDrawElements(GL_TRIANGLES, part.rows * part.of_a_row, GL_UNSIGNED_SHORT,
                   reinterpret_cast<void*>(size_t(part.first) * 2));
    glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(2);
}

// How solid the fill under a line is, at the foot, at full height and under the held peaks. In 1-bit it's one
// dot in four.
static float trace_bottom() {
    return theme().rain ? .75f : .39f;
}
static float trace_top() {
    return theme().rain ? .85f : .39f;
}
static float peak_fill() {
    return theme().rain ? 0 : .33f;
}

GLuint make_table() {
    return make_texture(GL_NEAREST, GL_CLAMP_TO_EDGE);
}

void fill_table(GLuint table, Inks inks) {
    const Theme& t = theme();
    using Shade = std::array<float, 4>;
    const auto blend = [](const Shade& a, const Shade& b, float share) {
        Shade out;
        for (size_t c = 0; c < 4; ++c) out[c] = a[c] + (b[c] - a[c]) * share;
        return out;
    };
    const Shade black = to_gl(0), white = to_gl(0xFFFFFF);
    // The ridges of the 3D waterfall go by strength: through the theme's own green or through blue, or
    // through the colours of the waterfall.
    const Rgb hue = inks.ridges == Inks::Ridges::blue       ? 0x1070FF
                    : inks.ridges == Inks::Ridges::strength ? colour(Colour::d3_ramp)
                                                            : none;
    const auto at_level = [&](std::span<const Theme::Stop> stops, float level) {
        size_t next = 1;
        while (next + 1 < stops.size() && stops[next].at < level) ++next;
        const auto &a = stops[next - 1], &b = stops[next];
        return blend(to_gl(a.colour), to_gl(b.colour), std::clamp((level - a.at) / (b.at - a.at), 0.f, 1.f));
    };
    const auto ridge = [&](float level) {
        if (t.one_bit) return to_gl(ink);
        if (hue != none) {
            const Shade ramp = to_gl(hue);
            return level < .5f ? blend(black, ramp, .3f + level * 1.4f)
                               : blend(ramp, white, (level - .5f) * 1.6f);
        }
        return at_level(waterfall_colours(), std::max(level, .14f));
    };
    const auto shade = [&](Ink which, float level) -> Shade {
        const auto fill = [&](Colour c, float opacity) {
            return colour(c) == none ? Shade{} : to_gl(colour(c), opacity);
        };
        switch (which) {
            case Ink::ridge:
                return ridge(level);
            case Ink::body:
            case Ink::newest_body:
                return t.one_bit ? to_gl(paper) : blend(black, ridge(level), .15f + .35f * level);
            case Ink::trace:
                return to_gl(colour(Colour::trace));
            case Ink::under_trace: {
                if (t.one_bit) return to_gl(ink);
                if (inks.fading && !spectrum_colours().empty()) return at_level(spectrum_colours(), level);
                auto made = inks.fading ? blend(fill(Colour::trace_bottom, trace_bottom()),
                                                fill(Colour::trace_top, trace_top()), level)
                                        : fill(Colour::trace_top, .85f);
                if (t.rain) made[3] = 1;  // the same colour, but it hides the rain, as in OpenX6X00
                return made;
            }
            case Ink::peak:
                return to_gl(colour(Colour::peak_line));
            case Ink::under_peak:
                return fill(Colour::peak_line, peak_fill());
            case Ink::newest:
                return to_gl(colour(Colour::d3_trace));
            case Ink::count:
                break;
        }
        return {};
    };
    std::vector<uint8_t> bytes;
    for (int row = 0; row < int(Ink::count); ++row)
        for (int i = 0; i < 256; ++i)
            for (const float part : shade(Ink(row), float(i) / 255))
                bytes.push_back(uint8_t(part * 255 + .5f));
    glBindTexture(GL_TEXTURE_2D, table);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 256, int(Ink::count), 0, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());
}
}  // namespace ox
