#pragma once
// The text on the screen: what was read, and what went out from here.
#include <cstdint>
#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "common/bus.hpp"

namespace ox::digital::text {
class Page {
public:
    // As it comes. "\n" and "\r" end a line, and "\b" takes a letter back.
    void read(double time, const std::string& text);
    void sent(double time, const std::string& text);
    void end_line() { open_ = false; }

    // Every place in the newest text where this callsign stands is one from now on.
    void found(const std::string& call);
    // The radio is on another frequency from here on.
    void moved(double time, int64_t hz);

    json lines() const;

private:
    struct Line {
        double time = 0;
        std::string text;
        bool yours = false;
        int64_t hz = 0;                                // it only says where the radio is from here on
        std::vector<std::pair<size_t, size_t>> calls;  // where they begin, and how long they are
    };
    void write(double time, const std::string& text, bool yours);
    void put(double time, char c, bool yours);

    std::deque<Line> lines_;
    bool open_ = false;  // more can be written in the last one
    double newest_ = 0;
    size_t size_ = 0;  // characters
};
}  // namespace ox::digital::text
