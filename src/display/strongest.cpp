#include "strongest.hpp"

#include <algorithm>
#include <cmath>
#include <deque>

#include "moment.hpp"

namespace ox {
static struct {
    double hz = 0;
    std::deque<std::pair<uint32_t, double>>
        kept;  // the time and the strength; each is weaker than the one before
} heard;

void note_strength(double hz, double dbm) {
    if (hz != heard.hz) heard = {hz, {}};
    if (!std::isfinite(dbm)) return;
    const uint32_t now = now_ms();
    while (!heard.kept.empty() && now - heard.kept.front().first > 60'000) heard.kept.pop_front();
    while (!heard.kept.empty() && heard.kept.back().second <= dbm) heard.kept.pop_back();
    heard.kept.emplace_back(now, dbm);
}

std::optional<double> strongest_dbm(double hz) {
    if (hz != heard.hz) return std::nullopt;
    for (const auto& [at, dbm] : heard.kept)
        if (now_ms() - at <= 60'000) return dbm;
    return std::nullopt;
}
}  // namespace ox
