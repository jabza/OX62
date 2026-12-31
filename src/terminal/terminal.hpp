#pragma once
// The command line of the Terminal app, without the drawing. Display makes both ends of a terminal, keeps
// one, and hands the other to the program in shell.cpp, which runs as the ordinary user ox62. libtsm does
// what a terminal does.
#include <xkbcommon/xkbcommon.h>

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "common/loop.hpp"
#include "dead_keys.hpp"

struct tsm_screen;
struct tsm_vte;

namespace ox {
class Terminal {
public:
    struct Size {
        int columns, rows;
        bool operator==(const Size&) const = default;
    };
    // What a letter is drawn with: always one of these, so no program can choose a colour that can't be read.
    // The last four go from text_mute to text_value in even steps: black, blue, magenta and cyan.
    enum class Ink : uint8_t { text, bold, dim, red, yellow, green, mute, low, middle, high };
    struct Cell {
        char32_t letter = U' ';
        Ink ink = Ink::text;
        bool bold = false, underlined = false;
        bool reversed = false;  // the ground is in ink, and the letter in the colour behind it
        uint8_t width = 1;      // 2 for a wide sign, and 0 for the cell it covers
        bool operator==(const Cell&) const = default;
    };
    struct Place {
        int column, row;
    };
    // Only `ended` may close the terminal it comes from.
    struct Events {
        std::function<void()> changed;  // there is something new to draw, at most 60 times a second
        std::function<void()> bell;     // at most once a second
        std::function<void()> ended;    // the shell is gone, and nothing can be typed any more
    };

    // Throws std::runtime_error, with a sentence for the screen, when there is no shell to be had.
    Terminal(Loop& loop, Size size, Events events);
    // Hangs up. Everything that ran in it ends.
    ~Terminal();
    Terminal(const Terminal&) = delete;
    Terminal& operator=(const Terminal&) = delete;

    void resize(Size size);
    Size size() const { return size_; }

    // From a real keyboard: what xkbcommon knows about it, and the kernel's number for the key.
    void key(xkb_state* keyboard, int code);
    // One of the Keys on the screen: XKB_KEY_Up, or XKB_KEY_c with control.
    void press(xkb_keysym_t key, bool control = false);

    // The keyboard on the screen writes a whole line first. open_line() gives its title, and the next two
    // what the shell makes of a line so far: with XKB_KEY_Tab it completes it, with XKB_KEY_Up it has the
    // command before. The answer comes with one of the next `changed`. It's nothing when it can't be found.
    std::string open_line();
    void ask(std::string_view line, xkb_keysym_t key);
    std::optional<std::string> answer() const;
    void run(std::string_view line);
    void cancel_line();

    // Works out the screen again, and gives the rows that look different since the last time.
    std::vector<int> update();
    std::span<const Cell> row(int row) const;
    std::optional<Place> cursor() const;  // nothing while a program hides it, or it's out of sight

    void look_back(int lines);  // and forward, when it's less than 0
    int lines_back() const;

    bool secret() const;          // a password is being typed: the program shows nothing of it
    std::string running() const;  // "listen.sh", what would end with the shell. Empty: nothing
    bool ended() const { return ended_; }

private:
    void hand_over();
    void read();
    void send(std::string_view text);
    void type(xkb_keysym_t key, unsigned held);
    std::vector<Cell> look() const;
    std::optional<Place> place() const;
    std::string text(const std::vector<Cell>& cells, Place from, Place to) const;

    Loop& loop_;
    Size size_;
    Events events_;
    struct End {
        int fd = -1;
        ~End();
    } end_;  // ours, of the terminal
    std::unique_ptr<tsm_screen, void (*)(tsm_screen*)> screen_;
    std::unique_ptr<tsm_vte, void (*)(tsm_vte*)> vte_;
    Loop::Id next_ = 0;     // what wakes us: something to read, or the time to read on
    bool reading_ = false;  // what libtsm has to say is an answer to a program, not a key
    bool ended_ = false;
    std::chrono::steady_clock::time_point last_bell_{};
    DeadKeys dead_keys_;
    std::vector<Cell> cells_;
    bool all_new_ = true;  // every row looks different, as after another size
    std::string prompt_;
    bool asked_ = false;  // the shell has part of the line already
};
}  // namespace ox
