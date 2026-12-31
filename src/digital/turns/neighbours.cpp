#include "neighbours.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace ox::digital {
namespace {
constexpr double turns = 2;

bool has_word(const std::string& text, const std::string& word) {
    if (word.empty()) return false;
    std::istringstream in(text);
    for (std::string w; in >> w;) {
        std::erase_if(w, [](char c) { return c == '<' || c == '>' || c == ':'; });
        if (w == word) return true;
    }
    return false;
}
}  // namespace

void Neighbours::follow(float width_hz, double turn_s, const std::string& me) {
    width_hz_ = width_hz;
    turn_s_ = turn_s;
    me_ = me;
    partner_.clear();
    heard_.clear();
}

void Neighbours::read(const Row& row) {
    if (!row.sure) return;
    std::erase_if(heard_, [&](const Heard& h) { return h.time < row.time - turns * turn_s_; });
    heard_.push_back({row.time, row.hz, row.text});
}

bool Neighbours::on(float mark_hz, double now) const {
    return std::any_of(heard_.begin(), heard_.end(), [&](const Heard& h) {
        if (h.time < now - turns * turn_s_ - 0.1 || std::abs(h.hz - mark_hz) >= width_hz_) return false;
        // Many who call us do so on our own mark, and whoever we talk to may be there as well.
        return !has_word(h.text, me_) && !has_word(h.text, partner_);
    });
}
}  // namespace ox::digital
