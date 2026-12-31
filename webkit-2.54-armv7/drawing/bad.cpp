// A browser program that has been taken over: says everything wrong that can be said at Display's door.
//   bad SOCKET        prints one line for each try; ends with 1 when Display let something through or went away
#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <functional>
#include <random>

#include "door.hpp"
using namespace ox::web;

static const char *path;
static int fd = -1, page = -1, wrong = 0;
static bool come() {
    if (fd >= 0) close(fd);
    if (page >= 0) close(page), page = -1;
    fd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    sockaddr_un a{AF_UNIX, {}};
    std::strncpy(a.sun_path, path, sizeof a.sun_path - 1);
    if (connect(fd, reinterpret_cast<sockaddr *>(&a), sizeof a)) return false;
    pollfd p{fd, POLLIN, 0};
    if (poll(&p, 1, 3000) != 1) return false;
    char b[256];
    iovec v{b, sizeof b};
    alignas(cmsghdr) char ctl[CMSG_SPACE(4)];
    msghdr h{};
    h.msg_iov = &v, h.msg_iovlen = 1, h.msg_control = ctl, h.msg_controllen = sizeof ctl;
    if (recvmsg(fd, &h, 0) < 4 || !CMSG_FIRSTHDR(&h)) return false;
    std::memcpy(&page, CMSG_DATA(CMSG_FIRSTHDR(&h)), 4);
    return true;
}
static bool say(const std::string &s, std::vector<int> files = {}) {
    iovec v{const_cast<char *>(s.data()), s.size()};
    alignas(cmsghdr) char ctl[CMSG_SPACE(4 * 16)]{};
    msghdr h{};
    h.msg_iov = &v, h.msg_iovlen = 1;
    if (!files.empty()) {
        h.msg_control = ctl, h.msg_controllen = CMSG_SPACE(4 * files.size());
        auto *c = CMSG_FIRSTHDR(&h);
        c->cmsg_level = SOL_SOCKET, c->cmsg_type = SCM_RIGHTS, c->cmsg_len = CMSG_LEN(4 * files.size());
        std::memcpy(CMSG_DATA(c), files.data(), 4 * files.size());
    }
    return sendmsg(fd, &h, MSG_NOSIGNAL) >= 0;
}
// Has Display ended the connection within half a second?
static bool ended() {
    char b[longest];
    for (int i = 0; i < 100; ++i) {
        pollfd p{fd, POLLIN, 0};
        if (poll(&p, 1, 500) != 1) return false;
        ssize_t n = recv(fd, b, sizeof b, MSG_DONTWAIT);
        if (!n || (n < 0 && errno != EAGAIN)) return true;
    }
    return false;
}
static void attempt(const char *what, bool should_end, const std::function<void()> &f) {
    if (!come()) { printf("FAIL Display doesn't open: before %s\n", what); std::exit(1); }
    f();
    bool e = ended();
    if (e != should_end) ++wrong;
    printf("%s %-60s %s\n", e == should_end ? "ok  " : "FAIL", what, e ? "thrown out" : "stays");
}
static std::string picture(std::uint32_t n, int w, int h, std::vector<Rect> r, int sheet = 0, int count = -1) {
    return pack(Tell::picture, Picture{n, std::uint16_t(w), std::uint16_t(h), std::uint16_t(count < 0 ? r.size() : count), std::uint16_t(sheet)}, {reinterpret_cast<char *>(r.data()), r.size() * sizeof(Rect)});
}
static int chip(std::size_t size) { int f = memfd_create("chip", 0); if (ftruncate(f, size)) std::exit(1); return f; }

int main(int, char **argv) {
    path = argv[1];
    const Rect all{0, 0, 800, 414};
    const Sheet good{1, 800, 414, format_xr24, 3200, 0, 0, layout_mali};
    const std::size_t enough = 3200 * 416;
    attempt("a right picture", false, [&] { say(picture(1, 800, 414, {all})); });
    attempt("a message of one byte", true, [&] { say("x"); });
    attempt("a length that isn't true", true, [&] { auto s = picture(1, 800, 414, {all}); s[2] = 1; say(s); });
    attempt("a message longer than 4096", true, [&] { say(std::string(9000, 'a')); });
    attempt("a word that doesn't exist", true, [&] { say(pack(999, "hello")); });
    attempt("one of Display's own words", true, [&] { say(pack(Say::start, "hello")); });
    attempt("picture number 7 first", true, [&] { say(picture(7, 800, 414, {all})); });
    attempt("a picture that reaches over the top bar's height", true, [&] { say(picture(1, 800, 480, {{0, 0, 800, 480}})); });
    attempt("a part that lies outside", true, [&] { say(picture(1, 800, 414, {{0, 400, 800, 100}})); });
    attempt("a part whose end runs over 65535", true, [&] { say(picture(1, 800, 414, {{65535, 0, 2, 2}})); });
    attempt("a part of nothing", true, [&] { say(picture(1, 800, 414, {{0, 0, 0, 5}})); });
    attempt("17 parts", true, [&] { say(picture(1, 800, 414, std::vector<Rect>(17, all))); });
    attempt("more parts told than sent", true, [&] { say(picture(1, 800, 414, {all}, 0, 9)); });
    attempt("two pictures without waiting", true, [&] { say(picture(1, 800, 414, {all})), say(picture(2, 800, 414, {all})), say(picture(3, 800, 414, {all})), say(picture(4, 800, 414, {all})); });
    attempt("a picture on a sheet that never came", true, [&] { say(picture(1, 800, 414, {all}, 2)); });
    attempt("a picture on sheet 60000", true, [&] { say(picture(1, 800, 414, {all}, 60000)); });
    attempt("a right sheet and a picture on it", false, [&] { int f = chip(enough); say(pack(Tell::sheet, good), {f}); close(f); say(picture(1, 800, 414, {all}, 1)); });
    attempt("a sheet without its memory", true, [&] { say(pack(Tell::sheet, good)); });
    attempt("a sheet whose memory is too small", true, [&] { int f = chip(enough - 4096); say(pack(Tell::sheet, good), {f}); close(f); });
    attempt("a sheet that is /etc/passwd", true, [&] { int f = open("/etc/passwd", O_RDONLY); say(pack(Tell::sheet, good), {f}); close(f); });
    attempt("a sheet that is a pipe nobody reads", true, [&] { int p[2]; if (pipe(p)) return; say(pack(Tell::sheet, good), {p[0]}); close(p[0]), close(p[1]); });
    attempt("a sheet that is the picture's own shared memory", true, [&] { auto s = good; s.width = 800, s.height = 480; say(pack(Tell::sheet, s), {page}); say(picture(1, 800, 480, {all}, 1)); });
    for (auto [what, change] : std::initializer_list<std::pair<const char *, void (*)(Sheet &)>>{
             {"sheet number 0", [](Sheet &s) { s.sheet = 0; }}, {"sheet number 5", [](Sheet &s) { s.sheet = 5; }}, {"a sheet 0 wide", [](Sheet &s) { s.width = 0; }},
             {"a sheet 60000 wide", [](Sheet &s) { s.width = 60000; }}, {"a sheet of another kind", [](Sheet &s) { s.format = 0x3231564e; }}, {"a sheet in another layout", [](Sheet &s) { s.layout = 1; }},
             {"a sheet with rows of 8 bytes", [](Sheet &s) { s.row = 8; }}, {"a sheet with rows of 4 GB", [](Sheet &s) { s.row = 0xfffffff8; }}, {"a sheet that begins at 4 GB", [](Sheet &s) { s.offset = 0xffffffc0; }}})
        attempt(what, true, [&] { auto s = good; change(s); int f = chip(enough); say(pack(Tell::sheet, s), {f}); close(f); });
    attempt("a file with a message that takes none", false, [&] { int f = chip(64); say(pack(Tell::note, "hello"), {f}); close(f); });
    attempt("sixteen files at once", true, [&] { std::vector<int> f(16, page); say(pack(Tell::note, "hello"), f); });
    attempt("a title longer than the message", true, [&] { say(pack(Tell::page, Page{0, 1, 0, 0, 0, 0, 255, 0, 0, 0}, "abc")); });
    attempt("half a page message", true, [&] { say(pack(Tell::page, "abc")); });
    attempt("a title of control signs, turned writing and broken UTF-8", false, [&] { std::string t = "\x1b[2J\xe2\x80\xaegnp.exe\xff\xc0\x80\r\n\xf4\x90\x80\x80 end"; say(pack(Tell::page, Page{0, 1, 0, 0, 0, 0, std::uint8_t(t.size()), 0, 0, 0}, t)); });
    attempt("5000 messages at once", true, [&] { for (int i = 0; i < 5000; ++i) if (!say(pack(Tell::note, "x"))) break; });
    attempt("making the picture's memory shorter", false, [&] { if (!ftruncate(page, 0) || errno != EPERM) ++wrong, printf("FAIL it became shorter\n"); });
    attempt("making the picture's memory longer", false, [&] { if (!ftruncate(page, 1 << 24)) ++wrong, printf("FAIL it became longer\n"); });
    // Whatever comes, also right heads with nonsense behind them.
    std::mt19937 r(1);
    long sent = 0;
    int doors = 0;
    for (; doors < 3000; ++doors) {
        if (!come()) { printf("FAIL Display is gone after %ld messages of nonsense\n", sent); return 1; }
        for (int i = 0; i < 30; ++i) {
            std::string body(r() % 200, '\0');
            for (char &c : body) c = r() % 4 ? r() % 4 : r();
            std::string s = r() % 8 ? pack(101 + r() % 7, body) : body;
            int f = r() % 5 ? -1 : chip(r() % (2 * enough));
            ++sent;
            bool there = f >= 0 ? say(s, {f}) : say(s);
            if (f >= 0) close(f);
            if (!there) break;
        }
    }
    printf("ok   %ld messages of nonsense through %d doors, Display still opens: %s\n", sent, doors, come() ? "yes" : "NO");
    printf("%d wrong\n", wrong);
    return wrong != 0;
}
