#include "terminal.hpp"

#include <fcntl.h>
#include <libtsm.h>
#include <signal.h>
#include <sys/epoll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "common/log.hpp"
#include "common/paths.hpp"

namespace ox {
using namespace std::chrono_literals;
constexpr unsigned lines_kept = 1000;
// A program that never stops writing gets this much of Display's time, and then waits for the next picture.
// That's one eighth of one of the four processors, or a fifth when it writes the slowest there is. Only the
// last of a round is drawn.
constexpr auto round_time = 2ms;
constexpr Millis next_picture{16};

static int must(int result, const char* what) {
    if (result < 0) throw std::system_error(errno, std::generic_category(), what);
    return result;
}

// A program reads the answers to its questions as if they were typed. So only those get through that are
// nothing but numbers: what kind of terminal this is, how big, and where the cursor is, which editors want to
// know. That way no program can put words of its own into what the shell reads next.
static bool harmless(std::string_view answer) {
    return answer.starts_with("\033[") &&
           answer.find_first_not_of("0123456789;?>Rcnt", 2) == std::string_view::npos;
}

Terminal::End::~End() {
    if (fd >= 0) close(fd);
}

Terminal::Terminal(Loop& loop, Size size, Events events)
    : loop_(loop),
      size_(size),
      events_(std::move(events)),
      screen_(nullptr, tsm_screen_unref),
      vte_(nullptr, tsm_vte_unref) {
    tsm_screen* screen = nullptr;
    if (tsm_screen_new(&screen, nullptr, nullptr)) throw std::bad_alloc();
    screen_.reset(screen);
    const auto said = [](tsm_vte*, const char* text, size_t length, void* self) {
        auto* t = static_cast<Terminal*>(self);
        if (!t->reading_ || harmless({text, length})) t->send({text, length});
    };
    tsm_vte* vte = nullptr;
    if (tsm_vte_new(&vte, screen, said, this, nullptr, nullptr)) throw std::bad_alloc();
    vte_.reset(vte);
    tsm_vte_set_backspace_sends_delete(vte, true);  // as Linux has it
    const auto rang = [](tsm_vte*, void* self) {
        auto* t = static_cast<Terminal*>(self);
        const auto now = std::chrono::steady_clock::now();
        if (now - t->last_bell_ < 1s) return;
        t->last_bell_ = now;
        t->events_.bell();
    };
    tsm_vte_set_bell_cb(vte, rang, this);
    tsm_screen_set_max_sb(screen, lines_kept);
    if (tsm_screen_resize(screen, unsigned(size.columns), unsigned(size.rows))) throw std::bad_alloc();
    cells_ = look();
    try {
        hand_over();
    } catch (const std::system_error& error) {
        log_warning(std::string("The terminal couldn't be started: ") + error.what());
        throw std::runtime_error("The command line couldn't be started.");
    }
    next_ = loop_.watch(end_.fd, EPOLLIN, [this](uint32_t) { read(); });
}

Terminal::~Terminal() {
    loop_.cancel(next_);
}

void Terminal::hand_over() {
    end_.fd = must(posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC), "a new terminal");
    must(unlockpt(end_.fd), "unlocking it");
    const winsize size{uint16_t(size_.rows), uint16_t(size_.columns), 0, 0};
    must(ioctl(end_.fd, TIOCSWINSZ, &size), "its size");
    const End other{must(ioctl(end_.fd, TIOCGPTPEER, O_RDWR | O_NOCTTY | O_CLOEXEC), "its other end")};
    // It has a name in /dev/pts too, and whoever may open that could type here.
    must(fchmod(other.fd, 0600), "closing it to others");
    termios how{};
    must(tcgetattr(other.fd, &how), "how it works");
    how.c_iflag |= IUTF8;  // so that rubbing out an ä takes both its bytes
    must(tcsetattr(other.fd, TCSANOW, &how), "how it works");

    const End to{must(socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0), "a socket")};
    sockaddr_un where{AF_UNIX, {}};
    const std::string path = paths::run("terminal");
    path.copy(where.sun_path, sizeof where.sun_path - 1);
    must(connect(to.fd, reinterpret_cast<const sockaddr*>(&where), sizeof where), path.c_str());
    char byte = 0;
    iovec data{&byte, 1};
    alignas(cmsghdr) char room[CMSG_SPACE(sizeof(int))] = {};
    msghdr message{};
    message.msg_iov = &data;
    message.msg_iovlen = 1;
    message.msg_control = room;
    message.msg_controllen = sizeof room;
    cmsghdr* part = CMSG_FIRSTHDR(&message);
    part->cmsg_level = SOL_SOCKET;
    part->cmsg_type = SCM_RIGHTS;
    part->cmsg_len = CMSG_LEN(sizeof(int));
    std::memcpy(CMSG_DATA(part), &other.fd, sizeof(int));
    must(int(sendmsg(to.fd, &message, MSG_NOSIGNAL)), "handing it over");
}

void Terminal::read() {
    loop_.cancel(next_);
    next_ = 0;
    const auto start = std::chrono::steady_clock::now();
    // Not more at a time, because the slowest thing to write, ESC c, takes the radio up to 24 µs a byte.
    char text[64];
    ssize_t n, all = 0;
    reading_ = true;
    do {
        n = ::read(end_.fd, text, sizeof text);
        if (n > 0) tsm_vte_input(vte_.get(), text, size_t(n)), all += n;
    } while (n > 0 && std::chrono::steady_clock::now() - start < round_time);
    const int why = errno;
    reading_ = false;
    // Every program that had the other end is gone.
    ended_ = n == 0 || (n < 0 && why != EAGAIN && why != EINTR);
    if (all && !ended_)
        next_ = loop_.after(next_picture, [this] { read(); });
    else if (!ended_)
        next_ = loop_.watch(end_.fd, EPOLLIN, [this](uint32_t) { read(); });
    if (all) events_.changed();
    // A copy, because this may be where Display closes the terminal.
    if (const auto ended = events_.ended; ended_) ended();
}

// What a program doesn't read piles up in the kernel, and what no longer fits there is lost, as at any Linux
// screen. But for Ctrl C: the button Stop has to end a program that wants every key and reads none, too.
void Terminal::send(std::string_view text) {
    if (write(end_.fd, text.data(), text.size()) >= 0 || text != "\3") return;
    termios how{};
    if (!tcgetattr(end_.fd, &how) && how.c_lflag & ISIG) ioctl(end_.fd, TIOCSIG, SIGINT);
}

void Terminal::resize(Size size) {
    if (size == size_ || tsm_screen_resize(screen_.get(), unsigned(size.columns), unsigned(size.rows)))
        return;
    size_ = size;
    cells_ = look();
    all_new_ = true;
    const winsize told{uint16_t(size.rows), uint16_t(size.columns), 0, 0};
    ioctl(end_.fd, TIOCSWINSZ, &told);
    events_.changed();
}

void Terminal::type(xkb_keysym_t key, unsigned held) {
    // On the number pad, with Num Lock off. libtsm types a 0 and a point for these two.
    if (key == XKB_KEY_KP_Insert) key = XKB_KEY_Insert;
    if (key == XKB_KEY_KP_Delete) key = XKB_KEY_Delete;
    const uint32_t letter = xkb_keysym_to_utf32(key);
    if (!tsm_vte_handle_keyboard(vte_.get(), key, key, held, letter ? letter : TSM_VTE_INVALID)) return;
    if (lines_back()) look_back(-int(lines_kept));
}

void Terminal::key(xkb_state* keyboard, int code) {
    const auto held = [&](const char* name, unsigned mask) {
        return xkb_state_mod_name_is_active(keyboard, name, XKB_STATE_MODS_EFFECTIVE) > 0 ? mask : 0u;
    };
    const unsigned with = held(XKB_MOD_NAME_SHIFT, TSM_SHIFT_MASK) |
                          held(XKB_MOD_NAME_CTRL, TSM_CONTROL_MASK) | held(XKB_MOD_NAME_ALT, TSM_ALT_MASK);
    constexpr int first = 8;  // xkb counts the kernel's keys from here
    const auto keys = dead_keys_.strike(xkb_state_key_get_one_sym(keyboard, xkb_keycode_t(code + first)));
    // What is held goes with the last one: the other is a sign that was waiting.
    for (const auto& key : keys) type(key, &key == &keys.back() ? with : 0);
}

void Terminal::press(xkb_keysym_t key, bool control) {
    type(key, control ? TSM_CONTROL_MASK : 0);
}

constexpr xkb_keysym_t rub_out_line = XKB_KEY_u;  // with Ctrl

std::string Terminal::open_line() {
    look_back(-int(lines_kept));
    asked_ = false;
    const auto at = place();
    prompt_ = at ? text(look(), {0, at->row}, *at) : "";
    return prompt_;
}

void Terminal::ask(std::string_view line, xkb_keysym_t key) {
    cancel_line();
    asked_ = true;
    send(line);
    press(key);
}

std::optional<std::string> Terminal::answer() const {
    const auto at = place();
    if (!at) return std::nullopt;
    const auto cells = look();
    // The shell may have written its choices first and the line again below them, or the line may go on in
    // the next row. So it begins at the last row that begins like the prompt.
    for (int row = at->row; row >= 0; --row) {
        const std::string before = text(cells, {0, row}, row == at->row ? *at : Place{size_.columns, row});
        if (!before.starts_with(prompt_)) continue;
        return text(cells, {0, row}, *at).substr(prompt_.size());
    }
    return std::nullopt;
}

void Terminal::run(std::string_view line) {
    cancel_line();
    send(line);
    press(XKB_KEY_Return);
}

void Terminal::cancel_line() {
    if (asked_) press(rub_out_line, true);
    asked_ = false;
}

// The nearest of our colours to one of the 16 that Linux programs know, or to any other.
static Terminal::Ink nearest(int code, int r, int g, int b) {
    using enum Terminal::Ink;
    if (code >= 0) {
        constexpr Terminal::Ink sixteen[] = {mute, red, green, yellow, low, middle, high, text,
                                             dim,  red, green, yellow, low, middle, high, bold};
        return code < int(std::size(sixteen)) ? sixteen[code] : text;
    }
    const int most = std::max({r, g, b}), least = std::min({r, g, b});
    if (most - least < most / 4 || most < 48)
        return most < 80 ? mute : most < 160 ? dim : most < 240 ? text : bold;
    if (r == most) return 2 * b > r ? middle : 2 * g > r ? yellow : red;
    if (g == most) return 4 * r > 3 * g ? yellow : 4 * b > 3 * g ? high : green;
    return 4 * g > 3 * b ? high : 2 * r > b ? middle : low;
}

std::vector<Terminal::Cell> Terminal::look() const {
    struct Drawing {
        std::vector<Cell> cells;
        int columns;
    } drawing{std::vector<Cell>(size_t(size_.columns * size_.rows)), size_.columns};
    const auto draw = [](tsm_screen*, uint64_t, const uint32_t* letter, size_t length, unsigned width,
                         unsigned column, unsigned row, const tsm_screen_attr* how, tsm_age_t, void* data) {
        auto* d = static_cast<Drawing*>(data);
        Cell& cell = d->cells[row * size_t(d->columns) + column];
        const bool real = length && (*letter < 0xD800 || (*letter > 0xDFFF && *letter <= 0x10FFFF));
        if (length) cell.letter = real ? *letter : U'\uFFFD';
        cell.width = uint8_t(width);
        cell.bold = how->bold;
        cell.underlined = how->underline;
        Ink letters = nearest(how->fccode, how->fr, how->fg, how->fb);
        if (how->bold && letters == Ink::text) letters = Ink::bold;
        if (how->dim) letters = Ink::dim;
        // There is one colour to a cell, so that it's always one that can be read on our ground, or our
        // ground on it. Black behind letters is our ground. Any other colour there makes a block of that
        // colour.
        const bool dark = how->bccode >= 0
                              ? how->bccode == TSM_COLOR_BACKGROUND || how->bccode == TSM_COLOR_BLACK
                              : std::max({how->br, how->bg, how->bb}) < 96;
        cell.reversed = bool(how->inverse) == dark;
        cell.ink = dark ? letters : nearest(how->bccode, how->br, how->bg, how->bb);
        return 0;
    };
    // libtsm would draw the cursor as a reversed letter. Ours has a colour of its own.
    const bool hidden = tsm_screen_get_flags(screen_.get()) & TSM_SCREEN_HIDE_CURSOR;
    tsm_screen_set_flags(screen_.get(), TSM_SCREEN_HIDE_CURSOR);
    tsm_screen_draw(screen_.get(), draw, &drawing);
    if (!hidden) tsm_screen_reset_flags(screen_.get(), TSM_SCREEN_HIDE_CURSOR);
    // libtsm lets a wide sign hang over the edge, and keeps half of one that is written over.
    for (size_t i = 0; i < drawing.cells.size(); ++i) {
        Cell& cell = drawing.cells[i];
        const bool last = (i + 1) % size_t(size_.columns) == 0;
        if (cell.width == 2 && !last && !drawing.cells[i + 1].width)
            ++i;
        else if (cell.width != 1)
            cell.letter = U' ', cell.width = 1;
    }
    return std::move(drawing.cells);
}

std::vector<int> Terminal::update() {
    const auto before = std::exchange(cells_, look());
    const bool all = std::exchange(all_new_, false);
    std::vector<int> changed;
    const auto columns = size_t(size_.columns);
    for (size_t row = 0; row < size_t(size_.rows); ++row) {
        const auto from = cells_.begin() + ptrdiff_t(row * columns);
        if (all || !std::equal(from, from + ptrdiff_t(columns), before.begin() + ptrdiff_t(row * columns)))
            changed.push_back(int(row));
    }
    return changed;
}

std::span<const Terminal::Cell> Terminal::row(int row) const {
    return std::span(cells_).subspan(size_t(row * size_.columns), size_t(size_.columns));
}

std::optional<Terminal::Place> Terminal::cursor() const {
    return tsm_screen_get_flags(screen_.get()) & TSM_SCREEN_HIDE_CURSOR ? std::nullopt : place();
}

// Where the next letter goes, seen or not. Nothing while you look so far back that it's out of sight.
std::optional<Terminal::Place> Terminal::place() const {
    const int row = int(tsm_screen_get_cursor_y(screen_.get())) + lines_back();
    if (row >= size_.rows) return std::nullopt;
    // After the last letter of a full row it stays on that letter until the next one comes.
    return Place{std::min(int(tsm_screen_get_cursor_x(screen_.get())), size_.columns - 1), row};
}

std::string Terminal::text(const std::vector<Cell>& cells, Place from, Place to) const {
    std::string out;
    for (int at = from.row * size_.columns + from.column; at < to.row * size_.columns + to.column; ++at) {
        const Cell& cell = cells[size_t(at)];
        char letter[4];
        if (cell.width) out.append(letter, tsm_ucs4_to_utf8(cell.letter, letter));
    }
    return out;
}

void Terminal::look_back(int lines) {
    if (lines > 0) tsm_screen_sb_up(screen_.get(), unsigned(lines));
    if (lines < 0) tsm_screen_sb_down(screen_.get(), unsigned(-lines));
    events_.changed();
}

int Terminal::lines_back() const {
    return int(tsm_screen_sb_get_line_count(screen_.get()) - tsm_screen_sb_get_line_pos(screen_.get()));
}

bool Terminal::secret() const {
    termios how{};
    // Editors and shells switch the echo off as well, but they want every key at once. Asking for a password
    // still waits for a whole line.
    return !tcgetattr(end_.fd, &how) && !(how.c_lflag & ECHO) && (how.c_lflag & ICANON);
}

// "listen.sh", also when it was started as "sh listen.sh". The kernel's own name for it, `kept`, would be
// "sh" then, and never has more than 15 letters.
static std::string name_of(const std::filesystem::path& process, const std::string& kept) {
    std::ifstream file(process / "cmdline");
    std::string words[2];  // "/bin/sh", "./listen.sh"
    for (auto& word : words) {
        std::getline(file, word, '\0');
        word.erase(0, word.rfind('/') + 1);
        if (kept.size() == 15 && word.starts_with(kept)) return word;
    }
    const bool script = (kept == "sh" || kept == "bash") && !words[1].empty() && words[1][0] != '-';
    return script ? words[1] : kept;
}

std::string Terminal::running() const {
    const pid_t shell = tcgetsid(end_.fd), front = tcgetpgrp(end_.fd);
    std::string found;
    std::error_code none;
    for (const auto& entry : std::filesystem::directory_iterator("/proc", none)) {
        if (std::atoi(entry.path().filename().c_str()) <= 0) continue;
        std::ifstream file(entry.path() / "stat");
        const std::string line(std::istreambuf_iterator<char>(file), {});  // "17 (listen.sh) S 1 17 12 …"
        const size_t open = line.find('('), close = line.rfind(')');
        int parent, group, session;
        char state;
        if (close == std::string::npos ||
            std::sscanf(line.c_str() + close + 1, " %c %d %d %d", &state, &parent, &group, &session) != 4 ||
            session != shell || std::atoi(line.c_str()) == shell || state == 'Z')
            continue;
        if (!found.empty() && group != front) continue;
        found = name_of(entry.path(), line.substr(open + 1, close - open - 1)).substr(0, 40);
        // It chose its name itself, and this goes on the screen.
        std::replace_if(found.begin(), found.end(), [](unsigned char c) { return c < ' ' || c > '~'; }, '?');
        if (group == front) break;
    }
    return found;
}
}  // namespace ox
