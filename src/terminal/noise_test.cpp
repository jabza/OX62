// What a program writes can be anything. Here the test itself has the end that the shell has on the radio:
// first it writes what has gone wrong before, and then nonsense: noise_test [PIECES [SEED]]
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <termios.h>
#include <unistd.h>

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <random>

#include "check.hpp"
#include "terminal.hpp"

using namespace ox;
using Ink = Terminal::Ink;

namespace {
std::string readable(std::string_view text) {
    std::string out;
    char code[8];
    for (const unsigned char c : text)
        out += c >= ' ' && c < 0x7F ? std::string(1, char(c))
                                    : (std::snprintf(code, sizeof code, "\\%02x", c), code);
    return out;
}

struct World {
    Loop loop;
    int pictures = 0, theirs = -1;
    std::optional<Terminal> terminal;
    std::vector<std::vector<Terminal::Cell>> drawn;  // what Display has on the screen

    explicit World(Terminal::Size size = {80, 15}) {
        const std::string path = std::string(getenv("OX62_ROOT")) + "/run/ox62/terminal";
        unlink(path.c_str());
        const int door = socket(AF_UNIX, SOCK_STREAM, 0);
        sockaddr_un where{AF_UNIX, {}};
        path.copy(where.sun_path, sizeof where.sun_path - 1);
        CHECK(!bind(door, reinterpret_cast<sockaddr*>(&where), sizeof where) && !listen(door, 1));
        terminal.emplace(loop, size, Terminal::Events{[this] { ++pictures; }, [] {}, [] {}});
        const int from = accept(door, nullptr, nullptr);
        char byte;
        iovec data{&byte, 1};
        alignas(cmsghdr) char room[CMSG_SPACE(sizeof(int))] = {};
        msghdr message{};
        message.msg_iov = &data, message.msg_iovlen = 1;
        message.msg_control = room, message.msg_controllen = sizeof room;
        CHECK_EQ(recvmsg(from, &message, 0), 1);
        std::memcpy(&theirs, CMSG_DATA(CMSG_FIRSTHDR(&message)), sizeof theirs);
        close(from), close(door);
        // As an editor has it: nothing between it and the terminal.
        termios how{};
        tcgetattr(theirs, &how);
        cfmakeraw(&how);
        tcsetattr(theirs, TCSANOW, &how);
        fcntl(theirs, F_SETFL, O_NONBLOCK);
    }
    ~World() { close(theirs); }

    // What the program has been typed since the last time.
    std::string typed() {
        char text[4096];
        std::string all;
        for (ssize_t n; (n = read(theirs, text, sizeof text)) > 0;) all.append(text, size_t(n));
        return all;
    }

    // Writes this. What the terminal types meanwhile may only be numbers.
    void write(std::string_view text) {
        for (int before = -1; !text.empty() || before != pictures;) {
            before = pictures;
            const ssize_t n = ::write(theirs, text.data(), text.size());
            if (n > 0) text.remove_prefix(size_t(n)), before = -1;
            sd_event_run(loop.raw(), 100'000);
            const std::string answers = typed();
            for (size_t at = 0; at < answers.size();) {
                const size_t end = answers.find_first_not_of("0123456789;?>", at + 2);
                if (answers.compare(at, 2, "\033[") || end == answers.npos ||
                    !std::strchr("Rcnt", answers[end])) {
                    CHECK_EQ("a program typed " + readable(answers), "only numbers");
                    break;
                }
                at = end + 1;
            }
        }
    }
    std::string after(const std::string& text, xkb_keysym_t key) {
        write(text);
        terminal->press(key);
        return readable(typed());
    }

    std::string line(int row) {
        check();
        std::string out;
        for (const auto& cell : terminal->row(row)) out += cell.letter < 256 ? char(cell.letter) : '#';
        out.erase(out.find_last_not_of(' ') + 1);
        return out;
    }

    // Everything Display relies on.
    void check() {
        const auto news = terminal->update();
        const auto size = terminal->size();
        const bool other = int(drawn.size()) != size.rows || int(drawn[0].size()) != size.columns;
        if (other) CHECK_EQ(int(news.size()), size.rows);
        drawn.resize(size_t(size.rows));
        for (int row = 0; row < size.rows; ++row) {
            const auto cells = terminal->row(row);
            auto& before = drawn[size_t(row)];
            if (!other && std::find(news.begin(), news.end(), row) == news.end())
                CHECK(std::equal(cells.begin(), cells.end(), before.begin()));
            before.assign(cells.begin(), cells.end());
            int covered = 0;  // how many cells the sign before goes on for
            for (const auto& cell : cells) {
                const char32_t letter = cell.letter;
                CHECK(letter >= ' ' && (letter < 0xD800 || letter > 0xDFFF) && letter <= 0x10FFFF);
                CHECK_EQ(int(cell.width), covered ? 0 : cell.width == 2 ? 2 : 1);
                covered = cell.width == 2;
            }
            CHECK_EQ(covered, 0);
        }
        if (const auto at = terminal->cursor())
            CHECK(at->row >= 0 && at->row < size.rows && at->column >= 0 && at->column < size.columns);
        CHECK(terminal->lines_back() >= 0 && terminal->lines_back() <= 1000);
    }
};

// ESC [ 12 l asks for an echo, and the question after it isn't finished. The next key would have finished it,
// and the answer was typed into the shell: the name of a program.
void a_file_that_types() {
    World w;
    CHECK_EQ(w.after("\033[12l\033]4;1;?;2;?", XKB_KEY_Left), "\\1b[D");
    CHECK_EQ(w.after("\a\033]10;?", XKB_KEY_Escape), "\\1b");
}

void letters() {
    World w;
    // An old Latin-1 file, and what isn't UTF-8 in other ways. The byte after goes on as if nothing was.
    w.write("caf\xE9\r\nbl\xE4tter\r\n\xE4\033[31mred\033[m\r\n\xFF\xC0x\xE2\x82\xC3\xA4y\r\n");
    CHECK_EQ(w.line(0), "caf#");
    CHECK_EQ(w.line(1), "bl#tter");
    CHECK_EQ(w.line(2), "#red");
    CHECK(w.terminal->row(2)[1].ink == Ink::red);
    CHECK_EQ(w.line(3), "##x#\xE4y");
    // Frames for a terminal of 8 bits.
    w.write("\033[H\033[2J\033)0\u00e9\u00e4\u00a3");
    CHECK_EQ(w.line(0), "\xE9\xE4\xA3");
    // Numbers that are no letters.
    w.write("\033[H\033[2J\xED\xA0\x80\xF4\x90\x80\x80\xF7\xBF\xBF\xBF");
    w.check();
    // Wide signs: over the edge, and with one half written over.
    w.write("\033[H\033[2J\u4e2d\u6587\033[Hx\033[1;4Hy\033[2;80H\u4e2d");
    CHECK_EQ(w.line(0), "x  y");
    w.check();
}

void sizes() {
    {  // Text from Small to Normal: what there is room for stays.
        World w({110, 22});
        for (int i = 0; i < 40; ++i) w.write("line\r\n");
        w.write("\033[H\033[2Jfirst\r\nsecond\r\n");
        w.terminal->resize({80, 15});
        CHECK_EQ(w.line(0) + "," + w.line(1) + "," + w.line(2), "first,second,");
    }
    {  // The same while vi has the screen. What was there before is there again afterwards.
        World w({110, 22});
        for (int i = 0; i < 40; ++i) w.write("line " + std::to_string(i) + "\r\n");
        w.write("$ vi\033[?1049h\033[H\033[2J~");
        w.terminal->resize({80, 15});
        w.write("\033[?1049l");
        CHECK_EQ(w.line(13) + "," + w.line(14), "line 39,$ vi");
        w.terminal->look_back(20);
        CHECK_EQ(w.line(13) + "," + w.line(14), "line 19,line 20");
        w.terminal->look_back(-20);
        // Not when it ends twice, as after "reset".
        w.write("\r\n$ \033[?1049l");
        CHECK_EQ(w.line(12) + "," + w.line(13), "line 39,$ vi");
    }
    World w;
    w.write("first\r\nsecond");
    w.terminal->resize({110, 22});
    CHECK(w.terminal->row(1)[0].letter == U's');  // before the next update()
    CHECK_EQ(w.terminal->update().size(), 22u);
    w.terminal->resize({110, 22});
    CHECK(w.terminal->update().empty());
    w.terminal->resize({121, 20});  // as many cells as before
    CHECK_EQ(w.terminal->update().size(), 20u);
    w.terminal->resize({1, 3});
    w.write("\033[4h\u4e2d\u4e2d");
    w.check();
}

void lines() {
    World w;
    w.write("$ \033[?25l");  // no cursor
    CHECK_EQ(w.terminal->open_line(), "$ ");
    w.terminal->ask("ech", XKB_KEY_Tab);
    w.typed();
    w.write("echo ");
    CHECK_EQ(w.terminal->answer().value_or("nothing"), "echo ");
}

void keys() {
    World w;
    xkb_context* context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    // Every sign of the 95 can be typed in all of the radio's layouts, whichever keys that takes.
    for (const char* layout :
         {"us", "gb", "de", "ch", "fr", "be", "es", "it", "pt", "se", "fi", "dk", "no", "pl", "cz"}) {
        const xkb_rule_names names{"evdev", "pc105", layout, "", ""};
        xkb_keymap* map = xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
        std::string typed;
        for (int held = 0; held < 4; ++held) {
            xkb_state* keyboard = xkb_state_new(map);
            if (held & 1) xkb_state_update_key(keyboard, KEY_LEFTSHIFT + 8, XKB_KEY_DOWN);
            if (held & 2) xkb_state_update_key(keyboard, KEY_RIGHTALT + 8, XKB_KEY_DOWN);
            for (int code = KEY_1; code <= KEY_102ND; ++code) {
                if (code == KEY_ENTER || code == KEY_BACKSPACE || code == KEY_TAB ||
                    (code >= KEY_F1 && code < KEY_102ND))
                    continue;
                w.terminal->key(keyboard, code);
                w.terminal->press(XKB_KEY_Escape);  // so that no key waits for the next one here
                typed += w.typed();
                w.terminal->key(keyboard, code);
                w.terminal->key(keyboard, code);
                typed += w.typed();
            }
            xkb_state_unref(keyboard);
        }
        std::string missing;
        for (char sign = '!'; sign <= '~'; ++sign)
            if (typed.find(sign) == typed.npos) missing += sign;
        CHECK_EQ(std::string(layout) + " lacks " + missing, std::string(layout) + " lacks ");
        if (layout == std::string("de")) {
            // ^ and then Alt b, which goes back a word: Alt isn't meant for the ^.
            xkb_state* keyboard = xkb_state_new(map);
            w.terminal->key(keyboard, KEY_GRAVE);
            xkb_state_update_key(keyboard, KEY_LEFTALT + 8, XKB_KEY_DOWN);
            w.terminal->key(keyboard, KEY_B);
            CHECK_EQ(readable(w.typed()), "^\\1bb");
            xkb_state_unref(keyboard);
        }
        xkb_keymap_unref(map);
    }
    xkb_context_unref(context);

    const auto strike = [](std::vector<xkb_keysym_t> keys) {
        DeadKeys dead;
        std::string out;
        char letter[8];
        for (const auto key : keys)
            for (const auto typed : dead.strike(key))
                if (xkb_keysym_to_utf8(typed, letter, sizeof letter) > 0) out += letter;
        return out;
    };
    CHECK_EQ(strike({XKB_KEY_dead_circumflex, XKB_KEY_e, XKB_KEY_e}), "\u00eae");
    CHECK_EQ(strike({XKB_KEY_dead_acute, XKB_KEY_Shift_L, XKB_KEY_A}), "\u00c1");
    CHECK_EQ(strike({XKB_KEY_dead_tilde, XKB_KEY_slash}), "~/");
    CHECK_EQ(strike({XKB_KEY_dead_tilde, XKB_KEY_space, XKB_KEY_slash}), "~/");
    CHECK_EQ(strike({XKB_KEY_dead_circumflex, XKB_KEY_dead_circumflex, XKB_KEY_e}), "^e");
    CHECK_EQ(strike({XKB_KEY_dead_circumflex, XKB_KEY_dead_grave, XKB_KEY_e}), "^\u00e8");
    CHECK_EQ(strike({XKB_KEY_e, XKB_KEY_ampersand}), "e&");

    // The number pad with Num Lock off.
    CHECK_EQ(w.after("", XKB_KEY_KP_Insert) + w.after("", XKB_KEY_KP_Delete), "\\1b[2~\\1b[3~");
    CHECK_EQ(w.after("", XKB_KEY_KP_0) + w.after("", XKB_KEY_KP_Decimal), "0.");
}

// Letters whole and broken, and what terminals understand, with unlikely numbers.
std::string nonsense(std::mt19937& any) {
    const auto one = [&](unsigned of) { return unsigned(any() % of); };
    const auto pick = [&](const auto& list) { return list[one(std::size(list))]; };
    // clang-format off
    static const std::string letters[] = {
        "a", "hello ", "\t", "\r\n", "\n\n\n\n", "\b", "\u4e2d", "\U0001F600", "\u4e2d\u6587", "\u00e4",
        "e\u0301\u0302", "\u200d", "\u2500", "\xff", "\xe4", "\xf0\x9f", "\xed\xa0\x80", "\xf4\x90\x80\x80",
        "\xc0\x9b", "\x7f", "\u009b"};
    static const std::string modes[] = {
        "?1", "?5", "?6", "?7", "?25", "?47", "?1047", "?1048", "?1049", "4", "12", "20"};
    static const std::string rare[] = {
        "\033]4;1;?", "\033]10;?\a", "\033]52;c;?\a", "\033]2;title", "\033P$qm\033\\", "\033_x", "\a",
        "\033\\", "\x0e", "\x0f", "\033)0", "\033(0", "\033(B", "\033c", "\033[!p", "\033[62\"p",
        "\033[61\"p"};
    // clang-format on
    const auto number = [&]() -> std::string {
        static const std::string some[] = {"", "0", "1", "2", "99999"};
        const unsigned which = one(7);
        return which < 5 ? some[which] : std::to_string(which == 5 ? unsigned(any()) : one(120));
    };
    std::string out;
    for (int i = 0; i < 300; ++i) {
        const unsigned kind = one(24);
        if (kind < 8) {
            out += pick(letters);
        } else if (kind < 10) {
            out += std::string(one(130), char('A' + one(26)));
        } else if (kind < 12) {
            out += "\033[" + pick(modes) + (one(2) ? "h" : "l");
        } else if (kind < 14) {
            (out += "\033") += "78MDEHNOZ=>n|}~o"[one(16)];
        } else if (kind < 15) {
            out += pick(rare);
        } else {
            out += "\033[" + number();
            while (!one(3)) out += ";" + number();
            out += "ABCDEFGHIJKLMPSTXZ@`abcdefghilmnpqrstuHHJKmmm"[one(45)];
        }
    }
    return out;
}

// All of that, mixed with everything a person can do.
void anything(int pieces, unsigned seed) {
    std::mt19937 any(seed);
    const auto one = [&](unsigned of) { return unsigned(any() % of); };
    static constexpr Terminal::Size sizes[] = {{80, 15}, {110, 22}, {1, 1}, {2, 1}, {7, 2}, {15, 80}, {3, 5}};
    std::optional<World> world;
    for (int piece = 0; piece < pieces; ++piece) {
        if (piece % 25 == 0) world.emplace();
        Terminal& t = *world->terminal;
        const int before = check_failures;
        world->write(nonsense(any));
        world->check();
        const unsigned what = one(6);
        if (what == 0) t.resize(sizes[one(std::size(sizes))]);
        if (what == 1) t.look_back(int(one(2000)) - 1000);
        if (what == 2) t.open_line(), t.ask("ls", XKB_KEY_Tab), world->typed(), t.answer(), t.cancel_line();
        if (what == 3) t.press(one(2) ? XKB_KEY_Up : XKB_KEY_Page_Down, one(2));
        world->typed();
        world->check();
        // One key is one key, whatever was written before.
        t.press(XKB_KEY_a);
        CHECK_EQ(readable(world->typed()), "a");
        CHECK_EQ(t.lines_back(), 0);
        if (check_failures != before) {
            std::fprintf(stderr, "In piece %d with seed %u\n", piece, seed);
            return;
        }
    }
}
}  // namespace

int main(int count, char** argv) {
    char root[] = "/tmp/noise-XXXXXX";
    setenv("OX62_ROOT", mkdtemp(root), 1);
    std::filesystem::create_directories(std::string(root) + "/run/ox62");
    a_file_that_types();
    letters();
    sizes();
    lines();
    keys();
    anything(count > 1 ? std::atoi(argv[1]) : 200, count > 2 ? unsigned(std::atoi(argv[2])) : 1);
    std::filesystem::remove_all(root);
    return checks_failed();
}
