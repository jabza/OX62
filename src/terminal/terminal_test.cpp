// Opens command lines as Display would, and types in them. terminal_test.sh gives it the two users and the
// socket.
#include "terminal.hpp"

#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>

#include "check.hpp"

using namespace ox;
using Ink = Terminal::Ink;
using Clock = std::chrono::steady_clock;

namespace {
std::string home, shell_program;
constexpr const char* prompt = "ox62@x6200:~$ ";

void write_file(const std::string& name, const std::string& text) {
    const std::string path = home + "/" + name;
    std::ofstream(path, std::ios::binary) << text;
    chmod(path.c_str(), 0755);
}

struct Screen {
    Loop loop;
    int pictures = 0, bells = 0;
    bool ended = false;
    std::optional<Terminal> terminal;

    explicit Screen(Terminal::Size size = {80, 15}) {
        terminal.emplace(
            loop, size,
            Terminal::Events{[this] { ++pictures; }, [this] { ++bells; }, [this] { ended = true; }});
        CHECK(wait([&] { return cursor_line() == prompt; }));
    }

    // Lets everything run until this is so, for up to 10 seconds.
    bool wait(const std::function<bool()>& done) {
        const auto end = Clock::now() + std::chrono::seconds(10);
        while (!done()) {
            if (Clock::now() > end) {
                std::fprintf(stderr, "Waited too long. On the screen:\n%s\n", all().c_str());
                return false;
            }
            sd_event_run(loop.raw(), 20'000);
        }
        return true;
    }
    void rest(int ms) {
        const auto end = Clock::now() + Millis(ms);
        while (Clock::now() < end) sd_event_run(loop.raw(), 1'000);
    }

    std::string line(int row) {
        terminal->update();
        std::string out;
        for (const auto& cell : terminal->row(row))
            if (cell.width) out += cell.letter < 128 ? char(cell.letter) : cell.letter == U'ä' ? 'a' : '#';
        out.erase(out.find_last_not_of(' ') + 1);
        return out;
    }
    std::string all() {
        std::string out;
        for (int row = 0; row < terminal->size().rows; ++row) out += line(row) + '\n';
        return out;
    }
    std::string cursor_line() {
        const auto at = terminal->cursor();
        return at ? line(at->row).append(80, ' ').substr(0, size_t(at->column)) : "";
    }
    bool shows(const std::string& text) { return ("\n" + all()).find(text) != std::string::npos; }

    void enter(const std::string& line) { terminal->run(line); }
    // Runs one line on an empty screen and waits for the next prompt. What it writes begins in row 1. Each
    // wait is for something that wasn't so before.
    void run_line(const std::string& line) {
        const auto prompt_at = [&](bool top) {
            wait([&] { return cursor_line() == prompt && (terminal->cursor()->row == 0) == top; });
        };
        if (terminal->cursor()->row == 0) enter(""), prompt_at(false);
        enter("clear");
        prompt_at(true);
        enter(line);
        prompt_at(false);
    }
    void run(const std::string& lines) {
        write_file("lines", lines + "\n");
        run_line(". ./lines");
    }
    // The cell where this text begins.
    Terminal::Cell at(const std::string& text) {
        for (int row = 0; row < terminal->size().rows; ++row) {
            const size_t column = line(row).find(text);
            if (column != std::string::npos) return terminal->row(row)[column];
        }
        CHECK_EQ(text, "on the screen");
        return {};
    }
};

void normal_programs() {
    Screen s;
    // Who, where, and with what.
    s.run("id -un; tty; stty size; echo $0 $HOME $TERM $LANG");
    CHECK_EQ(s.line(1), "ox62");
    CHECK(s.line(2).starts_with("/dev/pts/"));
    CHECK_EQ(s.line(3), "15 80");
    CHECK_EQ(s.line(4), "-bash " + home + " xterm-256color C.UTF-8");
    // Nothing else is open: 3 is the folder that ls reads. And nothing of what started it is in the
    // environment.
    s.run("ls -x /proc/self/fd; env | grep -c -E 'OX62|LISTEN|PAGER'; : > /dev/tty && echo mine");
    CHECK_EQ(s.line(1), "0  1  2  3");
    CHECK_EQ(s.line(2), "0");
    CHECK_EQ(s.line(3), "mine");

    s.run("printf 'one\\ttwo\\n%05d\\n' 42; seq 3 | tac | tr '\\n' ' '; echo; yes | head -n 1");
    CHECK_EQ(s.line(1), "one     two");
    CHECK_EQ(s.line(2), "00042");
    CHECK_EQ(s.line(3), "3 2 1");
    CHECK_EQ(s.line(4), "y");

    write_file("poem", "first\nsecond\nthird\n");
    s.enter("vi poem");
    CHECK(s.wait([&] { return s.shows("\nthird\n~\n"); }));
    CHECK_EQ(s.terminal->running().substr(0, 2), "vi");
    CHECK(!s.terminal->secret());
    s.terminal->press(XKB_KEY_Down);
    s.terminal->run("oand a half");
    s.terminal->press(XKB_KEY_Escape);
    CHECK(s.wait([&] { return s.shows("\nsecond\nand a half\n\nthird\n"); }));
    s.terminal->run(":q!");
    CHECK(s.wait([&] { return s.cursor_line() == prompt; }));
    CHECK(!s.shows("third"));  // the screen from before is back
    CHECK_EQ(s.terminal->running(), "");

    s.enter("less poem");
    CHECK(s.wait([&] { return s.shows("\nthird\n"); }));
    s.enter("q");
    CHECK(s.wait([&] { return s.cursor_line() == prompt; }));
    s.enter("top -d 1");
    CHECK(s.wait([&] { return s.shows("PID"); }));
    CHECK(s.wait([&] { return s.terminal->running() == "top"; }));
    s.terminal->press(XKB_KEY_c, true);
    CHECK(s.wait([&] { return s.cursor_line() == prompt; }));
}

void letters_and_colours() {
    Screen s;
    s.run(
        "printf 'plain \\033[1mbold\\033[0m \\033[2mfaint\\033[0m \\033[31mred\\033[0m "
        "\\033[1;32mgreen\\033[0m "
        "\\033[93myellow\\033[0m \\033[34mblue\\033[0m \\033[90mgrey\\033[0m \\033[4munder\\033[0m\\n'");
    CHECK(s.at("plain").ink == Ink::text && !s.at("plain").bold && !s.at("plain").reversed);
    CHECK(s.at("bold").ink == Ink::bold && s.at("bold").bold);
    CHECK(s.at("faint").ink == Ink::dim);
    CHECK(s.at("red").ink == Ink::red);
    CHECK(s.at("green").ink == Ink::green && s.at("green").bold);
    CHECK(s.at("yellow").ink == Ink::yellow);
    CHECK(s.at("blue").ink == Ink::low);
    CHECK(s.at("grey").ink == Ink::dim);
    CHECK(s.at("under").underlined);

    // Any other colour is the nearest of ours, and letters on a ground of their own colour can still be read.
    s.run(
        "printf '\\033[38;5;196mred\\033[38;2;250;150;0mamber\\033[38;2;0;200;90mgreen\\033[38;5;250mgrey"
        "\\033[38;2;0;0;0mblack\\033[0;44;34mhidden\\033[0;40;97mwhite\\033[0;7mturned\\033[0;30;47;"
        "7mtwice\\n\\033[0m'");
    CHECK(s.at("red").ink == Ink::red && !s.at("red").reversed);
    CHECK(s.at("amber").ink == Ink::yellow);
    CHECK(s.at("green").ink == Ink::green);
    CHECK(s.at("grey").ink == Ink::text);
    CHECK(s.at("black").ink == Ink::mute && !s.at("black").reversed);
    CHECK(s.at("hidden").ink == Ink::low && s.at("hidden").reversed);
    CHECK(s.at("white").ink == Ink::bold && !s.at("white").reversed);
    CHECK(s.at("turned").ink == Ink::text && s.at("turned").reversed);
    CHECK(s.at("twice").ink == Ink::text && !s.at("twice").reversed);

    // A letter of two bytes, one of three and one of four, each cut in two by a pause. Half a letter is a
    // sign of its own, and takes nothing with it.
    s.run(
        "for b in 303 244 342 202 254 360 237 222 241; do printf \"\\\\$b\"; sleep 0.04; done; printf '\\303 "
        "x\\n'");
    const auto cells = s.terminal->row(1);
    CHECK_EQ(uint32_t(cells[0].letter), uint32_t(U'ä'));
    CHECK_EQ(uint32_t(cells[1].letter), uint32_t(U'€'));
    CHECK_EQ(uint32_t(cells[2].letter), 0x1F4A1u);
    CHECK_EQ(int(cells[2].width), 2);
    CHECK_EQ(int(cells[3].width), 0);
    CHECK_EQ(uint32_t(cells[4].letter), 0xFFFDu);
    CHECK_EQ(uint32_t(cells[5].letter), uint32_t(U' '));
    CHECK_EQ(uint32_t(cells[6].letter), uint32_t(U'x'));
    // The frames of whiptail and top, as old programs write them.
    s.run("printf '\\033(0lqk\\033(B\\n'");
    CHECK_EQ(uint32_t(s.terminal->row(1)[0].letter), uint32_t(U'┌'));
    CHECK_EQ(uint32_t(s.terminal->row(1)[1].letter), uint32_t(U'─'));
}

void what_changed() {
    Screen s;
    s.run("true");
    s.terminal->update();
    CHECK(s.terminal->update().empty());
    s.enter("echo hello");
    CHECK(s.wait([&] { return s.pictures && s.shows("\nhello\n"); }));
    s.terminal->update();
    s.enter("printf '\\0337\\033[9;1Hx\\0338'");
    s.rest(300);
    const auto rows = s.terminal->update();
    CHECK(std::find(rows.begin(), rows.end(), 8) != rows.end());
    CHECK(std::find(rows.begin(), rows.end(), 0) == rows.end());

    // At most one a second, and it comes at once.
    s.bells = 0;
    s.run("printf '\\a\\a\\a'; sleep 0.1; printf '\\a'");
    CHECK_EQ(s.bells, 1);
}

void looking_back() {
    Screen s;
    s.run("seq 2000");
    CHECK_EQ(s.line(13), "2000");
    s.terminal->look_back(120);
    CHECK_EQ(s.terminal->lines_back(), 120);
    CHECK_EQ(s.line(13), "1880");
    CHECK(!s.terminal->cursor());
    // What comes meanwhile doesn't move it.
    write_file("later", "#!/bin/sh\nsleep 0.3; seq 50\n");
    s.terminal->look_back(-120);
    s.run("seq 100; ./later & sleep 0.1");
    s.terminal->look_back(20);
    const std::string before = s.all();
    s.rest(600);
    CHECK(s.all() == before);
    CHECK(s.terminal->lines_back() >= 70);
    // No further than the 1,000 lines that are kept.
    s.terminal->look_back(5000);
    CHECK_EQ(s.terminal->lines_back(), 1000);
    // Typing goes back to the end. Shift alone isn't typing.
    s.terminal->press(XKB_KEY_Shift_L);
    CHECK_EQ(s.terminal->lines_back(), 1000);
    s.terminal->press(XKB_KEY_x);
    CHECK_EQ(s.terminal->lines_back(), 0);
}

void keys() {
    Screen s;
    s.enter("cat -v");
    CHECK(s.wait([&] { return s.terminal->running() == "cat"; }));
    for (const auto key :
         {XKB_KEY_Up, XKB_KEY_Home, XKB_KEY_Page_Down, XKB_KEY_F1, XKB_KEY_F10, XKB_KEY_Escape})
        s.terminal->press(xkb_keysym_t(key));
    s.terminal->press(XKB_KEY_Return);
    CHECK(s.wait([&] { return s.shows("\n^[[A^[[H^[[6~^[OP^[[21~^[\n"); }));

    // A German keyboard: Y and Z are the other way round, the @ is on Q with Alt Gr, and ä takes two bytes.
    xkb_context* context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    const xkb_rule_names names{"evdev", "pc105", "de", "", ""};
    xkb_keymap* map = xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    xkb_state* keyboard = xkb_state_new(map);
    const auto strike = [&](int code, int with = 0) {
        for (const int key : {with, code})
            if (key) {
                xkb_state_update_key(keyboard, xkb_keycode_t(key + 8), XKB_KEY_DOWN);
                s.terminal->key(keyboard, key);
            }
        for (const int key : {code, with})
            if (key) xkb_state_update_key(keyboard, xkb_keycode_t(key + 8), XKB_KEY_UP);
    };
    strike(KEY_Z);
    strike(KEY_Z, KEY_LEFTSHIFT);
    strike(KEY_Q, KEY_RIGHTALT);
    strike(KEY_APOSTROPHE);
    strike(KEY_A);
    strike(KEY_APOSTROPHE);
    strike(KEY_BACKSPACE);  // the whole ä
    strike(KEY_B, KEY_LEFTALT);
    strike(KEY_ENTER);
    CHECK(s.wait([&] { return s.shows("\nyY@M-CM-$a^[b\n"); }));
    strike(KEY_C, KEY_LEFTCTRL);
    CHECK(s.wait([&] { return s.cursor_line() == prompt; }));
    xkb_state_unref(keyboard);
    xkb_keymap_unref(map);
    xkb_context_unref(context);
}

// A whole line from the keyboard on the screen, with the shell's help.
void whole_lines() {
    write_file("listen_to_20m.sh", "#!/bin/sh\necho listening to $1\nsleep 60\n");
    write_file("listen_to_40m.sh", "#!/bin/sh\necho no\n");
    Screen s;
    Terminal& t = *s.terminal;
    CHECK_EQ(t.open_line(), prompt);
    const auto answers = [&](const std::string& want) { return s.wait([&] { return t.answer() == want; }); };
    t.ask("./lis", XKB_KEY_Tab);
    CHECK(answers("./listen_to_"));
    // Twice, and the shell writes the choices and the line again below them.
    t.ask("./listen_to_", XKB_KEY_Tab);
    t.press(XKB_KEY_Tab);
    CHECK(s.wait([&] { return s.shows("40m.sh"); }));
    CHECK(answers("./listen_to_"));
    t.ask("./listen_to_2", XKB_KEY_Tab);
    CHECK(answers("./listen_to_20m.sh "));
    t.run("./listen_to_20m.sh 'the band, which is a very long word, much longer than the line it is on'");
    CHECK(s.wait(
        [&] { return s.shows("\nlistening to the band, which is a very long word, much longer than"); }));
    CHECK(s.wait([&] { return t.running() == "listen_to_20m.sh"; }));  // the kernel keeps only 15 letters
    t.press(XKB_KEY_c, true);
    CHECK(s.wait([&] { return s.cursor_line() == prompt; }));
    s.enter("echo one");
    CHECK(s.wait([&] { return s.shows("\none\n") && s.cursor_line() == prompt; }));

    // The command before, and the one before that, which goes on in a second row.
    t.open_line();
    t.ask("", XKB_KEY_Up);
    CHECK(answers("echo one"));
    t.ask("", XKB_KEY_Up);
    CHECK(answers(
        "./listen_to_20m.sh 'the band, which is a very long word, much longer than the line it is on'"));
    t.cancel_line();
    CHECK(s.wait([&] { return s.cursor_line() == prompt; }));
}

void passwords() {
    Screen s;
    CHECK(!s.terminal->secret());
    s.enter("read -s -p 'Password: ' word; echo; echo ${#word}");
    // Both: the echo is off a moment before the words are here.
    CHECK(s.wait([&] { return s.terminal->secret() && s.cursor_line() == "Password: "; }));
    CHECK_EQ(s.terminal->open_line(), "Password: ");
    s.terminal->run("hidden");
    CHECK(s.wait([&] { return s.shows("\n6\n"); }));
    CHECK(!s.shows("hidden"));
    CHECK(!s.terminal->secret());
    // Not even when a program asks the terminal itself to show what is typed.
    s.enter("printf '\\033[12l'; read -s -p 'Again: ' word");
    CHECK(s.wait([&] { return s.terminal->secret(); }));
    for (const char letter : std::string("hidden")) s.terminal->press(xkb_keysym_t(letter));
    s.rest(100);
    CHECK_EQ(s.cursor_line(), "Again: ");
}

// What a program leaves behind when it's ended in the middle, or a file that isn't text.
void left_behind() {
    Screen s;
    s.run("printf '\\033(0\\033)0\\016\\033[31m\\033[?25l'");
    s.run("echo still here");
    CHECK_EQ(s.line(1), "still here");
    CHECK(s.at("still").ink == Ink::text);
    CHECK(s.terminal->cursor().has_value());
}

// Ctrl C, the button Stop, when a program reads nothing and there is no room for another key.
void stops() {
    Screen s;
    s.enter("stty raw -echo isig; sleep 100");
    CHECK(s.wait([&] { return s.terminal->running() == "sleep"; }));
    for (int i = 0; i < 100; ++i) s.terminal->run(std::string(1000, 'x'));
    s.terminal->press(XKB_KEY_c, true);
    CHECK(s.wait([&] { return s.terminal->running().empty(); }));
}

// What a program asks the terminal gets a number for an answer, or none.
void questions() {
    Screen s;
    const auto ask = [&](const std::string& what) {
        s.run("stty -icanon -echo min 0 time 2; printf '" + what +
              "'; dd bs=99 count=1 2>/dev/null | cat -v; echo '|'; "
              "stty sane");
        return s.line(1);
    };
    CHECK_EQ(ask("\\033[6n"), "^[[2;1R|");
    CHECK_EQ(ask("\\033[5n"), "^[[0n|");
    CHECK(ask("\\033[c").starts_with("^[[?"));
    // The title, the clipboard, colours, settings, and "who are you", which some terminals let a program
    // choose.
    for (const std::string question : {"\\033]2;rm -rf ~\\a\\033[21t", "\\033]52;c;?\\a", "\\033]10;?\\a",
                                       "\\033]4;1;?\\a", "\\033P$qm\\033\\\\", "\\005"})
        CHECK_EQ(ask(question), "|");
}

void sizes() {
    Screen s;
    write_file("draw",
               "#!/bin/bash\nwhile :; do printf '\\033[%d;%dH%s' $((RANDOM % 25)) $((RANDOM % 120)) '┌─ä─┐ "
               "and more'; done\n");
    s.enter("./draw");
    for (int i = 0; i < 60; ++i) {
        s.rest(5);
        s.terminal->resize(i % 3 == 0   ? Terminal::Size{110, 22}
                           : i % 3 == 1 ? Terminal::Size{80, 15}
                                        : Terminal::Size{7, 2});
        s.terminal->look_back(i % 5 - 2);
        s.terminal->update();
        CHECK_EQ(int(s.terminal->row(s.terminal->size().rows - 1).size()), s.terminal->size().columns);
    }
    s.terminal->resize({110, 22});
    CHECK_EQ(s.terminal->update().size(), 22u);
    s.terminal->press(XKB_KEY_c, true);
    s.rest(200);
    s.run("clear; stty size");
    CHECK(s.shows("22 110\n"));
}

long resident_kb() {
    std::ifstream file("/proc/self/statm");
    long all, resident;
    file >> all >> resident;
    return resident * (sysconf(_SC_PAGESIZE) / 1024);
}

// Programs that never stop. Display goes on, the last state shows, and Ctrl C still gets through at once.
void floods() {
    write_file("yes.sh", "#!/bin/sh\nexec yes\n");
    // As much scrolling as a line can ask for, letters with ever new piles of accents, questions, and no
    // sense at all.
    std::string scroll, accents, asks, noise;
    for (int i = 0; i < 20'000; ++i) scroll += "\033[99S";
    for (int i = 0; i < 200'000; ++i) {
        const int n = i % 112 + (i / 112 % 7) * 13 + i / 784;
        accents += i % 9 ? std::string{char(0xCC), char(0x80 + n % 48)} : "e";
    }
    for (int i = 0; i < 50'000; ++i) asks += "\033[6n\033[c";
    std::srand(1);
    for (int i = 0; i < 300'000; ++i) {
        const int kind = std::rand() % 8;
        noise += kind == 0   ? "\033["
                 : kind == 1 ? "\033"
                 : kind == 2 ? std::to_string(std::rand() % 200) + ";"
                             : std::string(1, char(std::rand()));
    }
    write_file("scroll", scroll);
    write_file("accents", accents);
    write_file("asks", asks);
    write_file("noise", noise);

    for (const std::string line :
         {"./yes.sh", "while cat scroll; do :; done", "while cat accents; do :; done",
          "while cat asks; do :; done", "while cat noise; do :; done"}) {
        Screen s;
        s.enter(line);
        s.rest(200);
        const long before = resident_kb();
        s.pictures = 0;
        const auto start = Clock::now();
        const clock_t used = clock();
        auto longest = Clock::duration::zero();
        for (auto last = start; last - start < std::chrono::seconds(1);) {
            sd_event_run(s.loop.raw(), 1'000);
            const auto now = Clock::now();
            longest = std::max(longest, now - last), last = now;
        }
        const double busy = double(clock() - used) / CLOCKS_PER_SEC * 100;
        CHECK(s.pictures <= 65);
        CHECK(s.pictures >= 5);  // on a very busy computer, too
        const long grown = resident_kb() - before;
        CHECK(grown < 12'000);
        std::printf("%-32s %3d rounds in 1 s, %4.1f %% of a processor, longest %.1f ms, %ld KB more memory\n",
                    line.c_str(), s.pictures, busy,
                    std::chrono::duration<double, std::milli>(longest).count(), grown);
        const auto pressed = Clock::now();
        // What came as an answer was typed, as far as the shell knows, so there may be something on its line.
        s.terminal->press(XKB_KEY_c, true);
        CHECK(s.wait([&] { return s.terminal->running().empty(); }));
        CHECK(Clock::now() - pressed < std::chrono::seconds(5));
    }
}

// Also when nobody has collected it yet, which is up to this computer.
bool gone(pid_t pid) {
    std::ifstream file("/proc/" + std::to_string(pid) + "/stat");
    std::string line;
    if (!std::getline(file, line)) return true;
    return line.substr(line.rfind(')') + 1).starts_with(" Z");
}

// Everything ends with the shell, and the shell with Display.
void ends() {
    {
        Screen s;
        s.enter("exit");
        CHECK(s.wait([&] { return s.ended; }));
        CHECK(s.terminal->ended());
        CHECK_EQ(s.terminal->running(), "");
        s.terminal->run("nobody reads this");
        s.terminal->resize({110, 22});
    }
    write_file("listen.sh", "#!/bin/sh\nsleep 100\n");
    {
        Screen s;
        s.enter("sh listen.sh");
        CHECK(s.wait([&] { return s.terminal->running() == "listen.sh"; }));
    }
    {
        Screen s;
        s.run("./listen.sh & echo $$ $!");
        CHECK(s.wait([&] { return s.terminal->running() == "listen.sh"; }));
        int shell = 0, script = 0;
        CHECK_EQ(std::sscanf(s.line(1).c_str(), "%d %d", &shell, &script), 2);
        CHECK(!gone(shell) && !gone(script));
        s.terminal.reset();
        for (int i = 0; i < 100 && !(gone(shell) && gone(script)); ++i) s.rest(50);
        CHECK(gone(shell));
        CHECK(gone(script));
    }
}

// How the program ends when this is what comes over the connection. 0 would mean that it took it.
int given(const std::vector<int>& ends, bool a_byte = true) {
    int pair[2];
    socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair);
    const pid_t child = fork();
    if (!child) {
        dup2(pair[1], 0);
        close(2);
        open("/dev/null", O_WRONLY);
        execl(shell_program.c_str(), "terminal-shell", nullptr);
        _exit(99);
    }
    char byte = 0;
    iovec data{&byte, 1};
    alignas(cmsghdr) char room[CMSG_SPACE(4 * sizeof(int))] = {};
    msghdr message{};
    message.msg_iov = &data;
    message.msg_iovlen = 1;
    if (!ends.empty()) {
        message.msg_control = room;
        message.msg_controllen = CMSG_SPACE(ends.size() * sizeof(int));
        cmsghdr* part = CMSG_FIRSTHDR(&message);
        part->cmsg_level = SOL_SOCKET;
        part->cmsg_type = SCM_RIGHTS;
        part->cmsg_len = CMSG_LEN(ends.size() * sizeof(int));
        std::copy(ends.begin(), ends.end(), reinterpret_cast<int*>(CMSG_DATA(part)));
    }
    if (a_byte) CHECK_EQ(sendmsg(pair[0], &message, 0), 1);
    close(pair[0]);
    close(pair[1]);
    int status = 0;
    waitpid(child, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

void refusals() {
    const int ours = posix_openpt(O_RDWR | O_NOCTTY);
    unlockpt(ours);
    const int theirs = open(ptsname(ours), O_RDWR | O_NOCTTY),
              half = open(ptsname(ours), O_RDONLY | O_NOCTTY);
    const int file = open("/dev/null", O_RDWR);
    CHECK_EQ(given({}, false), 1);  // only a connection
    CHECK_EQ(given({}), 1);
    CHECK_EQ(given({file}), 1);
    CHECK_EQ(given({ours}), 1);
    CHECK_EQ(given({half}), 1);
    CHECK_EQ(given({theirs, theirs}), 1);
    CHECK_EQ(given({theirs, file, file}), 1);
    for (const int fd : {ours, theirs, half, file}) close(fd);

    setenv("OX62_ROOT", "/nowhere", 1);
    Loop loop;
    std::string said;
    try {
        Terminal none(loop, {80, 15}, {});
    } catch (const std::runtime_error& error) {
        said = error.what();
    }
    CHECK_EQ(said, "The command line couldn't be started.");
}

// As the radio's own service, in units_test.sh: what the user ox62 can reach, and what the rest of the radio
// is spared.
void as_a_service() {
    home = "/data/home/ox62";
    // Display can't put a file in that home, so everything is typed. Gives the last line before the next
    // prompt.
    const auto last_line = [](Screen& s, const std::string& line) {
        s.run_line(line);
        return s.line(s.terminal->cursor()->row - 1);
    };
    const auto try_it = [&](Screen& s, const std::string& line) {
        return last_line(s, "(" + line + ") >/dev/null 2>&1 && echo yes || echo no");
    };
    Screen s;
    for (const char* can :
         {"touch ~/mine", "test $PWD = $HOME -a $HOME = /data/home/ox62", "touch /tmp/mine",
          "cat /proc/1/stat", "ls /etc/systemd", "echo 'echo hi' > ~/s; sh ~/s",
          "test $(ls /proc | grep -c '^[0-9]') -gt 5", "test $(ulimit -c) = 0", "journalctl -n 1 | grep .",
          "id | grep 'uid=1000(ox62) gid=100(users)'", "grep -q '^NoNewPrivs:.1$' /proc/self/status",
          "grep -q '^CapBnd:.0*$' /proc/self/status", "cp /bin/ls ~/; ~/ls",
          "grep terminal.slice/terminal@ /proc/self/cgroup"})
        if (try_it(s, can) != "yes") CHECK_EQ(std::string("can ") + can, "yes");
    for (const char* cannot : {"touch /etc/mine",
                               "touch /usr/mine",
                               "touch /var/lib/mine",
                               "python3 -c 'import socket; socket.socket(1).connect(\"/run/ox62/terminal\")'",
                               "chmod 4755 ~/s",
                               "chmod g+s ~/s",
                               "unshare -U true",
                               "unshare -m true",
                               "mount -t tmpfs x /mnt",
                               "su -c true",
                               "chrt -f 1 true",
                               "dmesg",
                               "ls /dev | grep -E '^(mmc|sd|vd|loop|i2c|snd|gpio|input|dri|tty[0-9S])'",
                               "mknod ~/disk b 179 0",
                               "echo 1 > /proc/sys/kernel/panic",
                               "kill 1",
                               "systemctl start after.service",
                               "nsenter -t 1 -m true",
                               "echo $$ > /sys/fs/cgroup/cgroup.procs",
                               "date -s 12:00",
                               "python3 -c 'import socket; socket.socket(17, 3)'"})
        if (try_it(s, cannot) != "no") CHECK_EQ(std::string("can ") + cannot, "no");
    // Too many programs, and too much memory. The shell gets over both. Not where the limits don't hold, as
    // this would take that memory from the whole computer.
    if (try_it(s, "grep -qx 268435456 /sys/fs/cgroup/terminal.slice/memory.max") == "yes") {
        CHECK_EQ(try_it(s, "! (for i in $(seq 100); do sleep 1 & done) 2>&1 | grep -q unavailable"), "no");
        s.rest(1500);
        CHECK_EQ(try_it(s, "head -c 400M /dev/zero | tail"), "no");
        CHECK_EQ(try_it(s, "true"), "yes");
    } else {
        std::puts("This computer has no memory limits for a system inside another, so those weren't tried.");
    }

    // Display can see what runs, for the question at Close.
    s.enter("sleep 100");
    CHECK(s.wait([&] { return s.terminal->running() == "sleep"; }));
    s.terminal->press(XKB_KEY_c, true);
    CHECK(s.wait([&] { return s.terminal->running().empty(); }));

    // Close ends what left the shell's own session, too.
    const int left = std::atoi(
        last_line(s, "(setsid nohup sleep 1000 >/dev/null 2>&1 &); sleep 0.2; pgrep -u ox62 -x sleep")
            .c_str());
    CHECK(left > 0 && !gone(left));
    s.terminal.reset();
    for (int i = 0; i < 100 && !gone(left); ++i) s.rest(50);
    CHECK(gone(left));

    Screen deaf;
    deaf.enter("trap '' HUP TERM; while :; do sleep 1; done");
    deaf.rest(500);
}
}  // namespace

int main(int count, char** argv) {
    if (count == 1) {
        as_a_service();
        return checks_failed();
    }
    home = argv[1];
    shell_program = argv[2];
    normal_programs();
    letters_and_colours();
    what_changed();
    looking_back();
    keys();
    whole_lines();
    passwords();
    left_behind();
    stops();
    questions();
    sizes();
    floods();
    ends();
    refusals();
    return checks_failed();
}
