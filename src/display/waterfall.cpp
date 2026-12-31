#include "waterfall.hpp"

#include <algorithm>
#include <utility>

#include "theme.hpp"

namespace ox {
static constexpr char vertex[] = R"(
    attribute vec4 spot;
    uniform mat3 place;
    varying vec2 at;
    varying vec2 cell;
    void main() {
        gl_Position = vec4((place * vec3(spot.xy, 1.0)).xy, 0.0, 1.0);
        at = spot.zw;
        cell = spot.xy / 8.0;
    })";

Waterfall::Waterfall(int points, int rows)
    : points_(points), rows_(rows), ring_(size_t(rows)), strongest_(size_t(points)) {
    // The middle of palette entry n of 256 is (n + 0.5) / 256, and the texture gives n / 255.
    shades_.id = make_program("waterfall", vertex, R"(
        precision mediump float;
        uniform sampler2D lines;
        uniform sampler2D palette;
        varying vec2 at;
        void main() {
            float level = texture2D(lines, at).r * (255.0 / 256.0) + (0.5 / 256.0);
            gl_FragColor = texture2D(palette, vec2(level, 0.5));
        })",
                              {"spot"});
    // For 1-bit the palette says how dense the ink is, and a fixed 8 x 8 pattern makes that into dots.
    dots_.id = make_program("waterfall in dots", vertex, R"(
        precision mediump float;
        uniform sampler2D lines;
        uniform sampler2D palette;
        uniform sampler2D pattern;
        uniform vec4 ink;
        uniform vec4 paper;
        varying vec2 at;
        varying vec2 cell;
        void main() {
            float level = texture2D(lines, at).r * (255.0 / 256.0) + (0.5 / 256.0);
            gl_FragColor = texture2D(palette, vec2(level, 0.5)).r < texture2D(pattern, cell).r ? ink : paper;
        })",
                            {"spot"});
    for (auto* program : {&shades_, &dots_}) {
        program->place = glGetUniformLocation(program->id, "place");
        glUseProgram(program->id);
        glUniform1i(glGetUniformLocation(program->id, "lines"), 0);
        glUniform1i(glGetUniformLocation(program->id, "palette"), 1);
    }
    glUniform1i(glGetUniformLocation(dots_.id, "pattern"), 2);
    glUniform4fv(glGetUniformLocation(dots_.id, "ink"), 1, to_gl(ink).data());
    glUniform4fv(glGetUniformLocation(dots_.id, "paper"), 1, to_gl(paper).data());

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    rows_texture_ = make_texture(GL_NEAREST, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    const std::vector<uint8_t> empty(size_t(points * rows_));
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, points, rows_, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE,
                 empty.data());

    palette_ = make_texture(GL_NEAREST, GL_CLAMP_TO_EDGE);

    pattern_ = make_texture(GL_NEAREST, GL_REPEAT);
    std::array<uint8_t, 64> pattern;
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x) {
            int value = 0;  // the usual Bayer pattern, 0 to 63
            for (int bit = 0; bit < 3; ++bit)
                value = value << 2 | (((x ^ y) >> bit & 1) << 1 | (y >> bit & 1));
            pattern[size_t(y * 8 + x)] = uint8_t(255 - value * 4);
        }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, 8, 8, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, pattern.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glGenBuffers(1, &buffer_);
}

void Waterfall::recolour(float noise, float contrast, float brighter) {
    const auto stops = waterfall_colours();
    std::array<uint8_t, 256 * 4> table;
    for (int i = 0; i < 256; ++i) {
        const float at = std::clamp((noise + (float(i) - noise) * contrast + brighter) / 255, 0.f, 1.f);
        size_t next = 1;
        while (next + 1 < stops.size() && stops[next].at < at) ++next;
        const auto a = to_gl(stops[next - 1].colour), b = to_gl(stops[next].colour);
        const float share =
            std::clamp((at - stops[next - 1].at) / (stops[next].at - stops[next - 1].at), 0.f, 1.f);
        for (size_t c = 0; c < 4; ++c)
            table[size_t(i) * 4 + c] = uint8_t((a[c] + (b[c] - a[c]) * share) * 255 + .5f);
    }
    glBindTexture(GL_TEXTURE_2D, palette_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 256, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, table.data());
}

void Waterfall::start(int lines_a_row) {
    lines_a_row_ = lines_a_row;
    lines_ = 0;
    std::fill(ring_.begin(), ring_.end(), Row());
    std::fill(strongest_.begin(), strongest_.end(), 0);
}

void Waterfall::next_row() {
    newest_ = (newest_ + rows_ - 1) % rows_;
    lines_ = 0;
    std::fill(strongest_.begin(), strongest_.end(), 0);
}

void Waterfall::add(const std::vector<uint8_t>& levels, const View& from, const View& shown) {
    if (lines_ == lines_a_row_) next_row();
    Row& row = ring_[size_t(newest_)];
    // Tuned while it was being made: what came before belongs somewhere else.
    if (lines_ && !(row.from == from)) std::fill(strongest_.begin(), strongest_.end(), 0);
    row = {from, shown};
    for (size_t i = 0; i < strongest_.size(); ++i) strongest_[i] = std::max(strongest_[i], levels[i]);
    glBindTexture(GL_TEXTURE_2D, rows_texture_);
    const auto put = [this](int at) {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, at, points_, 1, GL_LUMINANCE, GL_UNSIGNED_BYTE,
                        strongest_.data());
    };
    put(newest_);
    // While gliding a little of the next row shows above it, and that one has nothing in it yet.
    if (++lines_ == lines_a_row_) put((newest_ + rows_ - 1) % rows_);
}

void Waterfall::draw(const Place& place, Box box, const View& view, int back, Moves moves) {
    // Whole rows, and the newest only once it's complete.
    const int line = lines_ - back, into = ((line % lines_a_row_) + lines_a_row_) % lines_a_row_;
    const int top = newest_ + (into - line) / lines_a_row_ + 1;
    // Half a row at a time looks the same at every step. In smaller ones the noise would flicker, as it's
    // softer the further a row is from its own place.
    const float glide = !moves.smooth || lines_a_row_ == 1 ? 0 : into * 2 < lines_a_row_ ? .25f : .75f;

    // Rows received on the same frequency are one box. After tuning there are several, each moved to its own
    // place.
    corners_.clear();
    const float left = float(box.x), right = float(box.x + box.w);
    for (int from = 0; from < box.h;) {
        const Row& row = ring_[size_t((top + from) % rows_)];
        int to = from + 1;
        while (to < box.h && ring_[size_t((top + to) % rows_)] == row) ++to;
        const View& on = moves.with_dial || !row.shown.sane() ? view : row.shown;
        const double scale = box.w / on.span_hz;
        float x0 = float(box.x + box.w / 2. +
                         (row.from.centre_hz - row.from.span_hz / 2 - on.centre_hz) * scale),
              x1 = x0 + float(row.from.span_hz * scale);
        float u0 = 0, u1 = 1;
        if (row.from.span_hz > 0 && x1 > left && x0 < right) {
            const float per_pixel = 1 / (x1 - x0);
            if (x0 < left) u0 = (left - x0) * per_pixel, x0 = left;
            if (x1 > right) u1 = 1 - (x1 - right) * per_pixel, x1 = right;
            const float y0 = float(box.y + from), y1 = float(box.y + to);
            const float v0 = (float(top + from) - glide) / float(rows_),
                        v1 = (float(top + to) - glide) / float(rows_);
            corners_.insert(corners_.end(), {{x0, y0, u0, v0},
                                             {x1, y0, u1, v0},
                                             {x0, y1, u0, v1},
                                             {x0, y1, u0, v1},
                                             {x1, y0, u1, v0},
                                             {x1, y1, u1, v1}});
        }
        from = to;
    }
    if (corners_.empty()) return;

    const Program& program = theme().one_bit ? dots_ : shades_;
    glUseProgram(program.id);
    glUniformMatrix3fv(program.place, 1, GL_FALSE, place.data());
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, pattern_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, palette_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, rows_texture_);
    if (std::exchange(smooth_, moves.smooth) != moves.smooth)
        for (const GLenum when : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER})
            glTexParameteri(GL_TEXTURE_2D, when, moves.smooth ? GL_LINEAR : GL_NEAREST);
    glBindBuffer(GL_ARRAY_BUFFER, buffer_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(corners_.size() * sizeof corners_[0]), corners_.data(),
                 GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, nullptr);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(corners_.size()));
}
}  // namespace ox
