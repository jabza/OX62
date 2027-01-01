// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in January
// 2027.
//   src/cw_trainer_score.c, src/dialog_cw_trainer.c: Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF

#include "scores.hpp"

#include <algorithm>

namespace ox::morse {
Places places_of(std::string_view text) {
    Places all;
    for (const char c : text) all.emplace_back(1, c);
    return all;
}

std::string in_one(const Places& places) {
    std::string all;
    for (const std::string& p : places) all += p;
    return all;
}

Checked checked(const Places& played, const Places& answer) {
    const size_t n = played.size(), m = answer.size();
    Checked c{std::vector<bool>(n), std::vector<bool>(m), false};
    // mistakes[i][j]: the fewest from played i and answer j on.
    std::vector<std::vector<size_t>> mistakes(n + 1, std::vector<size_t>(m + 1));
    for (size_t i = n + 1; i-- > 0;)
        for (size_t j = m + 1; j-- > 0;) {
            if (i == n || j == m)
                mistakes[i][j] = i == n ? m - j : n - i;
            else
                mistakes[i][j] = std::min({mistakes[i + 1][j + 1] + (played[i] != answer[j]),
                                           mistakes[i + 1][j] + 1, mistakes[i][j + 1] + 1});
        }
    for (size_t i = 0, j = 0; i < n || j < m;) {
        // Place against place first, where that costs no more.
        if (i < n && j < m && mistakes[i][j] == mistakes[i + 1][j + 1] + (played[i] != answer[j])) {
            c.played_ok[i] = c.answer_ok[j] = played[i] == answer[j];
            ++i, ++j;
        } else if (i < n && mistakes[i][j] == mistakes[i + 1][j] + 1) {
            ++i;
        } else {
            ++j;
        }
    }
    c.right = mistakes[0][0] == 0;
    return c;
}

void Scores::group(const Places& played, const Checked& c) {
    for (size_t i = 0; i < played.size(); ++i) {
        const size_t at = played[i].size() == 1 ? taught.find(played[i][0]) : taught.npos;
        if (at == taught.npos) continue;
        last_[at] += c.played_ok[i] ? '1' : '0';
        if (last_[at].size() > kept) last_[at].erase(0, 1);
    }
}

int Scores::percent(size_t i) const {
    return static_cast<int>(std::count(last_[i].begin(), last_[i].end(), '1') * 100 /
                            static_cast<std::ptrdiff_t>(last_[i].size()));
}

int Scores::weight(size_t i) const {
    if (last_[i].empty()) return 60;
    return 10 + 2 * (100 - percent(i)) + kept - static_cast<int>(last_[i].size());
}

std::string Scores::pick(int level, int n, const Random& random) const {
    const auto known = static_cast<size_t>(level);
    int all = 0;
    for (size_t i = 0; i < known; ++i) all += weight(i);
    std::string group;
    while (n-- > 0) {
        // The newest takes one place in three at first, and less and less over its first tries.
        const int new_tries = static_cast<int>(last_[known - 1].size());
        size_t i = known - 1;
        if (random(3 * kept) >= kept - new_tries) {
            int at = random(all);
            for (i = 0; at >= weight(i); ++i) at -= weight(i);
        }
        group += taught[i];
    }
    return group;
}

json Scores::look() const {
    json all = json::array();
    for (size_t i = 0; i < taught.size(); ++i)
        all.push_back({{"character", std::string(1, taught[i])},
                       {"tries", last_[i].size()},
                       {"percent", last_[i].empty() ? json() : json(percent(i))}});
    return all;
}

json Scores::to_keep() const {
    json all = json::object();
    for (size_t i = 0; i < taught.size(); ++i)
        if (!last_[i].empty()) all[std::string(1, taught[i])] = last_[i];
    return all;
}

void Scores::from_kept(const json& all) {
    if (!all.is_object()) return;
    for (size_t i = 0; i < taught.size(); ++i) {
        const auto it = all.find(std::string(1, taught[i]));
        if (it == all.end() || !it->is_string()) continue;
        const auto tries = it->get<std::string>();
        if (tries.size() <= kept && tries.find_first_not_of("01") == tries.npos) last_[i] = tries;
    }
}

void LastTen::add(bool right) {
    last_.push_back(right);
    if (last_.size() > size) last_.pop_front();
}

int LastTen::right() const {
    return static_cast<int>(std::count(last_.begin(), last_.end(), true));
}

std::string made_up_call(const Random& random) {
    static constexpr std::array prefixes{
        // # is a digit
        "IU1", "IK2", "IZ#", "I0",  "IW#", "DL#", "DK#", "DJ#", "G#",  "M0",  "M#",  "2E0", "EA#", "EA8",
        "EC#", "F#",  "ON#", "PA#", "PE#", "SP#", "SQ#", "OK#", "OM#", "HA#", "YO#", "LZ#", "9A#", "S5#",
        "UA#", "UR#", "JA#", "JH#", "VK#", "ZL#", "K#",  "W#",  "N#",  "AA#", "VE#", "PY#", "LU#", "ZS#",
        "4X#", "OH#", "SM#", "LA#", "OZ#", "HB9", "OE#", "SV#", "CT#", "TA#", "LY#", "ES#", "YL#", "9H#"};
    static constexpr std::array visitors{"EA8/", "EA6/", "IS0/", "OE/", "HB9/",
                                         "F/",   "DL/",  "G/",   "ON/", "SV9/"};
    std::string call;
    for (const char c : std::string_view(prefixes[static_cast<size_t>(random(prefixes.size()))]))
        call += c == '#' ? static_cast<char>('0' + random(10)) : c;
    for (int letters = random(5) < 2 ? 2 : 3; letters > 0; --letters)
        call += static_cast<char>('A' + random(26));
    const int how = random(20);
    if (how < 2) return call + "/P";
    if (how < 3) return call + "/M";
    if (how < 4) return visitors[static_cast<size_t>(random(visitors.size()))] + call;
    return call;
}
}  // namespace ox::morse
