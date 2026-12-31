// A window on a computer, to work on the screen without a radio. docs/display.md lists its keys.
#include <SDL2/SDL.h>

#include <stdexcept>

#include "window.hpp"

namespace ox {
namespace {
Key key_for(const SDL_Keysym& pressed) {
    if (pressed.mod & KMOD_ALT) switch (pressed.scancode) {
            case SDL_SCANCODE_A:
                return Key::am;
            case SDL_SCANCODE_C:
                return Key::cw;
            case SDL_SCANCODE_S:
                return Key::ssb;
            case SDL_SCANCODE_V:
                return Key::ab;
            case SDL_SCANCODE_T:
                return Key::atu;
            case SDL_SCANCODE_F:
                return Key::fst;
            case SDL_SCANCODE_K:
                return Key::volume;
            default:
                break;
        }
    switch (pressed.scancode) {
        case SDL_SCANCODE_F1:
            return Key::f1;
        case SDL_SCANCODE_F2:
            return Key::f2;
        case SDL_SCANCODE_F3:
            return Key::f3;
        case SDL_SCANCODE_F4:
            return Key::f4;
        case SDL_SCANCODE_F5:
            return Key::f5;
        case SDL_SCANCODE_F6:
            return Key::gen;
        case SDL_SCANCODE_F7:
            return Key::app;
        case SDL_SCANCODE_F8:
            return Key::key;
        case SDL_SCANCODE_F9:
            return Key::msg;
        case SDL_SCANCODE_F10:
            return Key::dfn;
        case SDL_SCANCODE_F11:
            return Key::dfl;
        case SDL_SCANCODE_PAGEUP:
            return Key::band_up;
        case SDL_SCANCODE_PAGEDOWN:
            return Key::band_down;
        case SDL_SCANCODE_RCTRL:
            return Key::talk;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER:
            return Key::enter;
        case SDL_SCANCODE_ESCAPE:
            return Key::escape;
        case SDL_SCANCODE_BACKSPACE:
            return Key::erase;
        case SDL_SCANCODE_UP:
            return Key::up;
        case SDL_SCANCODE_DOWN:
            return Key::down;
        case SDL_SCANCODE_LEFT:
            return Key::left;
        case SDL_SCANCODE_RIGHT:
            return Key::right;
        case SDL_SCANCODE_PRINTSCREEN:
            return Key::screenshot;
        default:
            return Key::none;
    }
}

class Computer : public Window {
public:
    Computer(Hands hands, std::function<void()> closed)
        : hands_(std::move(hands)), closed_(std::move(closed)) {
        if (SDL_Init(SDL_INIT_VIDEO)) stop();
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
        window_ = SDL_CreateWindow("OX62", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 800, 480,
                                   SDL_WINDOW_OPENGL);
        if (!window_ || !(context_ = SDL_GL_CreateContext(window_))) stop();
        SDL_GL_SetSwapInterval(1);
        SDL_StartTextInput();
        glViewport(0, 0, 800, 480);
    }
    ~Computer() override {
        SDL_GL_DeleteContext(context_);
        SDL_DestroyWindow(window_);
        SDL_Quit();
    }
    const Place& place() const override { return upright; }
    void show() override { SDL_GL_SwapWindow(window_); }

    void look_at_input() override {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) closed_();
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
                hands_.lost();
            if ((event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) && !event.key.repeat) {
                const Key key = key_for(event.key.keysym);
                if (key != Key::none) hands_.key(key, event.type == SDL_KEYDOWN);
            }
            if (event.type == SDL_TEXTINPUT && !(SDL_GetModState() & KMOD_ALT)) type(event.text.text);
            if (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP)
                hands_.key(Key::knob, event.type == SDL_MOUSEBUTTONDOWN);
            if (event.type == SDL_MOUSEWHEEL) {
                const int mod = SDL_GetModState();
                hands_.turn(mod & KMOD_SHIFT  ? Knob::volume
                            : mod & KMOD_CTRL ? Knob::outer
                            : mod & KMOD_ALT  ? Knob::inner
                                              : Knob::big,
                            event.wheel.y + event.wheel.x);
            }
        }
    }

private:
    void type(const char* text) {
        auto* letters = reinterpret_cast<Uint32*>(
            SDL_iconv_string("UCS-4-INTERNAL", "UTF-8", text, SDL_strlen(text) + 1));
        for (size_t i = 0; letters && letters[i]; ++i) hands_.type(letters[i]);
        SDL_free(letters);
    }
    [[noreturn]] static void stop() { throw std::runtime_error(std::string("No window: ") + SDL_GetError()); }

    Hands hands_;
    std::function<void()> closed_;
    SDL_Window* window_ = nullptr;
    SDL_GLContext context_ = nullptr;
};
}  // namespace

std::unique_ptr<Window> open_computer(Hands hands, std::function<void()> closed) {
    return std::make_unique<Computer>(std::move(hands), std::move(closed));
}
}  // namespace ox
