#include "gl.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ox {
// Columns of a 3 x 3 matrix. The panel's top left corner shows the screen's top right corner.
const Place upright = {2 / 800.f, 0, 0, 0, -2 / 480.f, 0, -1, 1, 1};
const Place sideways = {0, 2 / 800.f, 0, 2 / 480.f, 0, 0, -1, -1, 1};

void check_gl(const char* where) {
    if (const GLenum error = glGetError()) {
        fprintf(stderr, "OpenGL error 0x%04x at %s\n", error, where);
        exit(1);
    }
}

static GLuint compile(const char* name, GLenum kind, const char* text) {
    const GLuint shader = glCreateShader(kind);
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);
    GLint good = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &good);
    if (!good) {
        char log[2000] = "";
        glGetShaderInfoLog(shader, sizeof log, nullptr, log);
        fprintf(stderr, "%s doesn't compile:\n%s\n", name, log);
        exit(1);
    }
    return shader;
}

GLuint make_program(const char* name, const char* vertex, const char* fragment,
                    std::initializer_list<const char*> attributes) {
    const GLuint program = glCreateProgram();
    const GLuint parts[] = {compile(name, GL_VERTEX_SHADER, vertex),
                            compile(name, GL_FRAGMENT_SHADER, fragment)};
    for (const GLuint part : parts) {
        glAttachShader(program, part);
        glDeleteShader(part);
    }
    GLuint number = 0;
    for (const char* attribute : attributes) glBindAttribLocation(program, number++, attribute);
    glLinkProgram(program);
    GLint good = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &good);
    if (!good) {
        char log[2000] = "";
        glGetProgramInfoLog(program, sizeof log, nullptr, log);
        fprintf(stderr, "%s doesn't link:\n%s\n", name, log);
        exit(1);
    }
    return program;
}

GLuint make_texture(GLint filter, GLint wrap) {
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    return texture;
}

std::array<float, 4> to_gl(Rgb colour, float opacity) {
    const float scale = opacity / 255;
    return {float(colour >> 16 & 255) * scale, float(colour >> 8 & 255) * scale, float(colour & 255) * scale,
            opacity};
}

// A sheet with the dots on its left half and a solid ground for plain boxes on its right.
constexpr int dots_size = 64, sheet_w = 2 * dots_size, sheet_h = dots_size;
constexpr float solid_u = 1.5f * dots_size / sheet_w, solid_v = .5f;

Quads::Quads() {
    program_ = make_program("quads", R"(
        attribute vec4 spot;
        attribute vec4 tint;
        uniform mat3 place;
        varying vec2 at;
        varying vec4 colour;
        void main() {
            gl_Position = vec4((place * vec3(spot.xy, 1.0)).xy, 0.0, 1.0);
            at = spot.zw;
            colour = tint;
        })",
                            R"(
        precision mediump float;
        uniform sampler2D sheet;
        varying vec2 at;
        varying vec4 colour;
        void main() { gl_FragColor = colour * texture2D(sheet, at).a; })",
                            {"spot", "tint"});
    place_ = glGetUniformLocation(program_, "place");
    glGenBuffers(1, &buffer_);

    std::vector<uint8_t> sheet;
    for (int y = 0; y < sheet_h; ++y)
        for (int x = 0; x < sheet_w; ++x)
            sheet.push_back(x >= dots_size || (x % 4 == 0 && y % 4 == 0) || (x % 4 == 2 && y % 4 == 2) ? 255
                                                                                                       : 0);
    sheet_ = make_texture(GL_NEAREST, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, sheet_w, sheet_h, 0, GL_ALPHA, GL_UNSIGNED_BYTE, sheet.data());
}

void Quads::add(const std::array<Corner, 4>& c) {
    corners_.insert(corners_.end(), {c[0], c[1], c[2], c[2], c[1], c[3]});
}

static std::array<uint8_t, 4> bytes(Rgb colour, float opacity) {
    std::array<uint8_t, 4> out;
    const auto parts = to_gl(colour, opacity);
    for (int i = 0; i < 4; ++i) out[i] = uint8_t(parts[i] * 255 + .5f);
    return out;
}

void Quads::box(float x, float y, float w, float h, Rgb colour, float opacity) {
    const auto c = bytes(colour, opacity);
    constexpr float u = solid_u, v = solid_v;
    add({{{x, y, u, v, c}, {x + w, y, u, v, c}, {x, y + h, u, v, c}, {x + w, y + h, u, v, c}}});
}

void Quads::dots(int x, int y, int w, int h, Rgb colour) {
    const auto c = bytes(colour, 1);
    for (int top = y; top < y + h; top += dots_size)
        for (int left = x; left < x + w; left += dots_size) {
            const float x0 = float(left), x1 = float(std::min(left + dots_size, x + w)), y0 = float(top),
                        y1 = float(std::min(top + dots_size, y + h));
            const float u = (x1 - x0) / sheet_w, v = (y1 - y0) / sheet_h;
            add({{{x0, y0, 0, 0, c}, {x1, y0, u, 0, c}, {x0, y1, 0, v, c}, {x1, y1, u, v, c}}});
        }
}

void Quads::line(float x0, float y0, float x1, float y1, Rgb colour, float opacity) {
    const auto c = bytes(colour, opacity);
    constexpr float u = solid_u, v = solid_v;
    const float length = std::hypot(x1 - x0, y1 - y0);
    const float nx = (y0 - y1) / length / 2, ny = (x1 - x0) / length / 2;
    add({{{x0 + nx, y0 + ny, u, v, c},
          {x1 + nx, y1 + ny, u, v, c},
          {x0 - nx, y0 - ny, u, v, c},
          {x1 - nx, y1 - ny, u, v, c}}});
}

void Quads::draw(const Place& place) {
    if (corners_.empty()) return;
    glUseProgram(program_);
    glUniformMatrix3fv(place_, 1, GL_FALSE, place.data());
    glBindTexture(GL_TEXTURE_2D, sheet_);
    glBindBuffer(GL_ARRAY_BUFFER, buffer_);
    // glBufferData gives the driver a fresh buffer each time, so it never waits for the last use of this one.
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(corners_.size() * sizeof(Corner)), corners_.data(),
                 GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(Corner), nullptr);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Corner),
                          reinterpret_cast<void*>(offsetof(Corner, colour)));
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(corners_.size()));
    corners_.clear();
}
}  // namespace ox
