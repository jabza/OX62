// ox62-browser, the proof: WebKit with a screen of its own that is a piece of shared memory.
//   browser SOCKET [ADDRESS]
// Environment, for trying things: OX_BEATS pictures a second WebKit may make (default 30),
// OX_EARLY=1 let WebKit start the next picture while the last one waits for Display, OX_CPU=1 no
// OpenGL inside WebKit (only 2.54), OX_COMPOSE=1 WebKit puts the page together also without the chip's pictures, OX_CACHE=0 no page cache, OX_FEATURES=name,-name,
// OX_CA file with extra certificates, OX_SPATIAL=1 WebKit's own spatial navigation, OX_LOG=1.
#include <fcntl.h>
#include <glib-unix.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <wpe/webkit.h>
#include <wpe/wpe-platform.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <thread>

#include "door.hpp"

using namespace ox::web;

static double now() { return g_get_monotonic_time() / 1e6; }
static bool chatty = g_getenv("OX_LOG") != nullptr;
[[gnu::format(printf, 1, 2)]] static void log(const char *f, ...) {
    if (!chatty) return;
    va_list a;
    va_start(a, f);
    fprintf(stderr, "%.3f browser: ", now());
    vfprintf(stderr, f, a);
    fputc('\n', stderr);
    va_end(a);
}
template <class F> static void on(gpointer who, const char *what, F f) { g_signal_connect(who, what, G_CALLBACK(+f), nullptr); }
static std::string text_of(char *s) { std::string r = s ? s : ""; g_free(s); return r; }
template <class F> void later(int ms, F f) {
    auto *p = new F(std::move(f));
    g_timeout_add_full(G_PRIORITY_DEFAULT, ms, [](gpointer d) -> gboolean { (*static_cast<F *>(d))(); return G_SOURCE_REMOVE; }, p,
                       [](gpointer d) { delete static_cast<F *>(d); });
}

// ---- the socket ----------------------------------------------------------------------------------
struct Door {
    int fd = -1;
    unsigned char *memory = nullptr;
    std::uint32_t number = 0;
    bool free = true;       // the shared picture may be written
    int width = 0, height = 0;

    void send(const std::string &m, int file = -1) {
        // Browser may wait for Display; Display never for Browser.
        iovec iov{const_cast<char *>(m.data()), m.size()};
        alignas(cmsghdr) char ctl[CMSG_SPACE(sizeof(int))]{};
        msghdr h{};
        h.msg_iov = &iov, h.msg_iovlen = 1;
        if (file >= 0) {
            h.msg_control = ctl, h.msg_controllen = sizeof ctl;
            auto *c = CMSG_FIRSTHDR(&h);
            c->cmsg_level = SOL_SOCKET, c->cmsg_type = SCM_RIGHTS, c->cmsg_len = CMSG_LEN(sizeof(int));
            std::memcpy(CMSG_DATA(c), &file, sizeof(int));
        }
        if (sendmsg(fd, &h, MSG_NOSIGNAL) < 0) { log("Display is gone"); _exit(0); }
    }
};
static Door door;

// ---- WebKit's screen -------------------------------------------------------------------------------
typedef struct { WPEScreenSyncObserver parent; } OxBeat;
typedef struct { WPEScreenSyncObserverClass parent; } OxBeatClass;
G_DEFINE_TYPE(OxBeat, ox_beat, WPE_TYPE_SCREEN_SYNC_OBSERVER)
static struct {
    std::mutex lock;
    std::condition_variable change;
    bool on = false;
    int rate = 30;
    std::atomic<unsigned> beats{0};
} beat;
static void ox_beat_start(WPEScreenSyncObserver *o) {
    static std::once_flag once;
    std::call_once(once, [o] {
        std::thread([o] {
            auto next = std::chrono::steady_clock::now();
            for (;;) {
                {
                    std::unique_lock l(beat.lock);
                    if (!beat.on) { beat.change.wait(l, [] { return beat.on; }); next = std::chrono::steady_clock::now(); }
                }
                next += std::chrono::microseconds(1000000 / beat.rate);
                std::this_thread::sleep_until(next);
                ++beat.beats;
                WPE_SCREEN_SYNC_OBSERVER_GET_CLASS(o)->sync(o);
            }
        }).detach();
    });
    std::lock_guard l(beat.lock);
    beat.on = true;
    beat.change.notify_all();
}
static void ox_beat_stop(WPEScreenSyncObserver *) { std::lock_guard l(beat.lock); beat.on = false; }
static void ox_beat_init(OxBeat *) {}
static void ox_beat_class_init(OxBeatClass *c) { c->parent.start = ox_beat_start; c->parent.stop = ox_beat_stop; }

typedef struct { WPEScreen parent; WPEScreenSyncObserver *beat; } OxScreen;
typedef struct { WPEScreenClass parent; } OxScreenClass;
G_DEFINE_TYPE(OxScreen, ox_screen, WPE_TYPE_SCREEN)
static WPEScreenSyncObserver *ox_screen_beat(WPEScreen *s) { return WPE_SCREEN_SYNC_OBSERVER(reinterpret_cast<OxScreen *>(s)->beat); }
static void ox_screen_init(OxScreen *s) { s->beat = WPE_SCREEN_SYNC_OBSERVER(g_object_new(ox_beat_get_type(), nullptr)); }
static void ox_screen_class_init(OxScreenClass *c) { c->parent.get_sync_observer = ox_screen_beat; }

typedef struct { WPEToplevel parent; } OxTop;
typedef struct { WPEToplevelClass parent; } OxTopClass;
G_DEFINE_TYPE(OxTop, ox_top, WPE_TYPE_TOPLEVEL)
static OxScreen *the_screen;
static gboolean ox_top_resize(WPEToplevel *t, int w, int h) {
    wpe_toplevel_resized(t, w, h);
    wpe_toplevel_foreach_view(t, [](WPEToplevel *top, WPEView *v, gpointer) -> gboolean {
        int ww, hh;
        wpe_toplevel_get_size(top, &ww, &hh);
        wpe_view_resized(v, ww, hh);
        return FALSE;
    }, nullptr);
    return TRUE;
}
// A page that asks for the whole screen (a video's button) gets the page's part and no more.
static gboolean ox_top_full(WPEToplevel *t, gboolean full) {
    int s = wpe_toplevel_get_state(t);
    wpe_toplevel_state_changed(t, static_cast<WPEToplevelState>(full ? s | WPE_TOPLEVEL_STATE_FULLSCREEN : s & ~WPE_TOPLEVEL_STATE_FULLSCREEN));
    return TRUE;
}
static WPEScreen *ox_top_screen(WPEToplevel *) { return &the_screen->parent; }
static void ox_top_init(OxTop *) {}
static void ox_top_constructed(GObject *o) {
    G_OBJECT_CLASS(ox_top_parent_class)->constructed(o);
    wpe_toplevel_state_changed(WPE_TOPLEVEL(o), WPE_TOPLEVEL_STATE_ACTIVE);
}
static void ox_top_class_init(OxTopClass *c) {
    G_OBJECT_CLASS(c)->constructed = ox_top_constructed;
    c->parent.resize = ox_top_resize;
    c->parent.set_fullscreen = ox_top_full;
    c->parent.get_screen = ox_top_screen;
}

// The view: takes WebKit's finished pictures and puts their changed parts into the shared memory.
typedef struct { WPEView parent; WPEBuffer *waiting; std::vector<Rect> *owed; int last_w, last_h; } OxView;
static bool sheets; // the page is painted by the graphics chip, and its pictures go to Display without a copy
typedef struct { WPEViewClass parent; } OxViewClass;
G_DEFINE_TYPE(OxView, ox_view, WPE_TYPE_VIEW)
static bool early = g_getenv("OX_EARLY") != nullptr;
static unsigned long long copied;

static void show(OxView *v, WPEBuffer *b) {
    GError *e = nullptr;
    GBytes *pixels = nullptr;
    guint stride = 0;
    int w = wpe_buffer_get_width(b), h = wpe_buffer_get_height(b), on_sheet = 0;
    if (sheets && WPE_IS_BUFFER_DMA_BUF(b)) {
        on_sheet = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "sheet"));
        if (!on_sheet) {
            // WebKit paints on up to four by turns; after a change of size it makes new ones, and the numbers start over.
            static int last;
            on_sheet = last = last % most_sheets + 1;
            auto *d = WPE_BUFFER_DMA_BUF(b);
            g_object_set_data(G_OBJECT(b), "sheet", GINT_TO_POINTER(on_sheet));
            door.send(pack(Tell::sheet, Sheet{std::uint32_t(on_sheet), std::uint16_t(w), std::uint16_t(h), wpe_buffer_dma_buf_get_format(d), wpe_buffer_dma_buf_get_stride(d, 0), wpe_buffer_dma_buf_get_offset(d, 0), 0, wpe_buffer_dma_buf_get_modifier(d)}),
                      wpe_buffer_dma_buf_get_fd(d, 0));
            log("sheet %d: %d x %d, format %x, row %u, layout %llx", on_sheet, w, h, wpe_buffer_dma_buf_get_format(d), wpe_buffer_dma_buf_get_stride(d, 0), (unsigned long long)wpe_buffer_dma_buf_get_modifier(d));
        }
    } else if (WPE_IS_BUFFER_SHM(b)) {
        pixels = wpe_buffer_shm_get_data(WPE_BUFFER_SHM(b));
        stride = wpe_buffer_shm_get_stride(WPE_BUFFER_SHM(b));
    } else {
        pixels = wpe_buffer_import_to_pixels(b, &e);
        stride = w * 4;
    }
    if (!pixels && !on_sheet) { log("no pixels: %s", e ? e->message : "?"); g_clear_error(&e); return; }
    w = std::min(w, wide), h = std::min(h, high);
    std::vector<Rect> parts;
    if (w != v->last_w || h != v->last_h) v->owed->assign(1, {0, 0, std::uint16_t(w), std::uint16_t(h)});
    v->last_w = w, v->last_h = h;
    for (Rect r : *v->owed) {
        int x0 = std::min<int>(r.x, w), y0 = std::min<int>(r.y, h), x1 = std::min<int>(r.x + r.w, w), y1 = std::min<int>(r.y + r.h, h);
        if (x1 > x0 && y1 > y0) parts.push_back({std::uint16_t(x0), std::uint16_t(y0), std::uint16_t(x1 - x0), std::uint16_t(y1 - y0)});
    }
    v->owed->clear();
    if (parts.empty()) parts.push_back({0, 0, 1, 1});
    if (parts.size() > most_parts) {
        int x0 = w, y0 = h, x1 = 0, y1 = 0;
        for (auto &r : parts) x0 = std::min<int>(x0, r.x), y0 = std::min<int>(y0, r.y), x1 = std::max<int>(x1, r.x + r.w), y1 = std::max<int>(y1, r.y + r.h);
        parts.assign(1, {std::uint16_t(x0), std::uint16_t(y0), std::uint16_t(x1 - x0), std::uint16_t(y1 - y0)});
    }
    auto *from = on_sheet ? nullptr : static_cast<const unsigned char *>(g_bytes_get_data(pixels, nullptr));
    if (!on_sheet) for (auto &r : parts)
        for (int y = r.y; y < r.y + r.h; ++y) {
            std::memcpy(door.memory + y * row + r.x * 4, from + std::size_t(y) * stride + r.x * 4, r.w * 4);
            copied += r.w * 4;
        }
    Picture p{++door.number, std::uint16_t(w), std::uint16_t(h), std::uint16_t(parts.size()), std::uint16_t(on_sheet)};
    door.free = false;
    door.send(pack(Tell::picture, p, {reinterpret_cast<const char *>(parts.data()), parts.size() * sizeof(Rect)}));
}
static OxView *the_view;
static void hand_over(OxView *v) {
    if (!v->waiting || !door.free) return;
    WPEBuffer *b = v->waiting;
    v->waiting = nullptr;
    // Still of the size before a change: Display wouldn't take it, and the right one is on its way.
    if (wpe_buffer_get_width(b) != door.width || wpe_buffer_get_height(b) != door.height) {
        log("a picture of %d x %d left out", wpe_buffer_get_width(b), wpe_buffer_get_height(b));
        wpe_view_buffer_released(&v->parent, b);
        wpe_view_buffer_rendered(&v->parent, b);
        g_object_unref(b);
        return;
    }
    show(v, b);
    wpe_view_buffer_released(&v->parent, b);
    if (early) wpe_view_buffer_rendered(&v->parent, b), g_object_unref(b);
    else g_object_set_data_full(G_OBJECT(v), "shown", b, g_object_unref);
}
static void picture_taken(std::uint32_t) {
    door.free = true;
    OxView *v = the_view;
    if (!v) return;
    if (!early)
        if (auto *b = static_cast<WPEBuffer *>(g_object_steal_data(G_OBJECT(v), "shown"))) wpe_view_buffer_rendered(&v->parent, b), g_object_unref(b);
    hand_over(v);
}
static gboolean ox_view_render(WPEView *view, WPEBuffer *b, const WPERectangle *r, guint n, GError **) {
    auto *v = reinterpret_cast<OxView *>(view);
    if (v->waiting) { wpe_view_buffer_released(view, v->waiting); wpe_view_buffer_rendered(view, v->waiting); g_object_unref(v->waiting); }
    v->waiting = WPE_BUFFER(g_object_ref(b));
    if (g_getenv("OX_RECTS")) for (guint i = 0; i < std::max(n, 1u); ++i) n ? log("changed %d,%d %dx%d", r[i].x, r[i].y, r[i].width, r[i].height) : log("changed: all");
    if (!n) v->owed->push_back({0, 0, std::uint16_t(wpe_buffer_get_width(b)), std::uint16_t(wpe_buffer_get_height(b))});
    for (guint i = 0; i < n; ++i) {
        int x0 = std::max(0, r[i].x), y0 = std::max(0, r[i].y), x1 = r[i].x + r[i].width, y1 = r[i].y + r[i].height;
        if (x1 > x0 && y1 > y0) v->owed->push_back({std::uint16_t(x0), std::uint16_t(y0), std::uint16_t(x1 - x0), std::uint16_t(y1 - y0)});
    }
    the_view = v;
    hand_over(v);
    return TRUE;
}
static void ox_view_init(OxView *v) { v->owed = new std::vector<Rect>; }
static void ox_view_constructed(GObject *o) {
    G_OBJECT_CLASS(ox_view_parent_class)->constructed(o);
    on(o, "notify::toplevel", [](WPEView *v, GParamSpec *, gpointer) {
        auto *t = wpe_view_get_toplevel(v);
        if (!t) { wpe_view_unmap(v); return; }
        int w, h;
        wpe_toplevel_get_size(t, &w, &h);
        if (w && h) wpe_view_resized(v, w, h);
        wpe_view_map(v);
    });
}
static void ox_view_class_init(OxViewClass *c) {
    G_OBJECT_CLASS(c)->constructed = ox_view_constructed;
    c->parent.render_buffer = ox_view_render;
}

typedef struct { WPEDisplay parent; } OxDisplay;
typedef struct { WPEDisplayClass parent; } OxDisplayClass;
G_DEFINE_TYPE(OxDisplay, ox_display, WPE_TYPE_DISPLAY)
static void ox_display_init(OxDisplay *) {}
static void ox_display_class_init(OxDisplayClass *c) {
    c->parent.connect = [](WPEDisplay *, GError **) -> gboolean { return TRUE; };
    c->parent.create_view = [](WPEDisplay *d) { return WPE_VIEW(g_object_new(ox_view_get_type(), "display", d, nullptr)); };
    c->parent.create_toplevel = [](WPEDisplay *d, guint) { return WPE_TOPLEVEL(g_object_new(ox_top_get_type(), "display", d, nullptr)); };
    c->parent.get_n_screens = [](WPEDisplay *) -> guint { return 1; };
    c->parent.get_screen = [](WPEDisplay *, guint i) -> WPEScreen * { return i ? nullptr : &the_screen->parent; };
    c->parent.get_egl_display = [](WPEDisplay *, GError **e) -> gpointer {
        g_set_error_literal(e, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "this program never draws");
        return nullptr;
    };
    // The page's own process opens the chip by this name; this program never does.
    static WPEDRMDevice *chip = sheets ? wpe_drm_device_new("/dev/dri/renderD128", "/dev/dri/renderD128") : nullptr;
    if (!chip) return;
    c->parent.get_drm_device = [](WPEDisplay *) { return chip; };
    c->parent.get_preferred_buffer_formats = [](WPEDisplay *) {
        auto *b = wpe_buffer_formats_builder_new(chip);
        wpe_buffer_formats_builder_append_group(b, chip, WPE_BUFFER_FORMAT_USAGE_RENDERING);
        // Only the Mali's own layout: with the plain one in the list too WebKit takes that, and the chip reads it more slowly.
        for (auto f : {format_xr24, format_ar24}) wpe_buffer_formats_builder_append_format(b, f, layout_mali);
        return wpe_buffer_formats_builder_end(b);
    };
}

// ---- the page --------------------------------------------------------------------------------------
static WebKitWebView *web;
static WPEView *view;
static std::string links_script, secret;
static bool loading, secure, typing;
static int page_top, page_all;

static void tell_page() {
    std::string title = plain(webkit_web_view_get_title(web) ? webkit_web_view_get_title(web) : "", 200);
    std::string uri = plain(webkit_web_view_get_uri(web) ? webkit_web_view_get_uri(web) : "", 1000);
    Page p{loading, secure, webkit_web_view_can_go_back(web) != 0, webkit_web_view_can_go_forward(web) != 0, typing,
           webkit_web_view_is_playing_audio(web) != 0, std::uint8_t(title.size()), 0, std::uint16_t(std::clamp(page_top, 0, 65535)), std::uint16_t(std::clamp(page_all, 0, 65535))};
    door.send(pack(Tell::page, p, title + uri));
}
static void note(std::string_view s) { door.send(pack(Tell::note, plain(s, 200))); }

// Questions a page asks: Display draws them, the answer comes back by number.
struct Question { std::function<void(int, const std::string &)> done; };
static std::map<std::uint32_t, Question> questions;
static int in_a_row; // asked by this page without the person doing anything else
static std::uint32_t question_number;
static void ask(About about, std::vector<std::string> words, int count, int chosen, Rect at, std::function<void(int, const std::string &)> done) {
    std::string all;
    for (auto &w : words) {
        std::string t = plain(w, 200);
        if (all.size() + t.size() > 3900) break;
        all += t, all += '\0';
    }
    // More than three without the person doing anything in between: a page that wants to keep them. Put away unseen.
    if (++in_a_row > 3) { log("question put away"); later(1, [done] { done(-1, ""); }); return; } // not at once: WebKit is still in the middle of asking
    Ask a{++question_number, about, 0, std::uint8_t(std::min(count, 255)), std::uint8_t(std::clamp(chosen, 0, 255)), at};
    questions[a.number] = {std::move(done)};
    door.send(pack(Tell::ask, a, all));
}

// The script's part: everything about links is asked of it by name, in its own world.
static void script(const std::string &call, std::function<void(JSCValue *)> done = {}) {
    using D = std::function<void(JSCValue *)>;
    webkit_web_view_evaluate_javascript(web, call.c_str(), -1, "ox", nullptr, nullptr, [](GObject *o, GAsyncResult *r, gpointer d) {
        GError *e = nullptr;
        JSCValue *v = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(o), r, &e);
        auto *f = static_cast<D *>(d);
        if (!v) log("script: %s", e->message), g_clear_error(&e);
        else { if (*f) (*f)(v); g_object_unref(v); }
        delete f;
    }, new D(std::move(done)));
}

static double pointer_x = 400, pointer_y = 200;
static guint32 stamp() { return g_get_monotonic_time() / 1000; }
static void mouse(WPEEventType t, double x, double y, int button = 0, int count = 0) {
    WPEEvent *e = button ? wpe_event_pointer_button_new(t, view, WPE_INPUT_SOURCE_MOUSE, stamp(), WPEModifiers(0), button, x, y, count)
                         : wpe_event_pointer_move_new(t, view, WPE_INPUT_SOURCE_MOUSE, stamp(), WPEModifiers(0), x, y, x - pointer_x, y - pointer_y);
    pointer_x = x, pointer_y = y;
    wpe_view_event(view, e);
    wpe_event_unref(e);
}
static void click(double x, double y) {
    mouse(WPE_EVENT_POINTER_MOVE, x, y);
    mouse(WPE_EVENT_POINTER_DOWN, x, y, 1, 1);
    mouse(WPE_EVENT_POINTER_UP, x, y, 1, 0);
}
static void key(bool down, guint code, guint symbol, guint mods) {
    WPEEvent *e = wpe_event_keyboard_new(down ? WPE_EVENT_KEYBOARD_KEY_DOWN : WPE_EVENT_KEYBOARD_KEY_UP, view, WPE_INPUT_SOURCE_KEYBOARD, stamp(), WPEModifiers(mods), code, symbol);
    wpe_view_event(view, e);
    wpe_event_unref(e);
}

// Scrolling: every click of the big knob adds to where the page should be, and the page gets there
// in 200 ms, fast first and slow at the end, like Display's own lists. Sent as a wheel's exact
// steps, so WebKit's scrolling thread does the work and a busy page doesn't hold it up.
static struct { double from = 0, to = 0, at = 0, start = 0; guint timer = 0; } glide;
static double glide_ms = g_getenv("OX_GLIDE") ? atof(g_getenv("OX_GLIDE")) : 200;
static void wheel(double dy, bool stop = false) {
    WPEEvent *e = wpe_event_scroll_new(view, WPE_INPUT_SOURCE_MOUSE, stamp(), WPEModifiers(0), 0, -dy / 2.5 /* WebKit makes 2.5 of 1 for a mouse */, TRUE, stop, pointer_x, pointer_y);
    wpe_view_event(view, e);
    wpe_event_unref(e);
}
static void scroll(double dy) {
    if (glide_ms <= 0) { wheel(dy); return; }
    glide.from = glide.timer ? glide.at : 0;
    glide.to = (glide.timer ? glide.to : 0) + dy;
    if (!glide.timer) glide.at = 0;
    glide.start = now();
    auto step = +[](gpointer) -> gboolean {
        double t = std::min(1.0, (now() - glide.start) * 1000 / glide_ms), k = 1 - (1 - t) * (1 - t) * (1 - t);
        double at = std::round(glide.from + (glide.to - glide.from) * k);
        if (at != glide.at) wheel(at - glide.at);
        glide.at = at;
        if (t < 1) return G_SOURCE_CONTINUE;
        glide.timer = 0;
        return G_SOURCE_REMOVE;
    };
    if (!glide.timer) { glide.timer = g_timeout_add(1000 / beat.rate, step, nullptr); glide.start -= 1.0 / beat.rate; step(nullptr); }
}

// The outer ring: shows where it would go, and goes when it has rested for 0.6 s.
static void leave(std::function<void()> how);
static struct { int place = 0; guint timer = 0; } peek;
static void turn_history(int clicks) {
    auto *list = webkit_web_view_get_back_forward_list(web);
    int before = int(g_list_length(webkit_back_forward_list_get_back_list(list))), after = int(g_list_length(webkit_back_forward_list_get_forward_list(list)));
    if (!before && !after) return;
    peek.place = std::clamp(peek.place + clicks, -before, after);
    auto *item = webkit_back_forward_list_get_nth_item(list, peek.place);
    if (!item) return;
    const char *t = webkit_back_forward_list_item_get_title(item);
    std::string title = plain(t && *t ? t : webkit_back_forward_list_item_get_uri(item), 200);
    door.send(pack(Tell::peek, Peek{std::int16_t(peek.place), std::int16_t(before), std::int16_t(after), 0}, title));
    if (peek.timer) g_source_remove(peek.timer);
    peek.timer = g_timeout_add(600, [](gpointer) -> gboolean {
        peek.timer = 0;
        if (peek.place)
            if (auto *i = webkit_back_forward_list_get_nth_item(webkit_web_view_get_back_forward_list(web), peek.place)) leave([i = static_cast<WebKitBackForwardListItem *>(g_object_ref(i))] { webkit_web_view_go_to_back_forward_list_item(web, i); }); // (keeps the item: a few bytes a time, only in this proof)
        peek.place = 0;
        door.send(pack(Tell::peek, Peek{}));
        return G_SOURCE_REMOVE;
    }, nullptr);
}

static bool spatial = g_getenv("OX_SPATIAL") != nullptr;
static bool by_tab = !g_strcmp0(g_getenv("OX_WAY"), "tab"), probing = g_getenv("OX_PROBE") != nullptr; // only to compare the ways
static void turn(int knob, int clicks) {
    in_a_row = 0;
    if (knob == 0) {
        scroll(clicks * 48.0);
        for (double t : {30.0, glide_ms + 60}) later(int(t), [] { script("ox.where()", [](JSCValue *) {}); });
    } else if (knob == 1) {
        if (spatial) {
            guint sym = clicks > 0 ? 0xff54 : 0xff52; // Down, Up
            for (int i = 0; i < std::abs(clicks); ++i) key(true, 0, sym, 0), key(false, 0, sym, 0);
        } else if (by_tab) {
            for (int i = 0; i < std::abs(clicks); ++i) key(true, 23, 0xff09, clicks < 0), key(false, 23, 0xff09, clicks < 0);
        } else script("ox.step(" + std::to_string(clicks) + ")", [](JSCValue *v) { log("link: %s", text_of(jsc_value_to_json(v, 0)).c_str()); });
        if (probing) later(150, [] { script(spatial || by_tab ? "ox.probe(0)" : "ox.probe(1)", [](JSCValue *v) { log("focus: %s", text_of(jsc_value_to_json(v, 0)).c_str()); }); });
    } else turn_history(clicks);
}
static void push(int what, bool down) {
    if (what != 1 || !down) return;
    in_a_row = 0;
    if (spatial) { key(true, 36, 0xff0d, 0), key(false, 36, 0xff0d, 0); return; }
    script("ox.press()", [](JSCValue *v) {
        if (!jsc_value_is_object(v)) return;
        auto num = [v](const char *n) { JSCValue *p = jsc_value_object_get_property(v, n); double d = jsc_value_to_double(p); g_object_unref(p); return d; };
        double x = num("x"), y = num("y");
        log("press at %.0f, %.0f", x, y);
        click(x, y);
    });
}

// A page that hangs would keep the person: whatever leads away from it ends its process first. `leaving`
// says what to do again when it turns out to hang only after we asked it to go.
static std::function<void()> leaving;
static void leave(std::function<void()> how) {
    in_a_row = 100; // nothing it still asks is worth showing
    for (auto old = std::move(questions); auto &q : old) q.second.done(-1, "");
    if (!webkit_web_view_get_is_web_process_responsive(web)) log("ending the page that hangs"), webkit_web_view_terminate_web_process(web);
    leaving = how;
    how();
    // One that asks without end counts as answering, so also look whether it begins to go at all.
    static guint watch;
    if (watch) g_source_remove(watch);
    watch = g_timeout_add(4000, [](gpointer) -> gboolean {
        watch = 0;
        if (leaving && !loading) { log("ending the page that won't go"); webkit_web_view_terminate_web_process(web); auto again = leaving; again(); }
        return G_SOURCE_REMOVE;
    }, nullptr);
}
static void go(std::string s) {
    s = plain(s, 2000);
    if (s.find("://") == std::string::npos && s.rfind("about:", 0) != 0 && s.rfind("data:", 0) != 0) s = "https://" + s;
    leave([s] { webkit_web_view_load_uri(web, s.c_str()); });
}
static void act(Do what) {
    double z = webkit_web_view_get_zoom_level(web);
    auto *f = webkit_web_view_get_find_controller(web);
    switch (what) {
    case Do::back: leave([] { webkit_web_view_go_back(web); }); break;
    case Do::forward: leave([] { webkit_web_view_go_forward(web); }); break;
    case Do::reload: leave([] { webkit_web_view_reload(web); }); break;
    case Do::stop: webkit_web_view_stop_loading(web); break;
    case Do::bigger: webkit_web_view_set_zoom_level(web, std::min(3.0, z * 1.1)); break;
    case Do::smaller: webkit_web_view_set_zoom_level(web, std::max(0.5, z / 1.1)); break;
    case Do::plain: webkit_web_view_set_zoom_level(web, 1); break;
    case Do::next: webkit_find_controller_search_next(f); break;
    case Do::previous: webkit_find_controller_search_previous(f); break;
    case Do::page_down: scroll(door.height * 0.85); break;
    case Do::page_up: scroll(-door.height * 0.85); break;
    }
}

static WPEToplevel *top;
static void resize(int w, int h) {
    door.width = w, door.height = h;
    pointer_x = w / 2, pointer_y = h / 2;
    wpe_toplevel_resize(top, w, h);
}

static gboolean hear(gint fd, GIOCondition c, gpointer) {
    char buf[longest];
    ssize_t n = recv(fd, buf, sizeof buf, 0);
    if (n <= 0 || (c & G_IO_HUP)) { log("Display is gone"); _exit(0); }
    auto m = unpack({buf, std::size_t(n)});
    if (!m) return TRUE;
    std::string_view b = m->body;
    switch (static_cast<Say>(m->what)) {
    case Say::taken: if (auto x = take<Number>(b)) picture_taken(x->number); break;
    case Say::size: if (auto x = take<Size>(b)) resize(x->width, x->height); break;
    case Say::seen: if (auto x = take<Number>(b)) wpe_view_set_visible(view, x->number != 0); break;
    case Say::turn: if (auto x = take<Turn>(b)) turn(x->knob, x->clicks); break;
    case Say::push: if (auto x = take<Push>(b)) push(x->what, x->down); break;
    case Say::key: if (auto x = take<Key>(b)) key(x->down, x->code, x->symbol, x->mods); break;
    case Say::text: {
        std::string t(b); // ends with a 0, which the message doesn't
        if (!g_utf8_validate(t.c_str(), -1, nullptr)) break;
        for (const char *s = t.c_str(); *s; s = g_utf8_next_char(s)) {
            guint sym = wpe_unicode_to_keyval(g_utf8_get_char(s));
            key(true, 0, sym, 0), key(false, 0, sym, 0);
        }
        break;
    }
    case Say::go: go(std::string(b)); break;
    case Say::find: {
        auto *f = webkit_web_view_get_find_controller(web);
        if (b.empty()) webkit_find_controller_search_finish(f);
        else webkit_find_controller_search(f, plain(b, 200).c_str(), WEBKIT_FIND_OPTIONS_CASE_INSENSITIVE | WEBKIT_FIND_OPTIONS_WRAP_AROUND, 1000);
        break;
    }
    case Say::act: if (auto x = take<Act>(b)) act(x->what); break;
    case Say::answer:
        if (auto x = take<Answer>(b))
            if (auto q = questions.find(x->number); q != questions.end()) {
                auto done = std::move(q->second.done);
                questions.erase(q);
                done(x->choice, std::string(b));
            }
        break;
    default: break;
    }
    return TRUE;
}

// ---- what pages do besides showing themselves ----------------------------------------------------------
static void connect_signals() {
    on(web, "load-changed", [](WebKitWebView *, WebKitLoadEvent e, gpointer) {
        loading = e != WEBKIT_LOAD_FINISHED;
        if (e == WEBKIT_LOAD_COMMITTED) {
            typing = false, leaving = nullptr, in_a_row = 0;
            GTlsCertificate *cert;
            GTlsCertificateFlags wrong;
            secure = webkit_web_view_get_tls_info(web, &cert, &wrong) && !wrong;
        }
        log("load %d %s", int(e), webkit_web_view_get_uri(web));
        tell_page();
    });
    on(web, "notify::title", [](WebKitWebView *, GParamSpec *, gpointer) { tell_page(); });
    on(web, "load-failed", [](WebKitWebView *, WebKitLoadEvent, char *uri, GError *e, gpointer) -> gboolean { log("failed %s: %s", uri, e->message); note(e->message); return FALSE; });
    on(web, "web-process-terminated", [](WebKitWebView *, WebKitWebProcessTerminationReason r, gpointer) {
        log("the page's process ended: %s", r == WEBKIT_WEB_PROCESS_CRASHED ? "crashed" : r == WEBKIT_WEB_PROCESS_EXCEEDED_MEMORY_LIMIT ? "too much memory" : "stopped by us");
        if (r != WEBKIT_WEB_PROCESS_TERMINATED_BY_API) note(r == WEBKIT_WEB_PROCESS_EXCEEDED_MEMORY_LIMIT ? "This page needs more memory than the radio can give it." : "This page stopped. Reload it to try again.");
    });
    on(web, "notify::is-web-process-responsive", [](WebKitWebView *w, GParamSpec *, gpointer) {
        bool fine = webkit_web_view_get_is_web_process_responsive(w);
        log("page answers: %d", fine);
        if (fine) return;
        if (leaving) { log("ending the page that hangs"); webkit_web_view_terminate_web_process(web); auto again = leaving; again(); }
        else note("This page isn't answering.");
    });
    // A new window: there is only one, so it opens in place of this page.
    on(web, "create", [](WebKitWebView *w, WebKitNavigationAction *a, gpointer) -> WebKitWebView * {
        const char *u = webkit_uri_request_get_uri(webkit_navigation_action_get_request(a));
        log("new window %s, by hand: %d", u, webkit_navigation_action_is_user_gesture(a));
        if (u && *u && webkit_navigation_action_is_user_gesture(a)) webkit_web_view_load_uri(w, u);
        return nullptr;
    });
    on(web, "decide-policy", [](WebKitWebView *w, WebKitPolicyDecision *d, WebKitPolicyDecisionType t, gpointer) -> gboolean {
        if (t == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) {
            auto *a = webkit_navigation_policy_decision_get_navigation_action(WEBKIT_NAVIGATION_POLICY_DECISION(d));
            log("link for a new window: %s", webkit_uri_request_get_uri(webkit_navigation_action_get_request(a)));
            webkit_policy_decision_ignore(d);
            if (webkit_navigation_action_is_user_gesture(a)) webkit_web_view_load_request(w, webkit_navigation_action_get_request(a));
            return TRUE;
        }
        if (t == WEBKIT_POLICY_DECISION_TYPE_RESPONSE) {
            auto *r = WEBKIT_RESPONSE_POLICY_DECISION(d);
            if (!webkit_response_policy_decision_is_mime_type_supported(r)) {
                log("a file: %s", webkit_uri_response_get_mime_type(webkit_response_policy_decision_get_response(r)));
                webkit_policy_decision_download(d);
                return TRUE;
            }
        }
        return FALSE;
    });
    on(web, "permission-request", [](WebKitWebView *, WebKitPermissionRequest *r, gpointer) -> gboolean { log("no: %s", G_OBJECT_TYPE_NAME(r)); webkit_permission_request_deny(r); return TRUE; });
    on(web, "script-dialog", [](WebKitWebView *, WebKitScriptDialog *d, gpointer) -> gboolean {
        auto kind = webkit_script_dialog_get_dialog_type(d);
        webkit_script_dialog_ref(d);
        About a = kind == WEBKIT_SCRIPT_DIALOG_ALERT ? About::tell : kind == WEBKIT_SCRIPT_DIALOG_PROMPT ? About::words : About::yesno;
        std::vector<std::string> w{webkit_script_dialog_get_message(d) ? webkit_script_dialog_get_message(d) : ""};
        if (kind == WEBKIT_SCRIPT_DIALOG_PROMPT) w.push_back(webkit_script_dialog_prompt_get_default_text(d) ? webkit_script_dialog_prompt_get_default_text(d) : "");
        ask(a, w, 0, 0, {}, [d, kind](int choice, const std::string &t) {
            if (kind == WEBKIT_SCRIPT_DIALOG_PROMPT && choice >= 0) webkit_script_dialog_prompt_set_text(d, t.c_str());
            if (kind == WEBKIT_SCRIPT_DIALOG_CONFIRM || kind == WEBKIT_SCRIPT_DIALOG_BEFORE_UNLOAD_CONFIRM) webkit_script_dialog_confirm_set_confirmed(d, choice > 0);
            webkit_script_dialog_close(d);
            webkit_script_dialog_unref(d);
        });
        return TRUE;
    });
    on(web, "show-option-menu", [](WebKitWebView *, WebKitOptionMenu *m, WebKitRectangle *r, gpointer) -> gboolean {
        g_object_ref(m);
        std::vector<std::string> w;
        int n = webkit_option_menu_get_n_items(m), chosen = 0;
        for (int i = 0; i < n; ++i) {
            auto *it = webkit_option_menu_get_item(m, i);
            std::string s = webkit_option_menu_item_is_group_label(it) ? "#" : !webkit_option_menu_item_is_enabled(it) ? "-" : " ";
            w.push_back(s + webkit_option_menu_item_get_label(it));
            if (webkit_option_menu_item_is_selected(it)) chosen = i;
        }
        ask(About::list, w, n, chosen, {std::uint16_t(std::max(0, r->x)), std::uint16_t(std::max(0, r->y)), std::uint16_t(r->width), std::uint16_t(r->height)}, [m](int choice, const std::string &) {
            // A heading, or a line that can't be chosen, would leave the page's box empty.
            if (choice >= 0 && choice < int(webkit_option_menu_get_n_items(m)))
                if (auto *it = webkit_option_menu_get_item(m, choice); webkit_option_menu_item_is_enabled(it) && !webkit_option_menu_item_is_group_label(it)) webkit_option_menu_activate_item(m, choice);
            webkit_option_menu_close(m);
            g_object_unref(m);
        });
        return TRUE;
    });
    on(web, "authenticate", [](WebKitWebView *, WebKitAuthenticationRequest *r, gpointer) -> gboolean {
        g_object_ref(r);
        const char *realm = webkit_authentication_request_get_realm(r);
        ask(About::password, {webkit_authentication_request_get_host(r), realm ? realm : ""}, 0, 0, {}, [r](int choice, const std::string &t) {
            auto cut = t.find('\0');
            if (choice < 0 || cut == std::string::npos) webkit_authentication_request_cancel(r);
            else {
                auto *c = webkit_credential_new(t.substr(0, cut).c_str(), t.substr(cut + 1).c_str(), WEBKIT_CREDENTIAL_PERSISTENCE_FOR_SESSION);
                webkit_authentication_request_authenticate(r, c);
                webkit_credential_free(c);
            }
            g_object_unref(r);
        });
        return TRUE;
    });
    on(web, "run-file-chooser", [](WebKitWebView *, WebKitFileChooserRequest *r, gpointer) -> gboolean {
        g_object_ref(r);
        ask(About::file, {"This page wants a file."}, 0, 0, {}, [r](int choice, const std::string &t) {
            const char *f[]{t.c_str(), nullptr};
            if (choice >= 0) webkit_file_chooser_request_select_files(r, f);
            else webkit_file_chooser_request_cancel(r);
            g_object_unref(r);
        });
        return TRUE;
    });
    on(web, "context-menu", [](WebKitWebView *, WebKitContextMenu *, gpointer, WebKitHitTestResult *, gpointer) -> gboolean { return TRUE; });
    on(web, "enter-fullscreen", [](WebKitWebView *, gpointer) -> gboolean { log("the page wants full screen: it gets the page's part"); return FALSE; });
    on(web, "leave-fullscreen", [](WebKitWebView *, gpointer) -> gboolean { log("the page leaves full screen"); return FALSE; });
    auto *f = webkit_web_view_get_find_controller(web);
    on(f, "found-text", [](gpointer, guint n, gpointer) { log("found %u", n); note(std::to_string(n) + " found"); });
    on(f, "failed-to-find-text", [](gpointer, gpointer) { log("not found"); note("Not found"); });
}

int main(int argc, char **argv) {
    door.fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    sockaddr_un at{AF_UNIX, {}};
    g_strlcpy(at.sun_path, argc > 1 ? argv[1] : "", sizeof at.sun_path);
    if (connect(door.fd, reinterpret_cast<sockaddr *>(&at), sizeof at)) { perror("the door"); return 1; }
    char buf[256];
    alignas(cmsghdr) char ctl[CMSG_SPACE(sizeof(int))];
    iovec iov{buf, sizeof buf};
    msghdr h{};
    h.msg_iov = &iov, h.msg_iovlen = 1, h.msg_control = ctl, h.msg_controllen = sizeof ctl;
    ssize_t n = recvmsg(door.fd, &h, MSG_CMSG_CLOEXEC);
    auto m = unpack({buf, std::size_t(std::max<ssize_t>(n, 0))});
    auto *c = CMSG_FIRSTHDR(&h);
    if (!m || m->what != std::uint16_t(Say::start) || !c) { fprintf(stderr, "Display said something else\n"); return 1; }
    auto start = *take<Start>(m->body);
    // Display takes sheets and the chip's drawing device is there: the chip paints. Else the processor does, with no OpenGL at all.
    sheets = start.sheets && access("/dev/dri/renderD128", R_OK | W_OK) == 0;
    int fd;
    std::memcpy(&fd, CMSG_DATA(c), sizeof fd);
    door.memory = static_cast<unsigned char *>(mmap(nullptr, memory, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
    close(fd);
    if (door.memory == MAP_FAILED) { perror("the picture's memory"); return 1; }

    beat.rate = g_getenv("OX_BEATS") ? atoi(g_getenv("OX_BEATS")) : start.beats;
    the_screen = reinterpret_cast<OxScreen *>(g_object_new(ox_screen_get_type(), "id", 1u, nullptr));
    wpe_screen_set_size(&the_screen->parent, wide, high);
    wpe_screen_set_physical_size(&the_screen->parent, 95, 57);
    wpe_screen_set_scale(&the_screen->parent, 1);
    wpe_screen_set_refresh_rate(&the_screen->parent, beat.rate * 1000);
    auto *display = WPE_DISPLAY(g_object_new(ox_display_get_type(), nullptr));
    wpe_display_set_available_input_devices(display, WPEAvailableInputDevices(WPE_AVAILABLE_INPUT_DEVICE_MOUSE | WPE_AVAILABLE_INPUT_DEVICE_KEYBOARD));
    GError *e = nullptr;
    if (!wpe_display_connect(display, &e)) { fprintf(stderr, "%s\n", e->message); return 1; }

    auto *session = webkit_network_session_new_ephemeral();
    webkit_network_session_set_tls_errors_policy(session, WEBKIT_TLS_ERRORS_POLICY_FAIL);
    if (const char *p = g_getenv("HTTPS_PROXY")) {
        const char *skip[]{"127.0.0.1", "localhost", nullptr};
        auto *s = webkit_network_proxy_settings_new(p, skip);
        webkit_network_session_set_proxy_settings(session, WEBKIT_NETWORK_PROXY_MODE_CUSTOM, s);
        webkit_network_proxy_settings_free(s);
    }
    on(session, "download-started", [](WebKitNetworkSession *, WebKitDownload *d, gpointer) {
        on(d, "decide-destination", [](WebKitDownload *d, char *name, gpointer) -> gboolean {
            log("file offered: %s", name);
            g_object_ref(d);
            std::string safe = plain(name ? name : "file", 100);
            for (char &c : safe) if (c == '/') c = '_';
            ask(About::save, {safe, std::to_string(webkit_uri_response_get_content_length(webkit_download_get_response(d)))}, 0, 0, {}, [d, safe](int choice, const std::string &) {
                if (choice < 0) webkit_download_cancel(d);
                else webkit_download_set_destination(d, ("/tmp/" + safe).c_str());
                g_object_unref(d);
            });
            return TRUE;
        });
        on(d, "finished", [](WebKitDownload *d, gpointer) { log("file saved: %s", webkit_download_get_destination(d)); note("Saved"); });
        on(d, "failed", [](WebKitDownload *, GError *e, gpointer) { log("file: %s", e->message); });
    });

    auto *settings = webkit_settings_new();
    g_object_set(settings, "enable-spatial-navigation", spatial, "enable-page-cache", g_strcmp0(g_getenv("OX_CACHE"), "0") != 0, "enable-smooth-scrolling", FALSE,
                 "enable-media-stream", FALSE, "enable-webrtc", FALSE, "javascript-can-open-windows-automatically", FALSE, "enable-write-console-messages-to-stdout", chatty,
                 "enable-tabs-to-links", TRUE, nullptr);
    auto feature = [settings](const char *name, bool on) {
        auto *all = webkit_settings_get_all_features();
        for (gsize i = 0; i < webkit_feature_list_get_length(all); ++i)
            if (auto *w = webkit_feature_list_get(all, i); !g_strcmp0(webkit_feature_get_identifier(w), name)) webkit_settings_set_feature_enabled(settings, w, on), log("%s: %d", name, on);
        webkit_feature_list_unref(all);
    };
    if (!sheets && !g_getenv("OX_COMPOSE")) {
        feature("AcceleratedCompositing", false), feature("HardwareAcceleration", false); // painted straight into memory
        webkit_settings_set_enable_webgl(settings, FALSE); // so there is no 3D, and pages are told so
    }
    if (const char *f = g_getenv("OX_FEATURES")) {
        gchar **names = g_strsplit(f, ",", -1);
        for (gchar **p = names; *p; ++p) feature(**p == '-' ? *p + 1 : *p, **p != '-');
        g_strfreev(names);
    }

    auto *content = webkit_user_content_manager_new();
    if (gchar *s; g_file_get_contents((text_of(g_path_get_dirname(argv[0])) + "/links.js").c_str(), &s, nullptr, nullptr)) links_script = text_of(s);
    secret = text_of(g_uuid_string_random());
    links_script = "const ox_secret = '" + secret + "';\n" + links_script;
    auto *us = webkit_user_script_new_for_world(links_script.c_str(), WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, "ox", nullptr, nullptr);
    webkit_user_content_manager_add_script(content, us);
    webkit_user_content_manager_register_script_message_handler(content, "ox", "ox");
    on(content, "script-message-received::ox", [](WebKitUserContentManager *, JSCValue *v, gpointer) {
        if (!jsc_value_is_object(v)) return;
        auto num = [v](const char *n) { JSCValue *p = jsc_value_object_get_property(v, n); double d = jsc_value_is_number(p) || jsc_value_is_boolean(p) ? jsc_value_to_double(p) : NAN; g_object_unref(p); return d; };
        if (double t = num("typing"); !std::isnan(t)) typing = t != 0;
        if (double t = num("top"); !std::isnan(t)) page_top = int(t);
        if (double t = num("all"); !std::isnan(t)) page_all = int(t);
        tell_page();
    });
    // A page's process may have this many MB. WebKit's own marks (tidy up from a third on, and from half on throw
    // out the pages kept for going back) are meant for bigger computers: with them no kept page survives here.
    auto *mem = webkit_memory_pressure_settings_new();
    webkit_memory_pressure_settings_set_memory_limit(mem, g_getenv("OX_MEMORY") ? atoi(g_getenv("OX_MEMORY")) : 380);
    webkit_memory_pressure_settings_set_strict_threshold(mem, 0.75); // first this one: it must stay above the next
    webkit_memory_pressure_settings_set_conservative_threshold(mem, 0.6);
    webkit_memory_pressure_settings_set_kill_threshold(mem, 1);
    webkit_memory_pressure_settings_set_poll_interval(mem, 1);
    auto *context = g_object_new(WEBKIT_TYPE_WEB_CONTEXT, "memory-pressure-settings", mem, nullptr);
    webkit_memory_pressure_settings_free(mem);
    auto *policies = webkit_website_policies_new_with_policies("autoplay", WEBKIT_AUTOPLAY_DENY, nullptr);
    web = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW, "display", display, "web-context", context, "network-session", session, "settings", settings, "user-content-manager", content, "website-policies", policies, nullptr));
    g_object_ref_sink(web);
    view = webkit_web_view_get_wpe_view(web);
    the_view = reinterpret_cast<OxView *>(view);
    top = wpe_view_get_toplevel(view);
    if (!top) { top = wpe_display_create_toplevel(display, 1); wpe_view_set_toplevel(view, top); }
    wpe_toplevel_screen_changed(top);
    resize(start.width, start.height);
    wpe_view_map(view);
    wpe_view_set_visible(view, TRUE);
    wpe_view_focus_in(view);
    connect_signals();
    g_unix_fd_add(door.fd, GIOCondition(G_IO_IN | G_IO_HUP), hear, nullptr);
    go(argc > 2 ? argv[2] : "about:blank");
    if (chatty) g_timeout_add_seconds(5, [](gpointer) -> gboolean { log("copied %llu, beats %u", copied, beat.beats.load()); return TRUE; }, nullptr);
    g_main_loop_run(g_main_loop_new(nullptr, FALSE));
}
