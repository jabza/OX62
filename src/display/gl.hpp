#pragma once
// OpenGL ES 2 only: the graphics chip has nothing newer, so gl3.h must never be included.
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

#include <array>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include "theme.hpp"

namespace ox {
// Turns screen pixels (800 x 480, from the top left) into where they belong in the picture.
using Place = std::array<float, 9>;
extern const Place upright;   // a window on a PC
extern const Place sideways;  // the radio: the panel is 480 x 800 and turned a quarter

void check_gl(const char* where);  // stops the program on any OpenGL error

// The attributes get the numbers 0, 1, 2 ... in the order given.
GLuint make_program(const char* name, const char* vertex, const char* fragment,
                    std::initializer_list<const char*> attributes);
GLuint make_texture(GLint filter, GLint wrap);

std::array<float, 4> to_gl(Rgb colour, float opacity = 1);  // premultiplied

// Boxes, dots and lines of one colour each, all drawn in one go.
class Quads {
public:
    Quads();
    void box(float x, float y, float w, float h, Rgb colour, float opacity = 1);
    void dots(int x, int y, int w, int h, Rgb colour);  // one pixel in eight
    void line(float x0, float y0, float x1, float y1, Rgb colour, float opacity);
    void draw(const Place& place);

private:
    struct Corner {
        float x, y, u, v;
        std::array<uint8_t, 4> colour;
    };
    void add(const std::array<Corner, 4>& corners);

    std::vector<Corner> corners_;
    GLuint program_, sheet_, buffer_;
    GLint place_;
};
}  // namespace ox
