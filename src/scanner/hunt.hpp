#pragma once
// Walking towards a noise: how strong it is now, whether that's more than a moment ago, and the places that
// were marked.
#include <deque>
#include <optional>
#include <string>
#include <vector>

#include "engine.hpp"

namespace ox::scanner {
class Hunt {
public:
    struct Mark {
        int n = 0;  // from 1 to 9
        Ms at = 0;
        double dbm = 0;
    };
    static constexpr size_t most_marks = 9;
    static constexpr Ms line_ms = 60'000;

    void reading(Ms now, double dbm);
    // Another place on the band: what came before says nothing about it. The marks stay.
    void moved();

    bool mark(Ms now);  // false when there are nine, or nothing was heard yet
    void clear() { marks_.clear(); }

    std::optional<double> now() const;
    enum class Trend { unknown, louder, quieter, same };
    Trend trend() const { return trend_; }
    bool loudest_yet() const { return loudest_yet_; }
    int loudest_mark() const;  // 0 without one
    const std::vector<Mark>& marks() const { return marks_; }
    // The last minute, oldest first, one for each half second.
    std::vector<double> line(Ms now) const;
    std::string words() const;

private:
    struct Half {
        Ms at;  // where it begins
        double sum;
        int count;
        double dbm() const { return sum / count; }
    };
    std::optional<double> mean(Ms from, Ms to) const;
    void compare(Ms now);

    std::deque<Half> halves_;
    std::vector<Mark> marks_;
    Trend trend_ = Trend::unknown;
    bool loudest_yet_ = false;
    std::optional<double> loudest_;
};
}  // namespace ox::scanner
