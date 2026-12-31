// Opens one page in WPE WebKit without any screen, prints what the page says, and saves the page's pictures.
//   view ADDRESS SECONDS [NAME]        pictures go to NAME-0.ppm ... (one each 1 s), console to stdout
// OX_FEATURES=UseGPUProcessForWebGL,-WebGL switches WebKit's features on or off. OX_SIZE=800x414.
#include <sys/stat.h>
#include <wpe/webkit.h>
#include <wpe/headless/wpe-headless.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
static int pictures, saved, wide = 800, high = 414;
static double first, last, save_at;
static std::string name;
static double now() { return g_get_monotonic_time() / 1e6; }
static void rendered(WPEView *, WPEBuffer *b, gpointer) {
    double t = now(); if (!pictures++) first = t; last = t;
    if (pictures == 1) printf("view: the first picture is %s, %d x %d\n", G_OBJECT_TYPE_NAME(b), wpe_buffer_get_width(b), wpe_buffer_get_height(b));
    if (name.empty() || t < save_at) return;
    save_at = t + 1;
    GError *e = nullptr; GBytes *p = wpe_buffer_import_to_pixels(b, &e);
    if (!p) { printf("view: no pixels: %s\n", e ? e->message : "?"); g_clear_error(&e); return; }
    int w = wpe_buffer_get_width(b), h = wpe_buffer_get_height(b); gsize n; auto *d = static_cast<const unsigned char *>(g_bytes_get_data(p, &n));
    std::string f = name + "-" + std::to_string(saved++ % 12) + ".ppm"; FILE *o = fopen(f.c_str(), "wb"); if (!o) return;
    fprintf(o, "P6 %d %d 255\n", w, h); size_t stride = n / h;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { auto *q = d + y * stride + x * 4; unsigned char c[3]{q[2], q[1], q[0]}; fwrite(c, 1, 3, o); }
    fclose(o);
}
static std::string look(const char *what) { // which programs run, their memory, and the graphics devices they hold
    std::string r; GDir *d = g_dir_open("/proc", 0, nullptr);
    while (const char *n = g_dir_read_name(d)) {
        if (!g_ascii_isdigit(*n)) continue;
        gchar *s = nullptr; std::string p = std::string("/proc/") + n; if (!g_file_get_contents((p + "/comm").c_str(), &s, nullptr, nullptr)) continue;
        std::string c = g_strstrip(s); g_free(s); if (c.rfind("WPE", 0) && c != "view") continue;
        long rss = 0, anon = 0; if (g_file_get_contents((p + "/status").c_str(), &s, nullptr, nullptr)) { if (char *q = strstr(s, "VmRSS:")) rss = atol(q + 6); if (char *q = strstr(s, "RssAnon:")) anon = atol(q + 8); g_free(s); }
        std::string held; GDir *fd = g_dir_open((p + "/fd").c_str(), 0, nullptr);
        while (const char *k = fd ? g_dir_read_name(fd) : nullptr) if (gchar *l = g_file_read_link((p + "/fd/" + k).c_str(), nullptr)) { if (strstr(l, "/dri/") || strstr(l, "udmabuf")) held += std::string(" ") + l; g_free(l); }
        if (fd) g_dir_close(fd);
        std::string gl; if (g_file_get_contents((p + "/maps").c_str(), &s, nullptr, nullptr)) { for (const char *k : {"libgallium", "libEGL.so", "libLLVM", "libWPEWebKit"}) if (strstr(s, k)) gl += std::string(" ") + k; g_free(s); }
        r += c + " " + n + ": " + std::to_string(rss / 1024) + " MB (own " + std::to_string(anon / 1024) + "), has" + gl + (held.empty() ? ", no device" : ", device" + held) + "\n";
    }
    g_dir_close(d); return std::string("view: programs ") + what + "\n" + r;
}
int main(int n, char **a) {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    if (n < 3) return 2;
    if (n > 3) name = a[3];
    if (const char *s = g_getenv("OX_SIZE")) sscanf(s, "%dx%d", &wide, &high);
    GError *e = nullptr; WPEDisplay *display = wpe_display_headless_new();
    if (!wpe_display_connect(display, &e)) { printf("view: %s\n", e->message); return 1; }
    if (auto *d = wpe_display_get_drm_device(display)) printf("view: drawing device %s %s\n", wpe_drm_device_get_primary_node(d), wpe_drm_device_get_render_node(d)); else printf("view: no drawing device\n");
    auto *set = webkit_settings_new();
    g_object_set(set, "enable-write-console-messages-to-stdout", TRUE, "allow-file-access-from-file-urls", TRUE, "allow-universal-access-from-file-urls", TRUE, nullptr);
    gchar **names = g_strsplit(g_getenv("OX_FEATURES") ? g_getenv("OX_FEATURES") : "", ",", -1); auto *all = webkit_settings_get_all_features();
    for (gchar **p = names; *p; ++p) for (gsize i = 0; i < webkit_feature_list_get_length(all); ++i)
        if (auto *w = webkit_feature_list_get(all, i); !g_strcmp0(webkit_feature_get_identifier(w), **p == '-' ? *p + 1 : *p)) webkit_settings_set_feature_enabled(set, w, **p != '-'), printf("view: %s\n", *p);
    auto *web = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW, "display", display, "network-session", webkit_network_session_new_ephemeral(), "settings", set, nullptr));
    g_object_ref_sink(web);
    g_signal_connect(web, "web-process-terminated", G_CALLBACK(+[](WebKitWebView *, WebKitWebProcessTerminationReason r, gpointer) { printf("view: THE PAGE'S PROCESS ENDED, reason %d\n", r); }), nullptr);
    auto *view = webkit_web_view_get_wpe_view(web); auto *top = wpe_view_get_toplevel(view);
    if (!top) { top = wpe_display_create_toplevel(display, 1); wpe_view_set_toplevel(view, top); }
    wpe_toplevel_resized(top, wide, high); wpe_view_resized(view, wide, high); wpe_view_map(view); wpe_view_set_visible(view, TRUE); wpe_view_focus_in(view);
    g_signal_connect(view, "buffer-rendered", G_CALLBACK(rendered), nullptr);
    webkit_web_view_load_uri(web, a[1]);
    static auto *loop = g_main_loop_new(nullptr, FALSE);
    int t = atoi(a[2]);
    g_timeout_add(t * 1000, [](gpointer) -> gboolean { g_main_loop_quit(loop); return FALSE; }, nullptr);
    g_main_loop_run(loop);
    printf("%s", look("at the end").c_str());
    printf("view: %d pictures, %.1f a second\n", pictures, pictures > 1 ? (pictures - 1) / (last - first) : 0.0);
    fflush(stdout);
    _exit(0);
}
