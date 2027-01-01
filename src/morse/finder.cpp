#include "finder.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ox::morse {
namespace {
constexpr float keyed_db = 6.5f;                 // noise alone reaches about 5
constexpr int look_every = 12, look_first = 25;  // rows: half a second, and a second before the first look
// A third of the values of noise lie under this much of their mean.
constexpr float a_third = 0.405f;
constexpr float clicks_db = 40;   // under a loud station: its own, when it goes on and off
constexpr int enough_tones = 16;  // to tell the noise of one moment: a receiver's filter of 200 Hz

float db(float power) {
    return 10 * std::log10(power);
}
// The k-th smallest of the first n.
float nth(std::vector<float>& v, int from, int k, int n) {
    std::nth_element(v.begin() + from, v.begin() + k, v.begin() + n);
    return v[static_cast<size_t>(k)];
}
}  // namespace

Tones::Tones() : power_(static_cast<size_t>(keeps) * count) {
    for (size_t i = 0; i < size; ++i) {
        const float a = 2 * static_cast<float>(M_PI) * static_cast<float>(i) / size;
        cos_[i] = std::cos(a);
        sin_[i] = std::sin(a);
        window_[i] = 0.5f - 0.5f * cos_[i];
    }
}

void Tones::forget() {
    filled_ = next_ = rows_ = 0;
}

float Tones::at(int row, int t) const {
    const int r = (next_ - rows_ + row + keeps) % keeps;
    return power_[static_cast<size_t>(r * count + t)];
}

size_t Tones::hear(std::span<const float> sound, bool& new_row) {
    const size_t n = std::min(sound.size(), static_cast<size_t>(size - filled_));
    std::copy_n(sound.begin(), n, sound_.begin() + filled_);
    filled_ += static_cast<int>(n);
    new_row = filled_ == size;
    if (new_row) {
        add_row();
        std::copy(sound_.begin() + hop, sound_.end(), sound_.begin());
        filled_ = size - hop;
    }
    return n;
}

void Tones::add_row() {
    std::array<float, size> x;
    for (size_t i = 0; i < size; ++i) x[i] = sound_[i] * window_[i];
    float* row = &power_[static_cast<size_t>(next_) * count];
    for (int t = 0; t < count; ++t) {
        float re = 0, im = 0;
        for (int i = 0, k = 0; i < size; ++i) {
            re += x[static_cast<size_t>(i)] * cos_[static_cast<size_t>(k)];
            im += x[static_cast<size_t>(i)] * sin_[static_cast<size_t>(k)];
            k += t + first;
            if (k >= size) k -= size;
        }
        row[t] = re * re + im * im + 1e-12f;
    }
    next_ = (next_ + 1) % keeps;
    rows_ = std::min(rows_ + 1, keeps);
}

void Finder::forget() {
    tones_.forget();
    hz_ = over_ = 0;
    keyed_ = false;
    since_look_ = 0;
}

void Finder::hear(std::span<const float> sound) {
    while (!sound.empty()) {
        bool row = false;
        sound = sound.subspan(tones_.hear(sound, row));
        if (row && ++since_look_ >= look_every && tones_.rows() >= look_first) {
            since_look_ = 0;
            look();
        }
    }
}

void Finder::take(int t) {
    for (int r = 0; r < tones_.rows(); ++r)
        column_[static_cast<size_t>(r)] = tones_.at(r, t) * even_[static_cast<size_t>(r)];
}

// The noise, where the receiver's filter lets it through: the middle one of the tones whose quiet third isn't
// 10 dB under the loudest's.
Finder::Noise Finder::listen_between() {
    const int rows = tones_.rows();
    std::array<float, Tones::count> quiet;
    for (int t = 0; t < Tones::count; ++t) {
        take(t);
        quiet[static_cast<size_t>(t)] = nth(column_, 0, rows / 3, rows);
    }
    auto sorted = quiet;
    std::sort(sorted.begin(), sorted.end());
    Noise n;
    const auto inside = std::upper_bound(sorted.begin(), sorted.end(), sorted[Tones::count * 9 / 10] * 0.1f);
    n.level = *(inside + (sorted.end() - inside) / 2) / a_third;
    for (int t = 0; t < Tones::count; ++t)
        if (quiet[static_cast<size_t>(t)] >= *inside) n.tones.push_back(t);
    return n;
}

// A loud station turns the receiver's gain down with each of its marks, and the noise with it, which comes
// back in between. Then the noise seems to key at every tone, also at the one you want. So each moment is
// measured by its own noise. That takes out the crashes of static too.
void Finder::even_out(const std::vector<int>& inside) {
    const size_t n = inside.size();
    if (n < enough_tones) return;
    std::array<float, Tones::count> moment;
    for (int r = 0; r < tones_.rows(); ++r) {
        for (size_t i = 0; i < n; ++i) moment[i] = tones_.at(r, inside[i]);
        std::nth_element(moment.begin(), moment.begin() + n / 3, moment.begin() + n);
        even_[static_cast<size_t>(r)] = a_third / moment[n / 3];
    }
}

// What a tone's loud third holds over the noise, and how much less its quiet quarter holds: a steady carrier
// has as much in both.
Finder::Score Finder::score(int t, float noise) {
    const int rows = tones_.rows(), q = rows / 4, h = rows * 2 / 3;
    take(t);
    const float quiet = nth(column_, 0, q, rows);
    nth(column_, q, h, rows);
    float loud = 0;
    for (int r = h; r < rows; ++r) loud += column_[static_cast<size_t>(r)];
    loud /= static_cast<float>(rows - h);
    return {db(loud / noise), db(loud / noise) - std::max(0.f, db(quiet / noise))};
}

void Finder::look() {
    constexpr int tones = Tones::count;
    const int rows = tones_.rows();
    column_.resize(static_cast<size_t>(rows));
    even_.assign(static_cast<size_t>(rows), 1);
    const Noise between = listen_between();
    noise_ = between.level;
    even_out(between.tones);
    const float noise = listen_between().level;

    std::array<float, tones> s, loud;
    const int held = hz_ > 0 ? static_cast<int>(std::lround(hz_ / Tones::step_hz)) - Tones::first : -9;
    int best = 0;
    float here = -99;
    for (int t = 0; t < tones; ++t) {
        const auto i = static_cast<size_t>(t);
        const Score of = score(t, noise);
        s[i] = of.keyed;
        loud[i] = of.loud;
        if (s[i] > s[static_cast<size_t>(best)]) best = t;
        if (std::abs(t - held) <= 2) here = std::max(here, s[i]);
    }
    over_ = s[static_cast<size_t>(best)];
    keyed_ = over_ >= keyed_db;
    if (!keyed_) return;
    // Whose turn: one at the wanted tone. Else the one in hand while it keys, unless another is 12 dB
    // stronger. Else the strongest. At the wanted tone counts what stands over the tones beside it, as the
    // skirt of a louder station next to it doesn't.
    int tuned = -1;
    float there = std::max(keyed_db, loud[static_cast<size_t>(best)] - clicks_db);
    for (int t = 2; wanted_ > 0 && t < tones - 2; ++t) {
        const float* v = &s[static_cast<size_t>(t)];
        if (std::fabs(Tones::hz(static_cast<float>(t)) - wanted_) <= 60 && v[0] > there && v[0] >= v[-1] &&
            v[0] >= v[1] && v[0] > v[-2] && v[0] > v[2]) {
            there = v[0];
            tuned = t;
        }
    }
    if (tuned >= 0)
        best = tuned;
    else if (held >= 0 && std::abs(best - held) > 2 && here > 5 && over_ < here + 12)
        return;
    // Beside a loud one its quiet moments are quieter than in the middle of it, so now only the loud ones
    // count.
    best = static_cast<int>(
        std::max_element(loud.begin() + std::max(0, best - 2), loud.begin() + std::min(tones, best + 3)) -
        loud.begin());
    float sum = 0, weight = 0;
    for (int t = std::max(0, best - 1); t <= std::min(tones - 1, best + 1); ++t) {
        const float w = std::pow(10.f, loud[static_cast<size_t>(t)] / 10);
        sum += w * static_cast<float>(t);
        weight += w;
    }
    hz_ = Tones::hz(sum / weight);
}
}  // namespace ox::morse
