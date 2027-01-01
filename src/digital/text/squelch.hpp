#pragma once
// Shows letters only while a signal can be read. It opens after a few good letters in a row, which are then
// shown too, and closes later than it opens. So noise stays blank, and a line goes on through a fade.
#include <algorithm>
#include <utility>
#include <vector>

#include "decoder.hpp"

namespace ox::digital::text {
class Squelch {
public:
    struct Marks {  // for how well it can be read, and for the letter itself
        float close, close_sure, open, open_sure;
        size_t letters;  // in a row to open
    };
    static constexpr Marks psk = {.38f, .35f, .5f, .5f, 3};
    static constexpr Marks rtty = {.58f, .45f, .65f, .65f, 5};
    // Olivia's decoder says nothing by itself when it isn't certain.
    static constexpr Marks olivia = {0, 0, 0, 0, 1};

    explicit Squelch(const Marks& marks) : marks_(marks) {}

    // The letters that can be shown now: none, this one, or this one and those that waited for it.
    std::vector<Letter> put(const Letter& letter) {
        if (letter.heard < marks_.close) open_ = false;
        if (letter.heard < marks_.close || letter.sure < marks_.close_sure) {
            waiting_.clear();
            return {};
        }
        if (open_) return {letter};
        if (letter.too_early) return {};
        waiting_.push_back(letter);
        if (waiting_.size() > marks_.letters) waiting_.erase(waiting_.begin());
        if (waiting_.size() < marks_.letters || letter.heard < marks_.open || letter.sure < marks_.open_sure)
            return {};
        open_ = true;
        // The first ones may still be noise from before it began.
        std::vector<Letter> read = std::exchange(waiting_, {});
        read.erase(read.begin(), std::find_if(read.begin(), read.end(),
                                              [&](const Letter& l) { return l.sure >= marks_.open_sure; }));
        return read;
    }
    bool is_open() const { return open_; }
    void close() {
        open_ = false;
        waiting_.clear();
    }

private:
    Marks marks_;
    bool open_ = false;
    std::vector<Letter> waiting_;
};
}  // namespace ox::digital::text
