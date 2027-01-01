// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in January
// 2027.
//   src/cw_trainer_score.c, src/dialog_cw_trainer.c: Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF

#pragma once
// How an answer is checked, how well each letter is known, and which ones come next: Koch's way of learning
// Morse at full speed, a letter more at a time.
#include <array>
#include <deque>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "common/bus.hpp"

namespace ox::morse {
constexpr std::string_view taught = "KMRSUAPTLOWI.NJEF0Y,VG5/Q9ZH38B?427C1D6X";  // in this order
constexpr int least_level = 2, most_level = static_cast<int>(taught.size());

// A number from 0 to below n.
using Random = std::function<int(int n)>;

// An answer has a text for each place: what was keyed can be "<?>" or "<AR>", which is never right.
using Places = std::vector<std::string>;
Places places_of(std::string_view text);
std::string in_one(const Places& places);

struct Checked {
    std::vector<bool> played_ok, answer_ok;
    bool right = false;
};
// The fewest mistakes that explain it: one letter missed or one too many costs its own place, and not all
// those after it.
Checked checked(const Places& played, const Places& answer);

class Scores {
public:
    static constexpr int kept = 20;  // tries of each letter

    void group(const Places& played, const Checked& c);
    void clear() { last_ = {}; }
    // Each is picked by how much it still needs to be heard.
    std::string pick(int level, int n, const Random& random) const;

    json look() const;  // as in `scores`
    json to_keep() const;
    void from_kept(const json& kept);

private:
    int weight(size_t i) const;
    int percent(size_t i) const;
    std::array<std::string, taught.size()> last_;  // '1' was right, the newest at the end
};

// Nine right of the last ten bring the next letter.
class LastTen {
public:
    void add(bool right);
    void begin_again() { last_.clear(); }
    int right() const;
    bool next_level() const { return last_.size() == size && right() >= enough; }

private:
    static constexpr size_t size = 10;
    static constexpr int enough = 9;
    std::deque<bool> last_;
};

// A made-up callsign of a real country, some of them on the move.
std::string made_up_call(const Random& random);
}  // namespace ox::morse
