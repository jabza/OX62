#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <png.h>

#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <vector>

#include "window.hpp"

namespace ox {
static constexpr int panel_width = 480, panel_height = 800;

namespace {
void need(bool good, const char* what) {
    if (good) return;
    fprintf(stderr, "%s failed, EGL error 0x%x\n", what, eglGetError());
    exit(1);
}

class File : public Window {
public:
    File() {
        const auto get =
            reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
        need(get, "eglGetPlatformDisplayEXT");
        display_ = get(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
        need(eglInitialize(display_, nullptr, nullptr), "eglInitialize");
        need(eglBindAPI(EGL_OPENGL_ES_API), "eglBindAPI");
        constexpr EGLint wanted[] = {EGL_SURFACE_TYPE, 0, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_NONE};
        EGLConfig config;
        EGLint found = 0;
        need(eglChooseConfig(display_, wanted, &config, 1, &found) && found, "eglChooseConfig");
        constexpr EGLint two[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
        context_ = eglCreateContext(display_, config, EGL_NO_CONTEXT, two);
        need(context_, "eglCreateContext");
        need(eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, context_), "eglMakeCurrent");

        GLuint frame = 0;
        glGenRenderbuffers(1, &colour_);
        glBindRenderbuffer(GL_RENDERBUFFER, colour_);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8_OES, panel_width, panel_height);
        glGenFramebuffers(1, &frame);
        glBindFramebuffer(GL_FRAMEBUFFER, frame);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, colour_);
        need(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE,
             "glFramebufferRenderbuffer");
        glViewport(0, 0, panel_width, panel_height);
    }
    ~File() override {
        eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        eglDestroyContext(display_, context_);
        eglTerminate(display_);
    }
    const Place& place() const override { return sideways; }
    void show() override { glFinish(); }

private:
    EGLDisplay display_;
    EGLContext context_;
    GLuint colour_ = 0;
};
}  // namespace

std::unique_ptr<Window> open_file() {
    return std::make_unique<File>();
}

std::vector<uint8_t> read_picture(const Window& window) {
    const bool turned = &window.place() == &sideways;
    const int w = turned ? panel_width : panel_height, h = turned ? panel_height : panel_width;
    std::vector<uint8_t> pixels(size_t(w * h * 4)), out(800 * 480 * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    for (int y = 0; y < 480; ++y)
        for (int x = 0; x < 800; ++x) {
            // OpenGL's first row is the bottom one. On the panel that is the left side of the screen.
            const int column = turned ? y : x, row = turned ? x : h - 1 - y;
            for (int c = 0; c < 3; ++c)
                out[size_t((y * 800 + x) * 3 + c)] = pixels[size_t((row * w + column) * 4 + c)];
        }
    return out;
}

void save_png(const std::string& file, const std::vector<uint8_t>& picture) {
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    image.width = 800;
    image.height = 480;
    image.format = PNG_FORMAT_RGB;
    // Under another name first, so that nobody ever finds half a picture.
    const std::string part = file + ".part";
    if (!png_image_write_to_file(&image, part.c_str(), 0, picture.data(), 0, nullptr) ||
        rename(part.c_str(), file.c_str()) != 0) {
        remove(part.c_str());
        throw std::runtime_error("Can't write " + file + " " + image.message);
    }
}
}  // namespace ox
