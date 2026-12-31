#include "finder.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ox::morse {
namespace {
constexpr float keyed_db = 6.5f;                 // noise alone reaches about 5
constexpr int look_every = 12, look_first = 25;  // rows: half a second, and a second before the first look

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

// What a tone's loud third holds over the noise, less what its quiet quarter holds: a steady carrier has as
// much in both.
float Finder::score(int t, float noise) {
    const int rows = tones_.rows(), q = rows / 4, h = rows * 2 / 3;
    for (int r = 0; r < rows; ++r) column_[static_cast<size_t>(r)] = tones_.at(r, t);
    const float quiet = nth(column_, 0, q, rows);
    nth(column_, q, h, rows);
    float loud = 0;
    for (int r = h; r < rows; ++r) loud += column_[static_cast<size_t>(r)];
    loud /= static_cast<float>(rows - h);
    return db(loud / noise) - std::max(0.f, db(quiet / noise));
}

void Finder::look() {
    constexpr int tones = Tones::count;
    const int rows = tones_.rows();
    column_.resize(static_cast<size_t>(rows));
    // The noise, where the receiver's filter lets it through: the middle one of the tones whose quiet third
    // isn't 10 dB under the loudest's.
    std::vector<float> quiet(tones);
    for (int t = 0; t < tones; ++t) {
        for (int r = 0; r < rows; ++r) column_[static_cast<size_t>(r)] = tones_.at(r, t);
        quiet[static_cast<size_t>(t)] = nth(column_, 0, rows / 3, rows);
    }
    std::sort(quiet.begin(), quiet.end());
    const auto inside = std::upper_bound(quiet.begin(), quiet.end(), quiet[tones * 9 / 10] * 0.1f);
    // A third of the values of noise lie under 0.405 of their mean.
    const float noise = *(inside + (quiet.end() - inside) / 2) / 0.405f;

    std::array<float, tones> s;
    const int held = hz_ > 0 ? static_cast<int>(std::lround(hz_ / Tones::step_hz)) - Tones::first : -9;
    int best = 0;
    float here = -99;
    for (int t = 0; t < tones; ++t) {
        const auto i = static_cast<size_t>(t);
        s[i] = score(t, noise);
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
    float there = keyed_db;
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
    float sum = 0, weight = 0;
    for (int t = std::max(0, best - 1); t <= std::min(tones - 1, best + 1); ++t) {
        const float w = std::pow(10.f, s[static_cast<size_t>(t)] / 10);
        sum += w * static_cast<float>(t);
        weight += w;
    }
    hz_ = Tones::hz(sum / weight);
}
}  // namespace ox::morse
