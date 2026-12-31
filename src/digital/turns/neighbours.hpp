#pragma once
// Who was read where in the last two turns, to know whether somebody else is on the mark.
#include <string>
#include <vector>

#include "digital/reader.hpp"

namespace ox::digital {
class Neighbours {
public:
    // Signals as wide as this, each a turn long, and whose radio it is.
    void follow(float width_hz, double turn_s, const std::string& me);
    void moved() { heard_.clear(); }
    void talking_to(const std::string& call) { partner_ = call; }
    bool talking() const { return !partner_.empty(); }
    void read(const Row& row);
    // now: when the turn began that is running.
    bool on(float mark_hz, double now) const;

private:
    struct Heard {
        double time;
        float hz;
        std::string text;
    };
    float width_hz_ = 50;
    double turn_s_ = 15;
    std::string me_, partner_;
    std::vector<Heard> heard_;
};
}  // namespace ox::digital
