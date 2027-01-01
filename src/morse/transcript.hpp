#pragma once
// The text of both sides, as Chat shows it: theirs as the reader has it, which can still change at its end,
// and yours as it went out. The box on the main screen shows the end of it: what came since the dial moved.
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "common/bus.hpp"
#include "read_along.hpp"

namespace ox::morse {
class Transcript {
public:
    static constexpr size_t most = 16'000;  // characters, the newest

    // All lines the reader has now, with those it had before.
    void theirs(const std::vector<Line>& lines);
    // What just went out, letter by letter. A pause begins a new line.
    void ours(const std::string& letters, int64_t time);
    void ours_ended() { ours_goes_on_ = false; }
    // From here on it's somebody else, or the same one after a long silence.
    void begin_box();
    void clear();

    json all() const { return lines_from(0); }
    json box() const;  // its last lines: more than three rows of them
    // Callsigns that the reader was sure of, since this moment.
    struct HeardCall {
        std::string call;
        int64_t time;  // of the last line with it
        int times;
    };
    std::vector<HeardCall> calls_since(int64_t time) const;

private:
    struct Said {
        Line line;
        bool yours = false;
    };
    json lines_from(size_t first) const;
    void settle(size_t at);
    void make_room();

    std::vector<Said> lines_;
    size_t box_ = 0;  // the first of these is in the box
    bool ours_goes_on_ = false, word_ended_ = false;
    int64_t ours_time_ = 0;
};
}  // namespace ox::morse
