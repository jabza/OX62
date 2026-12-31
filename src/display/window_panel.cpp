// The radio's own screen. OpenGL draws into a buffer the display hardware can show, and one atomic commit
// swaps it in at the next start of a picture. So nothing is ever torn, and the kernel tells us when the swap
// has happened.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <drm_fourcc.h>
#include <fcntl.h>
#include <gbm.h>
#include <poll.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#include "window.hpp"

namespace ox {
namespace {
void need(bool good, const char* what) {
    if (good) return;
    fprintf(stderr, "%s failed: %s, EGL 0x%x\n", what, strerror(errno), eglGetError());
    exit(1);
}

uint32_t property(int fd, uint32_t object, uint32_t kind, const char* name, uint64_t* value = nullptr) {
    uint32_t found = 0;
    auto* all = drmModeObjectGetProperties(fd, object, kind);
    for (uint32_t i = 0; all && i < all->count_props && !found; ++i) {
        auto* one = drmModeGetProperty(fd, all->props[i]);
        if (!strcmp(one->name, name)) {
            found = one->prop_id;
            if (value) *value = all->prop_values[i];
        }
        drmModeFreeProperty(one);
    }
    drmModeFreeObjectProperties(all);
    need(found, name);
    return found;
}

class Panel : public Window {
public:
    Panel() {
        find_screen();
        gbm_ = gbm_create_device(fd_);
        need(gbm_, "gbm_create_device");
        surface_ = gbm_surface_create(gbm_, mode_.hdisplay, mode_.vdisplay, GBM_FORMAT_XRGB8888,
                                      GBM_BO_USE_SCANOUT | GBM_BO_USE_RENDERING);
        need(surface_, "gbm_surface_create");

        const auto get =
            reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
        const auto make = reinterpret_cast<PFNEGLCREATEPLATFORMWINDOWSURFACEEXTPROC>(
            eglGetProcAddress("eglCreatePlatformWindowSurfaceEXT"));
        need(get && make, "eglGetPlatformDisplayEXT");
        display_ = get(EGL_PLATFORM_GBM_KHR, gbm_, nullptr);
        need(eglInitialize(display_, nullptr, nullptr), "eglInitialize");
        need(eglBindAPI(EGL_OPENGL_ES_API), "eglBindAPI");
        constexpr EGLint wanted[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
                                     EGL_NONE};  // a window is EGL's default
        EGLConfig configs[64], config = nullptr;
        EGLint found = 0;
        need(eglChooseConfig(display_, wanted, configs, 64, &found), "eglChooseConfig");
        for (EGLint i = 0; i < found && !config; ++i) {
            EGLint format = 0;
            eglGetConfigAttrib(display_, configs[i], EGL_NATIVE_VISUAL_ID, &format);
            if (format == GBM_FORMAT_XRGB8888) config = configs[i];
        }
        need(config, "finding XRGB8888");
        constexpr EGLint two[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
        context_ = eglCreateContext(display_, config, EGL_NO_CONTEXT, two);
        need(context_, "eglCreateContext");
        window_ = make(display_, config, surface_, nullptr);
        need(window_, "eglCreatePlatformWindowSurfaceEXT");
        need(eglMakeCurrent(display_, window_, window_, context_), "eglMakeCurrent");
        glViewport(0, 0, mode_.hdisplay, mode_.vdisplay);
    }

    ~Panel() override {
        while (!ready()) usleep(1000);
        eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        eglDestroySurface(display_, window_);
        eglDestroyContext(display_, context_);
        eglTerminate(display_);
        gbm_surface_destroy(surface_);
        gbm_device_destroy(gbm_);
        close(fd_);
    }

    // The light behind the screen. 0 is dark, and the picture goes on.
    void lights(int percent) override {
        std::error_code gone;
        for (const auto& one : std::filesystem::directory_iterator("/sys/class/backlight", gone)) {
            int most = 100;
            std::ifstream(one.path() / "max_brightness") >> most;
            std::ofstream(one.path() / "brightness") << (percent * most + 50) / 100;
        }
    }

    const Place& place() const override { return mode_.hdisplay < mode_.vdisplay ? sideways : upright; }

    bool ready() override {
        pollfd news{fd_, POLLIN, 0};
        if (next_ && poll(&news, 1, 0) > 0) {
            drmEventContext events{};
            events.version = 3;
            events.page_flip_handler2 = [](int, unsigned, unsigned, unsigned, unsigned, void* self) {
                static_cast<Panel*>(self)->flipped();
            };
            need(drmHandleEvent(fd_, &events) == 0, "drmHandleEvent");
        }
        return !next_;
    }

    void show() override {
        need(eglSwapBuffers(display_, window_), "eglSwapBuffers");
        next_ = gbm_surface_lock_front_buffer(surface_);
        need(next_, "gbm_surface_lock_front_buffer");

        auto* request = drmModeAtomicAlloc();
        uint32_t flags = DRM_MODE_PAGE_FLIP_EVENT | DRM_MODE_ATOMIC_NONBLOCK;
        if (!shown_) {
            uint32_t blob = 0;
            need(drmModeCreatePropertyBlob(fd_, &mode_, sizeof mode_, &blob) == 0,
                 "drmModeCreatePropertyBlob");
            drmModeAtomicAddProperty(request, connector_,
                                     property(fd_, connector_, DRM_MODE_OBJECT_CONNECTOR, "CRTC_ID"), crtc_);
            drmModeAtomicAddProperty(request, crtc_, property(fd_, crtc_, DRM_MODE_OBJECT_CRTC, "MODE_ID"),
                                     blob);
            drmModeAtomicAddProperty(request, crtc_, property(fd_, crtc_, DRM_MODE_OBJECT_CRTC, "ACTIVE"), 1);
            const auto set = [&](const char* name, uint64_t value) {
                drmModeAtomicAddProperty(request, plane_, property(fd_, plane_, DRM_MODE_OBJECT_PLANE, name),
                                         value);
            };
            set("CRTC_ID", crtc_);
            set("SRC_X", 0), set("SRC_Y", 0), set("CRTC_X", 0), set("CRTC_Y", 0);
            set("SRC_W", uint64_t(mode_.hdisplay) << 16), set("SRC_H", uint64_t(mode_.vdisplay) << 16);
            set("CRTC_W", mode_.hdisplay), set("CRTC_H", mode_.vdisplay);
            flags |= DRM_MODE_ATOMIC_ALLOW_MODESET;
        }
        drmModeAtomicAddProperty(request, plane_, picture_property_, frame_of(next_));
        need(drmModeAtomicCommit(fd_, request, flags, this) == 0, "drmModeAtomicCommit");
        drmModeAtomicFree(request);
    }

private:
    // On the radio the panel and the graphics chip are two devices. This opens the one with the panel, and
    // Mesa finds the graphics chip that goes with it.
    void find_screen() {
        for (int i = 0; i < 8; ++i) {
            fd_ = open(("/dev/dri/card" + std::to_string(i)).c_str(), O_RDWR | O_CLOEXEC);
            if (fd_ < 0) continue;
            if (drmSetClientCap(fd_, DRM_CLIENT_CAP_ATOMIC, 1) == 0 && find_connector()) return;
            close(fd_);
        }
        need(false, "finding a screen");
    }

    bool find_connector() {
        auto* all = drmModeGetResources(fd_);
        for (int i = 0; all && i < all->count_connectors && !connector_; ++i) {
            auto* one = drmModeGetConnector(fd_, all->connectors[i]);
            if (one && one->connection == DRM_MODE_CONNECTED && one->count_modes) {
                mode_ = one->modes[0];
                for (int e = 0; e < one->count_encoders && !crtc_; ++e) {
                    auto* encoder = drmModeGetEncoder(fd_, one->encoders[e]);
                    for (int c = 0; encoder && c < all->count_crtcs && !crtc_; ++c)
                        if (encoder->possible_crtcs >> c & 1 && find_plane(uint32_t(c)))
                            crtc_ = all->crtcs[c];
                    drmModeFreeEncoder(encoder);
                }
                if (crtc_) connector_ = one->connector_id;
            }
            drmModeFreeConnector(one);
        }
        drmModeFreeResources(all);
        return connector_;
    }

    bool find_plane(uint32_t crtc_place) {
        auto* all = drmModeGetPlaneResources(fd_);
        plane_ = 0;
        for (uint32_t i = 0; all && i < all->count_planes && !plane_; ++i) {
            auto* one = drmModeGetPlane(fd_, all->planes[i]);
            uint64_t kind = 0;
            property(fd_, one->plane_id, DRM_MODE_OBJECT_PLANE, "type", &kind);
            if (kind == DRM_PLANE_TYPE_PRIMARY && one->possible_crtcs >> crtc_place & 1)
                plane_ = one->plane_id;
            drmModeFreePlane(one);
        }
        drmModeFreePlaneResources(all);
        if (plane_) picture_property_ = property(fd_, plane_, DRM_MODE_OBJECT_PLANE, "FB_ID");
        return plane_;
    }

    // The kernel's name for a buffer, made the first time the buffer comes by. There are three or four in
    // all.
    uint32_t frame_of(gbm_bo* bo) {
        struct Frame {
            int fd;
            uint32_t id;
        };
        if (const auto* known = static_cast<Frame*>(gbm_bo_get_user_data(bo))) return known->id;
        const uint32_t handles[4] = {gbm_bo_get_handle(bo).u32}, pitches[4] = {gbm_bo_get_stride(bo)},
                       offsets[4] = {};
        auto* frame = new Frame{fd_, 0};
        need(drmModeAddFB2(fd_, mode_.hdisplay, mode_.vdisplay, DRM_FORMAT_XRGB8888, handles, pitches,
                           offsets, &frame->id, 0) == 0,
             "drmModeAddFB2");
        gbm_bo_set_user_data(bo, frame, [](gbm_bo*, void* data) {
            auto* gone = static_cast<Frame*>(data);
            drmModeRmFB(gone->fd, gone->id);
            delete gone;
        });
        return frame->id;
    }

    void flipped() {
        if (shown_) gbm_surface_release_buffer(surface_, shown_);
        shown_ = next_;
        next_ = nullptr;
    }

    int fd_ = -1;
    drmModeModeInfo mode_{};
    uint32_t connector_ = 0, crtc_ = 0, plane_ = 0, picture_property_ = 0;
    gbm_device* gbm_;
    gbm_surface* surface_;
    gbm_bo *shown_ = nullptr, *next_ = nullptr;
    EGLDisplay display_;
    EGLContext context_;
    EGLSurface window_;
};
}  // namespace

std::unique_ptr<Window> open_panel() {
    return std::make_unique<Panel>();
}
}  // namespace ox
