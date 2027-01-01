// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in January
// 2027.
//   src/birdie.c: Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF

#pragma once
// The search for the false signals that the radio makes itself. With the antenna unplugged, a thin line that
// stays where it is can only be one of those.
//
// It looks at each place twice, with the dial a little aside the second time. What moves along with the dial
// comes from the tuning and not from one frequency, and what was hidden under the receiver's own spike in the
// middle is seen the second time. From OpenX6X00's src/birdie.c, which didn't move and missed those.
#include <optional>
#include <string>
#include <vector>

#include "engine.hpp"
#include "picture.hpp"

namespace ox::scanner {
struct Birdie {
    int64_t hz = 0;
    double dbm = 0;
};

// Every part of the spectrum that the radio receives and that somebody uses.
struct Stretch {
    std::string name;  // "20m", "aircraft", "ships"
    int64_t from_hz = 0, to_hz = 0;
};
std::vector<Stretch> used_stretches(int region);

// The lines that are in both pictures at the same frequency, and those that only one of them can see.
std::vector<Birdie> in_both(const Line& a, const Line& b);

class BirdieSearch {
public:
    // More than this can't be birdies: then the antenna was still plugged in.
    static constexpr size_t most = 200;

    // span_hz is how wide a picture is.
    BirdieSearch(std::vector<Stretch> where, double span_hz, Ms now);

    int64_t hz() const;  // where the radio has to be now
    // A picture. True when the radio has to go to another hz(), or when it's done.
    bool line(Ms now, const Line& l);
    // Every now and then, for when no pictures come. The same answer.
    bool tick(Ms now);

    bool done() const { return at_ >= steps_.size(); }
    const std::string& where() const;
    int percent() const;
    std::optional<int> left_s(Ms now) const;  // once it has seen how long one takes
    const std::vector<Birdie>& found() const { return found_; }

private:
    struct Step {
        size_t stretch;
        int64_t hz;
    };
    void next(Ms now);
    void add(const std::vector<Birdie>& some);

    std::vector<Stretch> where_;
    std::vector<Step> steps_;
    double span_hz_;
    size_t at_ = 0;
    bool second_ = false;
    Line first_;
    Ms began_, tuned_;
    std::vector<Birdie> found_;
};
}  // namespace ox::scanner
