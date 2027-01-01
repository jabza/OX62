#include "noise.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <numbers>
#include <numeric>

#include "common/bands.hpp"

namespace ox::scanner {
namespace {
constexpr std::array ham_bands{"160m", "80m", "60m", "40m", "30m", "20m", "17m", "15m", "12m", "10m"};
// Where the parts of VDSL2 meet (ITU-T G.993.2, the plans of Europe and North America).
constexpr std::array<int64_t, 5> borders{3'750'000, 5'200'000, 8'500'000, 12'000'000, 17'664'000};

// From the lower end of a band, so that the picture also has what lies under it.
constexpr int64_t above_the_end = 90'000;

constexpr double gap_db = 10;    // the boxes on the mains leave at least this at the ham bands
constexpr double border_db = 6;  // the hiss of a phone line ends with at least this
constexpr double hump_db = 5;    // and humps are at least this high
constexpr double alike = 0.65;   // how much a picture is like itself, one hump further on
constexpr double lowest_step = 20'000, widest_step = 200'000;
constexpr int64_t birdie_reach = 1000;

const char* fairly = "Fairly sure";
const char* perhaps = "Perhaps";
const char* not_sure = "Not sure what it is";

// ---- Words

std::string and_list(const std::vector<std::string>& all) {
    std::string out;
    for (size_t i = 0; i < all.size(); ++i)
        out += (i == 0 ? "" : i + 1 == all.size() ? " and " : ", ") + all[i];
    return out;
}

std::string mhz(int64_t hz) {
    std::string s = std::to_string(static_cast<double>(hz) / 1e6);
    s.erase(s.find_last_not_of('0') + 1);
    if (s.back() == '.') s.pop_back();
    return s;
}

// ---- Shapes

// What is left when the stations are taken out: for each point the lower quarter of the few around it, less
// the straight line through all of them.
std::vector<double> shape_of(const Line& l) {
    constexpr size_t reach = 4;
    const size_t n = l.db.size();
    if (n < 2 * (edge_points + reach) + 64) return {};
    std::vector<double> out;
    for (size_t i = edge_points; i < n - edge_points; ++i) {
        std::vector<float> few;
        for (size_t k = i - reach; k <= i + reach; ++k)
            if (can_say(l, k)) few.push_back(l.db[k]);
        out.push_back(few.empty() ? out.back() : floor_of(few));
    }
    const double count = static_cast<double>(out.size()), middle = (count - 1) / 2;
    const double mean = std::accumulate(out.begin(), out.end(), 0.) / count;
    double rise = 0, run = 0;
    for (size_t i = 0; i < out.size(); ++i) {
        const double x = static_cast<double>(i) - middle;
        rise += x * (out[i] - mean);
        run += x * x;
    }
    for (size_t i = 0; i < out.size(); ++i) out[i] -= mean + rise / run * (static_cast<double>(i) - middle);
    return out;
}

// 1 when b is the same as a, 0 when it has nothing to do with it. b is moved by so many points.
double likeness(const std::vector<double>& a, const std::vector<double>& b, int by) {
    double both = 0, one = 0, other = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        const auto k = static_cast<std::ptrdiff_t>(i) + by;
        if (k < 0 || k >= static_cast<std::ptrdiff_t>(b.size())) continue;
        const double y = b[static_cast<size_t>(k)];
        both += a[i] * y;
        one += a[i] * a[i];
        other += y * y;
    }
    return one > 0 && other > 0 ? both / std::sqrt(one * other) : 0;
}

double spread(std::vector<double> v, double from, double to) {
    std::sort(v.begin(), v.end());
    const auto at = [&](double part) {
        return v[static_cast<size_t>(part * static_cast<double>(v.size() - 1))];
    };
    return at(to) - at(from);
}

// ---- Each kind

struct Found {
    std::vector<std::string> where;
    bool fairly = false;
    bool moves = false;
};

// Humps in both pictures of a band. On one band alone, and standing still, they could be stations.
Found switching(const std::vector<NoiseSeen>& seen, double& step_khz) {
    Found f;
    double step = 0;
    for (const NoiseSeen& s : seen) {
        const auto a = humps_in(s.first), b = humps_in(s.second);
        if (s.place.band.empty() || !a || !b) continue;
        f.where.push_back(s.place.band);
        f.moves = f.moves || std::abs(moved(s.first, s.second)) >= 2;
        step += a->step_hz;
    }
    if (!f.where.empty()) step_khz = step / static_cast<double>(f.where.size()) / 1000;
    f.fairly = f.moves || f.where.size() > 1;
    return f;
}

// Strong just outside a band and not inside it, on every side that can be seen.
Found powerline(const std::vector<NoiseSeen>& seen) {
    constexpr double off = 8000, wide = 50'000;
    Found f;
    for (const NoiseSeen& s : seen) {
        if (s.place.band.empty()) continue;
        const auto from = static_cast<double>(s.place.from_hz), to = static_cast<double>(s.place.to_hz);
        const auto inside = floor_between(s.second, from + off, to - off);
        const auto below = floor_between(s.second, from - wide, from - off),
                   above = floor_between(s.second, to + off, to + wide);
        if (!inside || (!below && !above)) continue;
        if (std::min(below.value_or(1000), above.value_or(1000)) - *inside >= gap_db)
            f.where.push_back(s.place.band);
    }
    f.fairly = f.where.size() >= 3;
    if (f.where.size() < 2) f.where.clear();
    return f;
}

// An even hiss that ends where the parts of VDSL do.
Found phone_line(const std::vector<NoiseSeen>& seen) {
    Found f;
    for (const NoiseSeen& s : seen) {
        const auto at = static_cast<double>(s.place.border_hz);
        if (at == 0) continue;
        const auto far = [&](double from, double to) { return floor_between(s.second, at + from, at + to); };
        const auto below = far(-60'000, -8000), above = far(8000, 60'000);
        const auto just_below = far(-20'000, -4000), just_above = far(4000, 20'000);
        if (!below || !above || !just_below || !just_above) continue;
        const double step = *below - *above, close = *just_below - *just_above;
        if (std::abs(step) < border_db || std::abs(close) < border_db - 1 || (step > 0) != (close > 0))
            continue;
        std::vector<double> hiss;
        for (size_t i = edge_points; i + edge_points < s.second.db.size(); ++i) {
            const double off = hz_at(s.second, static_cast<double>(i)) - at;
            if (can_say(s.second, i) && std::abs(off) > 8000 && std::abs(off) < 60'000 &&
                (off < 0) == (step > 0))
                hiss.push_back(s.second.db[i]);
        }
        if (!hiss.empty() && spread(hiss, 0.1, 0.9) < border_db) f.where.push_back(mhz(s.place.border_hz));
    }
    f.fairly = f.where.size() >= 2;
    return f;
}

bool near_birdie(const std::vector<int64_t>& birdies, double hz) {
    const auto b = std::lower_bound(birdies.begin(), birdies.end(), hz - birdie_reach,
                                    [](int64_t a, double to) { return static_cast<double>(a) < to; });
    return b != birdies.end() && static_cast<double>(*b) <= hz + birdie_reach;
}

// Lines that stand exactly still and are exactly as strong as before, where people talk: nobody sends those.
Found clocks(const NoiseClues& clues) {
    Found f;
    size_t lines = 0;
    for (const NoiseSeen& s : clues.seen) {
        if (s.place.band.empty()) continue;
        const auto before = peaks(s.first), now = peaks(s.second);
        const double step = step_of(s.second);
        size_t here = 0;
        for (const Peak& p : now) {
            const Part* part = part_at(static_cast<int64_t>(p.hz), clues.region);
            if (p.hz < static_cast<double>(s.place.from_hz) || p.hz > static_cast<double>(s.place.to_hz) ||
                !part || part->use != Use::phone || near_birdie(clues.birdies, p.hz))
                continue;
            here += std::any_of(before.begin(), before.end(), [&](const Peak& b) {
                return std::abs(b.hz - p.hz) < 0.3 * step && std::abs(b.dbm - p.dbm) < 1.5;
            });
        }
        if (here) f.where.push_back(s.place.band);
        lines += here;
    }
    f.fairly = lines >= 5 && f.where.size() >= 2;
    if (lines < 3) f.where.clear();
    return f;
}

// The noise of the sky and of everything far away falls by some 28 dB from 3 to 30 MHz (ITU-R P.372).
// Answers how far the bands are from such a line, or nothing when they don't fall like that.
std::optional<double> rises_evenly(const std::vector<BandNoise>& all, const std::vector<NoiseSeen>& seen) {
    if (all.size() < 6) return {};
    std::vector<std::pair<double, double>> at;
    double x = 0, y = 0;
    for (size_t i = 0; i < all.size(); ++i) {
        at.emplace_back(std::log10(static_cast<double>(seen[i].place.hz) / 1e6), all[i].dbm);
        x += at.back().first / static_cast<double>(all.size());
        y += at.back().second / static_cast<double>(all.size());
    }
    double rise = 0, run = 0, off = 0;
    for (const auto& [f, dbm] : at) rise += (f - x) * (dbm - y), run += (f - x) * (f - x);
    const double slope = rise / run;
    if (slope > -12 || slope < -45) return {};
    for (const auto& [f, dbm] : at) off += std::pow(dbm - y - slope * (f - x), 2);
    return std::sqrt(off / static_cast<double>(at.size()));
}
}  // namespace

// ---- Where to look

std::vector<NoisePlace> noise_places(int region) {
    std::vector<NoisePlace> all;
    for (const char* name : ham_bands)
        for (const Band& b : bands(region))
            if (b.key() == name) all.push_back({name, b.from_hz + above_the_end, b.from_hz, b.to_hz, 0});
    for (const int64_t hz : borders) all.push_back({"", hz, 0, 0, hz});
    return all;
}

int64_t quietest(const Line& l, double from_hz, double to_hz, double width_hz) {
    const double step = step_of(l);
    const auto wide = static_cast<size_t>(std::max(1., std::round(width_hz / step)));
    std::optional<double> least;
    double hz = (from_hz + to_hz) / 2;
    for (size_t i = edge_points; i + wide + edge_points < l.db.size(); ++i) {
        if (hz_at(l, static_cast<double>(i)) < from_hz || hz_at(l, static_cast<double>(i + wide - 1)) > to_hz)
            continue;
        double sum = 0;
        bool all = true;
        for (size_t k = i; k < i + wide; ++k) {
            sum += std::pow(10, l.db[k] / 10);
            all = all && can_say(l, k);
        }
        if (!all || (least && sum >= *least)) continue;
        least = sum;
        hz = hz_at(l, static_cast<double>(i) + static_cast<double>(wide - 1) / 2);
    }
    return std::llround(hz);
}

BandNoise band_noise(const NoiseSeen& seen) {
    const auto from = static_cast<double>(seen.place.from_hz), to = static_cast<double>(seen.place.to_hz);
    const double point = floor_between(seen.second, from, to).value_or(-200);
    return {seen.place.band, quietest(seen.second, from, to, heard_hz),
            in_width(point, step_of(seen.second), heard_hz)};
}

// ---- Humps

std::optional<Humps> humps_in(const Line& l) {
    const auto shape = shape_of(l);
    if (shape.empty() || spread(shape, 0.1, 0.9) < hump_db) return {};
    const double step = step_of(l);
    const int most = std::min(static_cast<int>(widest_step / step), static_cast<int>(shape.size() * 6 / 10));
    // First down to where a hump meets a valley, then up to where it meets the next hump.
    int by = 1;
    while (by <= most && likeness(shape, shape, by) > 0) ++by;
    std::vector<double> like;
    for (int k = by; k <= most; ++k) like.push_back(likeness(shape, shape, k));
    if (like.size() < 2) return {};
    const double best = *std::max_element(like.begin(), like.end());
    // Two humps further on it's as much like itself again, so it's the first one that counts.
    size_t i = 0;
    while (i + 1 < like.size() && (like[i] < 0.9 * best || like[i + 1] > like[i])) ++i;
    const int at = by + static_cast<int>(i);
    if (best < alike || at * step < lowest_step) return {};
    return Humps{at * step, spread(shape, 0.1, 0.9)};
}

int moved(const Line& before, const Line& after) {
    const auto a = shape_of(before), b = shape_of(after);
    const auto humps = humps_in(before);
    if (a.empty() || b.size() != a.size() || !humps) return 0;
    const int half = static_cast<int>(humps->step_hz / step_of(before) / 2);
    double best = likeness(a, b, 0);
    int at = 0;
    for (int by = -half; by <= half; ++by)
        if (const double r = likeness(a, b, by); r > best) best = r, at = by;
    return at;
}

// ---- The buzz

std::optional<int> mains_buzz(std::span<const float> sound, int rate) {
    // How loud it is from moment to moment, 2400 times a second, without what stays the same.
    const auto piece = static_cast<size_t>(rate / 2400);
    std::vector<double> loud;
    for (size_t i = 0; i + piece <= sound.size(); i += piece) {
        double sum = 0;
        for (size_t k = i; k < i + piece; ++k) sum += std::abs(static_cast<double>(sound[k]));
        loud.push_back(sum / static_cast<double>(piece));
    }
    if (loud.size() < 2400) return {};  // a second is the least that tells 100 Hz from what is beside it
    const double mean = std::accumulate(loud.begin(), loud.end(), 0.) / static_cast<double>(loud.size());
    const auto power = [&](double hz) {
        double re = 0, im = 0;
        for (size_t i = 0; i < loud.size(); ++i) {
            const double part = static_cast<double>(i) / static_cast<double>(loud.size());
            const double v = (loud[i] - mean) * (0.5 - 0.5 * std::cos(2 * std::numbers::pi * part));
            const double turn = 2 * std::numbers::pi * hz * static_cast<double>(i) / 2400;
            re += v * std::cos(turn), im += v * std::sin(turn);
        }
        return re * re + im * im;
    };
    // Its first three tones together, against what is a little beside each of them.
    constexpr double over = 20;  // 13 dB. Noise alone comes to 5 at the most
    std::optional<int> found;
    double most = over;
    for (const int hz : {100, 120}) {
        double tones = 0, beside = 1e-30;
        for (const int k : {1, 2, 3}) {
            tones += power(hz * k);
            for (const double off : {-9., -7., -5., 5., 7., 9.}) beside += power(hz * k + off) / 6;
        }
        if (tones / beside > most) most = tones / beside, found = hz;
    }
    return found;
}

// ---- All of it together

NoiseKind noise_kind(const NoiseClues& clues) {
    double step_khz = 0;
    const Found humps = switching(clues.seen, step_khz);
    NoiseKind k;
    k.humps = !humps.where.empty();
    const auto is = [&k](const char* kind, const char* name, const std::string& why, bool sure) {
        k.kind = kind;
        k.name = name;
        k.why = why;
        k.sure = sure ? fairly : perhaps;
        return k;
    };

    std::vector<std::string> buzzes;
    int buzz_hz = 0;
    for (const NoiseHeard& h : clues.heard)
        if (h.buzz_hz) buzzes.push_back(h.band), buzz_hz = *h.buzz_hz;
    if (!buzzes.empty())
        return is("mains", "Something on the mains: a dimmer, a motor, a bad joint or a power line",
                  "It buzzes at " + std::to_string(buzz_hz) + " Hz, twice the frequency of the mains, on " +
                      and_list(buzzes) + ".",
                  buzzes.size() > 1);
    if (const Found f = powerline(clues.seen); !f.where.empty())
        return is("powerline", "Network over the mains (powerline adapters)",
                  "It's strong around these ham bands and not inside them: " + and_list(f.where) + ".",
                  f.fairly);
    if (const Found f = phone_line(clues.seen); !f.where.empty())
        return is("phone_line", "Broadband on the phone line (VDSL)",
                  "An even hiss that ends sharply at " + and_list(f.where) + " MHz, as VDSL does.", f.fairly);
    if (k.humps && clues.day && clues.kept && !clues.kept->day && !clues.kept->humps)
        return is(
            "solar", "Solar panels",
            "It looks like a switching supply, and it wasn't there when you kept a measurement at night.",
            false);
    if (k.humps)
        return is("switching", "A switching power supply: a charger, a lamp, a TV or a computer",
                  "Humps " + std::to_string(std::lround(step_khz)) + " kHz apart on " +
                      and_list(humps.where) + (humps.moves ? ", and they wander." : "."),
                  humps.fairly);
    if (const Found f = clocks(clues); !f.where.empty())
        return is("clocks", "Clocks in a computer or network box",
                  "Thin lines that stand still on " + and_list(f.where) + ". They aren't the radio's own.",
                  f.fairly);

    std::vector<BandNoise> all;
    for (const NoiseSeen& s : clues.seen)
        if (!s.place.band.empty()) all.push_back(band_noise(s));
    constexpr double hardly = -110;  // S2 to S3
    if (!all.empty() &&
        std::all_of(all.begin(), all.end(), [](const BandNoise& b) { return b.dbm < hardly; }))
        return is("none", "Hardly any noise", "It's weaker than S3 on all these bands.", true);
    if (const auto off = rises_evenly(all, clues.seen); off && *off < 4)
        return is("nature", "Just nature",
                  "It rises evenly towards the low bands, as noise from far away does.", *off < 2.5);
    k.kind = "unknown";
    k.name = not_sure;
    k.why = "It doesn't look like any of the kinds that this app knows.";
    k.sure = not_sure;
    return k;
}
}  // namespace ox::scanner
