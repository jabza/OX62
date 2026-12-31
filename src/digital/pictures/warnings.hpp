#pragma once
// Ship warnings: messages put together from NavTex's letters, and the list of them.
//
// A message is "ZCZC", the station's letter, the letter of its kind and a number, then the text and "NNNN".
#include <deque>
#include <functional>
#include <string>
#include <vector>

#include "common/bus.hpp"
#include "navtex_letters.hpp"

namespace ox::digital {
struct Warning {
    double time = 0;     // when it began, UTC
    std::string letter;  // of the station. "": it couldn't be read
    char kind = '_';     // its letter
    int number = -1;     // 0 to 99, or -1. 0 is for what is urgent, and different ones can have it
    std::string text;    // "_" for each letter that is missing
    bool complete = false;
};

class NavtexMessages {
public:
    explicit NavtexMessages(std::function<void(Warning)> got) : got_(std::move(got)) {}

    void hear(double time, const NavtexLetter& letter);
    void waited(double time);  // no letter came. After a minute what is there is all
    void end();                // nothing more comes of the one that is coming in

private:
    void begin(double time);
    void read_beginning();

    std::function<void(Warning)> got_;
    std::string last_;  // letters, to find ZCZC and NNNN in
    bool coming_ = false;
    double heard_ = 0;
    int lock_ = 0;
    Warning now_;
};

// The newest 200, for 3 days. The same station, kind and number within 72 hours is there once, in the better
// copy.
class Warnings {
public:
    bool add(Warning w);           // whether the list is another one now
    json list(double time) const;  // newest first

private:
    struct Kept {
        int id;
        Warning warning;
        int readable, missing;  // letters
    };
    std::deque<Kept> all_;  // oldest first
    int id_ = 0;
};
}  // namespace ox::digital
