#pragma once
#include <memory>
#include <vector>

#include "gl.hpp"
#include "input.hpp"

namespace ox {
// Where the picture goes. Opening one also makes an OpenGL ES 2 context ready to use.
class Window {
public:
    virtual ~Window() = default;
    virtual const Place& place() const = 0;
    virtual bool ready() { return true; }  // the last picture is on the screen, so another can be made
    virtual void show() = 0;               // hands the new picture over
    virtual void look_at_input() {}        // a window on a computer also has the keys
    virtual void lights(int) {}            // 0 is dark, 100 is as bright as it goes
};

std::unique_ptr<Window> open_panel();  // the radio's own screen, through the kernel
std::unique_ptr<Window> open_computer(Hands hands, std::function<void()> closed);  // a window on a computer
std::unique_ptr<Window> open_file();  // no screen at all, for tests and pictures

// The picture as you look at it, 800 x 480 with red, green and blue for each dot. Call it before show().
std::vector<uint8_t> read_picture(const Window& window);
void save_png(const std::string& file, const std::vector<uint8_t>& picture);
}  // namespace ox
