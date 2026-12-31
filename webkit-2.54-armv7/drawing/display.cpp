// Stands in for Display: makes the door, takes the pictures out on its own beat, checks everything,
// and does what a list of commands on standard input says.
//   display SOCKET [BEATS A SECOND]
#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>

#include "door.hpp"

using namespace ox::web;

static double now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

// A file somebody else passed. Asked nothing that its maker could answer slowly: what it is comes from the kernel's own list.
struct File {
    int fd = -1;
    File() = default;
    File(const File &) = delete;
    ~File() { if (fd >= 0) close(fd); }
    void take(File &o) { std::swap(fd, o.fd); }
    // Has the chip finished painting it? A chip's memory says so to poll(): asked, never waited for.
    bool finished() const { pollfd p{fd, POLLIN, 0}; return ::poll(&p, 1, 0) == 1 && p.revents == POLLIN; }
    long long chip_memory() const {
        char at[40], what[64]{};
        snprintf(at, sizeof at, "/proc/self/fd/%d", fd);
        if (readlink(at, what, sizeof what - 1) < 0) return -1;
        if (std::strncmp(what, "/dmabuf:", 8) && !(pretend_chip && std::strstr(what, "memfd:"))) return -1;
        return lseek(fd, 0, SEEK_END);
    }
    static inline bool pretend_chip = getenv("PRETEND_CHIP") != nullptr;
};

struct Stand {
    int listener = -1, fd = -1;
    unsigned char *memory = nullptr;
    int memory_fd = -1;
    std::vector<unsigned char> screen = std::vector<unsigned char>(memory_size()); // what the texture would hold
    static std::size_t memory_size() { return ox::web::memory; }
    Gate gate;
    Purse purse;
    std::vector<Rect> parts; // of the picture that waits to be taken
    bool stale = false;
    double slow = 0, came = 0;
    std::string gone; // why the connection ended

    // measured
    struct { int pictures = 0; unsigned long long bytes = 0, area = 0; double first = 0, last = 0, gap = 0, start = 0, turned = 0, answer = 0; std::vector<double> times; std::vector<int> places; int torn = 0, empty = 0; } m;
    std::uint32_t last_ask = 0;
    std::string heard; // everything told since it was last looked at

    void listen(const char *path) {
        unlink(path);
        listener = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
        sockaddr_un a{AF_UNIX, {}};
        std::strncpy(a.sun_path, path, sizeof a.sun_path - 1);
        if (bind(listener, reinterpret_cast<sockaddr *>(&a), sizeof a) || ::listen(listener, 1)) { perror(path); std::exit(1); }
    }
    void welcome(int w, int h) {
        fd = accept4(listener, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK);
        if (fd < 0) return;
        ucred who{};
        socklen_t n = sizeof who;
        getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &who, &n); // the radio: only the user ox62-browser
        // New memory for every connection: an old browser can't write into a new one's picture.
        if (memory) munmap(memory, ox::web::memory), close(memory_fd);
        memory_fd = memfd_create("page", MFD_CLOEXEC | MFD_ALLOW_SEALING);
        if (ftruncate(memory_fd, ox::web::memory) || fallocate(memory_fd, 0, 0, ox::web::memory)) { perror("memory"); std::exit(1); }
        // Can't be made shorter (reading past the end would end Display), and no more seals.
        if (fcntl(memory_fd, F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL)) { perror("seals"); std::exit(1); }
        memory = static_cast<unsigned char *>(mmap(nullptr, ox::web::memory, PROT_READ, MAP_SHARED, memory_fd, 0));
        gate = {}, purse = {}, purse.then = now();
        for (auto &f : on_chip) { File old; old.take(f); }
        gate.ask(w, h), gate.old_width = w, gate.old_height = h;
        std::string s = pack(Say::start, Start{version, std::uint16_t(w), std::uint16_t(h), 30, h == high, 0, sheets, 0});
        iovec iov{s.data(), s.size()};
        alignas(cmsghdr) char ctl[CMSG_SPACE(sizeof(int))]{};
        msghdr h1{};
        h1.msg_iov = &iov, h1.msg_iovlen = 1, h1.msg_control = ctl, h1.msg_controllen = sizeof ctl;
        auto *c = CMSG_FIRSTHDR(&h1);
        c->cmsg_level = SOL_SOCKET, c->cmsg_type = SCM_RIGHTS, c->cmsg_len = CMSG_LEN(sizeof(int));
        std::memcpy(CMSG_DATA(c), &memory_fd, sizeof(int));
        sendmsg(fd, &h1, MSG_NOSIGNAL | MSG_DONTWAIT);
        gone.clear();
        printf("%.3f browser came, user %u\n", now(), who.uid);
    }
    void drop(const char *why) {
        if (fd < 0) return;
        close(fd), fd = -1, parts.clear(), gone = why;
        printf("%.3f browser gone: %s\n", now(), why);
    }
    // Never waits. A browser that doesn't read loses the message; one that hasn't read for long is ended.
    int unheard = 0;
    bool sheets = getenv("SHEETS") != nullptr;
    int sheets_seen = 0;
    File on_chip[most_sheets + 1]; // the radio: also the texture made from each
    void send(const std::string &s) {
        if (fd < 0) return;
        if (::send(fd, s.data(), s.size(), MSG_NOSIGNAL | MSG_DONTWAIT) < 0) {
            if (errno != EAGAIN) { drop("it closed the door"); return; }
            if (++unheard == 1) printf("%.3f browser isn't listening\n", now());
            return;
        }
        unheard = 0;
    }
    void hear() {
        for (int k = 0; k < 32 && fd >= 0; ++k) {
            char buf[longest];
            iovec iov{buf, sizeof buf};
            msghdr h{};
            alignas(cmsghdr) char ctl[CMSG_SPACE(sizeof(int))];
            h.msg_iov = &iov, h.msg_iovlen = 1; // room for one passed file, and only when sheets are welcome: the kernel closes any other, and says so
            if (sheets) h.msg_control = ctl, h.msg_controllen = sizeof ctl;
            ssize_t n = recvmsg(fd, &h, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
            if (n < 0 && errno == EAGAIN) return;
            File file;
            if (auto *c = n > 0 && sheets ? CMSG_FIRSTHDR(&h) : nullptr; c && c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS && c->cmsg_len == CMSG_LEN(sizeof(int))) std::memcpy(&file.fd, CMSG_DATA(c), sizeof(int));
            if (n <= 0) { drop("it ended"); return; }
            if (h.msg_flags & (MSG_TRUNC | MSG_CTRUNC)) { drop("too long, or files passed"); return; }
            if (!purse.spend(now())) { drop("too many messages"); return; }
            auto msg = unpack({buf, std::size_t(n)});
            if (!msg) { drop("a message with a wrong length"); return; }
            std::string_view b = msg->body;
            switch (static_cast<Tell>(msg->what)) {
            case Tell::picture: {
                auto p = gate.picture(b, stale);
                if (!p) { drop("a picture that can't be"); return; }
                parts = std::move(*p), came = now();
                break;
            }
            case Tell::page:
                if (auto p = take<Page>(b); p && p->title <= b.size())
                    heard += "page " + std::string(p->loading ? "loading " : "ready ") + (p->secure ? "secure " : "open ") + (p->back ? "< " : "") + (p->forward ? "> " : "") + (p->typing ? "typing " : "") +
                             std::to_string(p->top) + "/" + std::to_string(p->all) + " [" + plain(b.substr(0, p->title), 200) + "] " + plain(b.substr(p->title), 1000) + "\n";
                else { drop("a page that can't be"); return; }
                break;
            case Tell::peek:
                if (auto p = take<Peek>(b)) heard += "peek " + std::to_string(p->place) + " of -" + std::to_string(p->before) + "..+" + std::to_string(p->after) + " [" + plain(b, 200) + "]\n";
                else { drop("a peek that can't be"); return; }
                break;
            case Tell::ask:
                if (auto a = take<Ask>(b)) {
                    last_ask = a->number;
                    std::string s(b);
                    std::replace(s.begin(), s.end(), '\0', '\n');
                    std::string all;
                    std::istringstream in(s);
                    for (std::string l; std::getline(in, l);) all += "|" + plain(l, 200);
                    heard += "ask " + std::to_string(int(a->about)) + " count " + std::to_string(a->count) + " chosen " + std::to_string(a->chosen) + " at " + std::to_string(a->at.x) + "," + std::to_string(a->at.y) + " " + all + "\n";
                } else { drop("a question that can't be"); return; }
                break;
            case Tell::sheet: {
                auto s = take<Sheet>(b);
                if (!s || file.fd < 0 || !gate.sheet(*s, file.chip_memory())) { drop("a sheet that can't be"); return; }
                ++sheets_seen, on_chip[s->sheet].take(file); // the radio: eglCreateImage from it, and the texture that Display draws; not possible here
                break;
            }
            case Tell::note: heard += "note " + plain(b, 200) + "\n"; break;
            default: drop("a word that doesn't exist"); return;
            }
        }
    }
    // Once a beat: the waiting picture's parts into the texture, and the browser may write again.
    void beat() {
        if (parts.empty() || now() - came < slow) return;
        if (gate.on && !stale && !on_chip[gate.on].finished()) return; // the old picture stays; look again at the next beat
        double t = now();
        if (!stale) {
            if (gate.on) for (const Rect &r : parts) m.area += r.w * r.h; // nothing to copy: the picture stays where the chip painted it
            else for (const Rect &r : parts)
                for (int y = r.y; y < r.y + r.h; ++y) std::memcpy(&screen[y * row + r.x * 4], memory + y * row + r.x * 4, r.w * 4), m.bytes += r.w * 4;
            if (m.pictures) m.gap = std::max(m.gap, t - m.last);
            else m.first = t;
            m.last = t, ++m.pictures;
            m.times.push_back(t);
            if (m.turned && !m.answer) m.answer = t - m.turned;
            measure();
        }
        parts.clear();
        gate.waiting = false;
        send(pack(Say::taken, Number{gate.number}));
    }
    // The page strip.html writes its line numbers in its left edge: tells where the page stands in
    // this picture, whether all of it stands there (not torn), and whether parts are still blank.
    bool strip = false;
    void measure() {
        if (!strip) return;
        int first = -1;
        for (int y = 0; y < gate.height; ++y) {
            const unsigned char *p = &screen[y * row + 8];
            if (p[0] != 0x55) { ++m.empty; m.places.push_back(-1); return; }
            int line = p[2] << 8 | p[1], top = line * 4 - y;
            if (!y) { first = top; continue; }
            if (top > first || top <= first - 4) {
                if (std::abs(top - first) > 4) { ++m.torn; m.places.push_back(-2); return; }
                first = std::max(first, top);
            }
        }
        int line0 = screen[8 + 2] << 8 | screen[8 + 1], y = 0;
        while (y < 4 && (screen[y * row + 10] << 8 | screen[y * row + 9]) == line0) ++y;
        m.places.push_back(line0 * 4 + 4 - y);
    }
};
static Stand d;

static void png(const std::string &path, int w, int h) {
    std::string raw;
    for (int y = 0; y < h; ++y) {
        raw += '\0';
        for (int x = 0; x < w; ++x) { auto *p = &d.screen[y * row + x * 4]; raw += char(p[2]), raw += char(p[1]), raw += char(p[0]); }
    }
    uLongf n = compressBound(raw.size());
    std::string z(n, '\0');
    compress2(reinterpret_cast<Bytef *>(z.data()), &n, reinterpret_cast<const Bytef *>(raw.data()), raw.size(), 6);
    z.resize(n);
    std::ofstream f(path, std::ios::binary);
    f << "\x89PNG\r\n\x1a\n";
    auto be = [](std::uint32_t v) { return std::string{char(v >> 24), char(v >> 16), char(v >> 8), char(v)}; };
    auto chunk = [&](std::string t, const std::string &b) { t += b; f << be(b.size()) << t << be(crc32(0, reinterpret_cast<const Bytef *>(t.data()), t.size())); };
    chunk("IHDR", be(w) + be(h) + std::string("\x08\x02\0\0\0", 5));
    chunk("IDAT", z);
    chunk("IEND", "");
}

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    double rate = argc > 2 ? atof(argv[2]) : 30;
    d.listen(argv[1]);
    int w = 800, h = 414;
    double next = now(), until = 0, quiet = 0, limit = 0;
    std::string want;
    int spins = 0, spin_knob = 0, spin_by = 0;
    double spin_every = 0, spin_next = 0;
    auto run = [&](double t) { // one pass of the loop
        pollfd p[2]{{d.listener, POLLIN, 0}, {d.fd, POLLIN, 0}};
        double stop = next;
        if (spins && spin_next < stop) stop = spin_next;
        poll(p, 2, std::max(0, int((stop - t) * 1000 + 0.999)));
        if (p[0].revents && d.fd < 0) d.welcome(w, h);
        if (d.fd >= 0) d.hear();
        t = now();
        if (spins && t >= spin_next) { d.send(pack(Say::turn, Turn{std::uint8_t(spin_knob), {}, spin_by})); --spins; spin_next += spin_every; }
        if (t >= next) { d.beat(); next += 1 / rate; if (next < t) next = t + 1 / rate; }
    };
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream in(line);
        std::string c, s;
        in >> c;
        auto rest = [&] { std::getline(in >> std::ws, s); return s; };
        if (c.empty() || c[0] == '#') continue;
        until = quiet = limit = 0, want.clear();
        if (c == "wait") { in >> until; until = now() + until / 1000; }
        else if (c == "settle") { in >> quiet; double most = 20000; in >> most; quiet /= 1000; limit = now() + most / 1000; d.m.last = std::max(d.m.last, now()); }
        else if (c == "until") { double most; in >> most; want = rest(); limit = now() + most / 1000; }
        else if (c == "turn") { int k, n; in >> k >> n; if (!d.m.turned) d.m.turned = now(); d.send(pack(Say::turn, Turn{std::uint8_t(k), {}, n})); }
        else if (c == "spin") { double ms; in >> spins >> ms >> spin_knob >> spin_by; spin_every = ms / 1000, spin_next = now(); d.m.turned = now(); until = now() + spins * spin_every; }
        else if (c == "push") { if (!d.m.turned) d.m.turned = now(); d.send(pack(Say::push, Push{1, 1, 0, 0})); }
        else if (c == "key") { std::uint32_t sym, code = 0, mods = 0; in >> std::hex >> sym >> code >> mods; if (!d.m.turned) d.m.turned = now(); d.send(pack(Say::key, Key{code, sym, std::uint8_t(mods), 1, {}})); d.send(pack(Say::key, Key{code, sym, std::uint8_t(mods), 0, {}})); }
        else if (c == "text") d.send(pack(Say::text, rest()));
        else if (c == "go") d.send(pack(Say::go, rest()));
        else if (c == "find") d.send(pack(Say::find, rest()));
        else if (c == "act") { std::uint32_t n; in >> n; if (!d.m.turned) d.m.turned = now(); d.send(pack(Say::act, Act{Do(n)})); }
        else if (c == "answer") { int n; in >> n; rest(); for (char &x : s) if (x == '|') x = '\0'; d.send(pack(Say::answer, Answer{d.last_ask, n}, s)); }
        else if (c == "size") { in >> w >> h; d.gate.ask(w, h); d.send(pack(Say::size, Size{std::uint16_t(w), std::uint16_t(h), h == high, {}})); }
        else if (c == "seen") { std::uint32_t n; in >> n; d.send(pack(Say::seen, Number{n})); }
        else if (c == "slow") { in >> d.slow; d.slow /= 1000; }
        else if (c == "strip") { in >> d.strip; }
        else if (c == "png") png(rest(), w, h);
        else if (c == "shell") { rest(); if (std::system(s.c_str())) printf("shell: not right\n"); } // for the measurements: keeps the counters at this moment
        else if (c == "heard") { std::cout << d.heard; d.heard.clear(); }
        else if (c == "hush") d.heard.clear();
        else if (c == "mark") d.m = {}, d.m.start = now();
        else if (c == "report") {
            auto &m = d.m;
            double span = m.last - m.first;
            std::vector<double> gaps;
            for (std::size_t i = 1; i < m.times.size(); ++i) gaps.push_back(m.times[i] - m.times[i - 1]);
            std::sort(gaps.begin(), gaps.end());
            printf("%s: %d pictures in %.2f s", rest().c_str(), m.pictures, now() - m.start);
            if (!gaps.empty()) printf(", %.1f/s, gap middle %.0f 95%% %.0f longest %.0f ms", (m.pictures - 1) / span, gaps[gaps.size() / 2] * 1000, gaps[gaps.size() * 95 / 100] * 1000, m.gap * 1000);
            if (m.pictures) printf(", %.0f KB each, %.2f MB in all", m.bytes / 1024.0 / m.pictures, m.bytes / 1048576.0);
            if (m.answer) printf(", first after %.0f ms", m.answer * 1000);
            if (d.strip) {
                printf(", torn %d, partly blank %d, places", m.torn, m.empty);
                for (int p : m.places) printf(" %d", p);
            }
            printf("\n");
        } else { printf("what? %s\n", line.c_str()); continue; }
        for (;;) {
            double t = now();
            if (until ? t >= until && !spins : quiet ? t - d.m.last >= quiet && d.parts.empty() : !want.empty() ? d.heard.find(want) != std::string::npos : true) break;
            if (limit && t >= limit) { printf("%.3f waited long enough: %s\n", t, line.c_str()); break; }
            run(t);
        }
    }
}
