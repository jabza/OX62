#pragma once
// For the tests of weather charts: one sent by ourselves, and everything that is read of it.
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "check.hpp"
#include "digital/pictures/chart_finder.hpp"
#include "digital/pictures/charts.hpp"
#include "digital/plain.hpp"
#include "made_chart.hpp"

namespace ox::digital {
inline const auto go_on = [] { return false; };

struct Heard {
    std::vector<ChartNow> all, ended;
};

inline Heard hear(const Samples& s, bool under_way = false, bool to_an_end = true) {
    Heard out;
    ChartFinder finder(under_way,
                       [&](ChartNow now) { (now.ended ? out.ended : out.all).push_back(std::move(now)); });
    in_pieces(s, 1000, [&](double time, auto piece) { finder.hear(time, plain(piece)); });
    if (to_an_end) finder.end();
    return out;
}

// Received in one go, and drawn again from its sound.
inline Chart received(const std::string& what, const MadeChart& made, double snr_db = 100,
                      double from_s = 0) {
    Samples s = sent_chart(made);
    s.erase(s.begin(), s.begin() + static_cast<int64_t>(from_s * rate));
    if (snr_db < 50) s = in_noise(std::move(s), snr_db);
    Heard h = hear(s, from_s > 0, false);
    if (!CHECK_EQ(h.ended.size(), 1u)) return {};
    Chart c = finish_chart(std::move(h.ended[0].sound), go_on);
    std::printf("%s: %d lines, clock %+.0f ppm, %+.0f Hz, grain %.1f, mark %d\n", what.c_str(), c.picture.h,
                c.clock_ppm, c.tuned_off_hz, static_cast<double>(c.grain), mark_of(c.grain));
    return c;
}
}  // namespace ox::digital
