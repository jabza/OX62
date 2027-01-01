#include "chart_finish.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>

#include "clean.hpp"
#include "digital/reader.hpp"
#include "fourier.hpp"

namespace ox::digital {
namespace {
using Dot = std::complex<float>;
using Dot2 = std::complex<double>;
constexpr double pi = std::numbers::pi;
constexpr double kept_rate = 4000, true_line = kept_rate / 2;  // 120 lines a minute
constexpr double half_shift = 400;                             // black and white lie so far from the middle
constexpr size_t block = 20 * static_cast<size_t>(kept_rate);

constexpr double sharp_enough = 2.5;  // against the usual, so there is something drawn at all
constexpr double most_off = 4000;     // of the clock, in parts in a million

double line_at(double ppm) {
    return true_line * (1 + ppm * 1e-6);
}

double middle_of(std::vector<double> v) {
    const auto m = v.begin() + std::ssize(v) / 2;
    std::nth_element(v.begin(), m, v.end());
    return *m;
}

// 0 black, 1 white
float grey(Dot d) {
    constexpr auto scale = static_cast<float>(kept_rate / (2 * pi) / (2 * half_shift));
    return std::clamp(std::arg(d) * scale + 0.5f, 0.0f, 1.0f);
}

struct GaveUp {};

class Finisher {
public:
    Finisher(std::vector<int16_t> sound, const std::function<bool()>& ending)
        : sound_(std::move(sound)), n_(sound_.size() / 2), ending_(ending) {}

    Chart run() {
        if (n_ < static_cast<size_t>(20 * true_line)) return out_;
        tune();
        detect();
        const bool something = clock();
        frame();
        // Without the lines before a chart, there has to be something in it.
        if (something || out_.whole_beginning) draw();
        return out_;
    }

private:
    // ---- Tuning

    struct Lines {
        double hz;
        double black, white;  // how far each stands out from what is 40 Hz beside it
    };
    Lines spectrum_lines(size_t from, size_t to, double around, double range) const;
    void tune();
    double off_at(size_t i) const;

    // ---- Shades

    void detect();
    Dot at(size_t i) const {
        return {static_cast<float>(sound_[2 * i]), static_cast<float>(sound_[2 * i + 1])};
    }
    Dot step(int64_t i) const {
        i = std::clamp<int64_t>(i, 0, static_cast<int64_t>(n_) - 1);
        return at(static_cast<size_t>(i)) * std::conj(at(static_cast<size_t>(std::max<int64_t>(i - 1, 0))));
    }
    template <class T>
    T between(const std::vector<T>& v, double p) const {
        const auto i = std::clamp<int64_t>(static_cast<int64_t>(p), 0, static_cast<int64_t>(n_) - 2);
        const auto f = static_cast<float>(p - static_cast<double>(i));
        return v[static_cast<size_t>(i)] * (1 - f) + v[static_cast<size_t>(i) + 1] * f;
    }
    float shade(double p) const { return between(shades_, p); }

    // ---- The clock

    struct Pulse {
        int row;
        double end;  // in the whole sound
    };
    std::optional<Pulse> pulse_in(int row) const;
    std::vector<Pulse> pulses() const;
    struct Known {
        double ppm, unsure;
    };
    std::optional<Known> clock_by_pulses() const;
    double sharpness(double line, int every, int columns) const;
    struct Best {
        double ppm, sharp;
        double stands_out;  // against the usual one
    };
    Best sharpest(double around, double range) const;
    double sharpest_in(double low, double high) const;
    bool clock();

    // ---- The frame

    int rows() const { return static_cast<int>(static_cast<double>(n_) / line_) - 1; }
    double tone(int row, double hz) const;
    bool side_by_pulses();
    bool side_by_bar(const Plane& p);
    void side_by_seam(const Plane& p);
    void frame();

    // ---- The picture

    void draw();
    static void weak_moments(Plane& p, Plane& strength);
    static void streaks(Plane& p);
    void stop_if_ending() const {
        if (ending_()) throw GaveUp();
    }

    std::vector<int16_t> sound_;
    size_t n_;
    const std::function<bool()>& ending_;
    std::vector<double> off_;  // of the tuning, every 20 s
    bool paper_ = false;       // a drawn chart, and not a satellite picture
    std::vector<Dot> dots_;    // the angle is the shade, the length how sure it is
    std::vector<float> shades_;
    double line_ = true_line, side_ = 0;  // in samples
    int first_ = 0, last_ = 0;
    Chart out_;
};

// ---- Tuning

Finisher::Lines Finisher::spectrum_lines(size_t from, size_t to, double around, double range) const {
    constexpr size_t size = 1024;
    std::vector<double> power(size);
    std::vector<Dot2> x(size);
    const size_t hop = std::max(size / 2, (to - from) / 300);
    for (size_t s = from; s + size <= to; s += hop) {
        for (size_t i = 0; i < size; ++i)
            x[i] = Dot2(at(s + i)) * (0.5 - 0.5 * std::cos(2 * pi * static_cast<double>(i) / size));
        fourier(x);
        for (size_t i = 0; i < size; ++i) power[(i + size / 2) % size] += std::norm(x[i]);
    }
    const auto level = [&](double hz) {
        const double k = hz / kept_rate * size + size / 2.0;
        const auto i = static_cast<size_t>(std::clamp(static_cast<int>(k), 1, static_cast<int>(size) - 3));
        const auto soft = [&](size_t j) { return (power[j - 1] + 2 * power[j] + power[j + 1]) / 4; };
        return soft(i) + (k - static_cast<double>(i)) * (soft(i + 1) - soft(i));
    };
    double best = -1, where = around;
    for (double hz = around - range; hz <= around + range; hz += 0.5) {
        const double both = level(hz - half_shift) + level(hz + half_shift);
        if (both > best) best = both, where = hz;
    }
    const auto stands_out = [&](double hz) {
        return 2 * level(hz) / (level(hz - 40) + level(hz + 40) + 1e-9);
    };
    return {where, stands_out(where - half_shift), stands_out(where + half_shift)};
}

// Paper is a clear white line all the time, and the lines before a chart are a very pure black one. A calm
// sea on a satellite picture is a line too, but a broad one at some grey, which isn't to be taken for black.
void Finisher::tune() {
    const Lines all = spectrum_lines(0, n_, 0, 300);
    paper_ = all.white > 5;
    const bool good = paper_ || all.black > 25;
    out_.tuned_off_hz = good ? all.hz : 0;
    off_.assign(n_ / block + 1, out_.tuned_off_hz);
    if (!good) return;

    std::vector<double> seen(off_.size(), NAN);
    double last = all.hz;
    for (size_t k = 0; k * block + block / 2 < n_; ++k) {
        stop_if_ending();
        const Lines now = spectrum_lines(k * block, std::min(n_, (k + 1) * block), last, 25);
        if (now.white > 4 || now.black > 25) seen[k] = last = now.hz;
    }
    for (size_t k = 0; k < off_.size(); ++k) {
        std::vector<double> near;
        for (size_t j = k > 2 ? k - 2 : 0; j < std::min(seen.size(), k + 3); ++j)
            if (!std::isnan(seen[j])) near.push_back(seen[j]);
        if (near.size() >= 3) off_[k] = middle_of(near);
    }
}

double Finisher::off_at(size_t i) const {
    const double k = std::clamp(static_cast<double>(i) / static_cast<double>(block) - 0.5, 0.0,
                                static_cast<double>(off_.size() - 1));
    const auto j = static_cast<size_t>(k);
    if (j + 1 >= off_.size()) return off_[j];
    return off_[j] + (k - static_cast<double>(j)) * (off_[j + 1] - off_[j]);
}

// ---- Shades

// The step from one sample to the next is smoothed before its angle is taken. So a weak moment counts for
// little, and most clicks of a weak signal vanish.
void Finisher::detect() {
    static constexpr std::array<float, 7> weights{-0.02f, 0.06f, 0.26f, 0.40f, 0.26f, 0.06f, -0.02f};
    dots_.resize(n_);
    std::array<Dot, 7> near;
    for (int k = 0; k < 7; ++k) near[static_cast<size_t>(k)] = step(k - 3);
    Dot turn(1, 0);
    for (size_t i = 0; i < n_; ++i) {
        if (i % 400 == 0) turn = Dot(std::polar(1.0, -2 * pi * off_at(i) / kept_rate));
        Dot sum;
        for (size_t k = 0; k < 7; ++k) sum += weights[k] * near[k];
        dots_[i] = sum * turn;
        std::copy(near.begin() + 1, near.end(), near.begin());
        near[6] = step(static_cast<int64_t>(i) + 4);
    }
    sound_ = {};
    shades_.resize(n_);
    std::transform(dots_.begin(), dots_.end(), shades_.begin(), grey);
}

// ---- The clock

// A black line with one white pulse: of 100 boxes 4 to 6 are white, side by side.
std::optional<Finisher::Pulse> Finisher::pulse_in(int row) const {
    std::array<float, 100> box{};
    double all = 0;
    for (int x = 0; x < 100; ++x) {
        float sum = 0;
        for (int k = 0; k < 20; ++k) {
            const double p = row * line_ + (x + k / 20.0) * line_ / 100;
            sum += shades_[std::min(n_ - 1, static_cast<size_t>(p))];
        }
        all += box[static_cast<size_t>(x)] = sum / 20;
    }
    double most = -1;
    int where = 0;
    for (int x = 0; x < 100; ++x) {
        double sum = 0;
        for (int k = 0; k < 5; ++k) sum += box[static_cast<size_t>((x + k) % 100)];
        if (sum > most) most = sum, where = x;
    }
    const double in = most / 5, beside = (all - most) / 95;
    if (in - beside < 0.45 || beside > 0.4) return {};
    int other = 0;  // the white edge of a satellite picture isn't the pulse
    for (int x = 0; x < 100; ++x)
        other += (x - where + 101) % 100 > 6 && box[static_cast<size_t>(x)] > (in + beside) / 2;
    if (other > 5) return {};

    const double from = row * line_ + (where + 2.5) * line_ / 100;
    double end = 0, top = -1;
    for (double e = 0.01 * line_; e < 0.045 * line_; ++e) {
        const auto near = [&](double p) {
            return shades_[static_cast<size_t>(std::clamp(p, 0.0, static_cast<double>(n_ - 1)))];
        };
        double fall = 0;
        for (int k = 1; k <= 30; ++k) fall += near(from + e - k) - near(from + e + k);
        if (fall > top) top = fall, end = from + e;
    }
    return Pulse{row, end};
}

std::vector<Finisher::Pulse> Finisher::pulses() const {
    std::vector<Pulse> out;
    for (int row = 0; row < std::min(rows(), 200); ++row)
        if (const auto p = pulse_in(row)) out.push_back(*p);
    return out;
}

// 60 pulses give the length of a line better than a satellite picture does, whose clouds lean by themselves.
std::optional<Finisher::Known> Finisher::clock_by_pulses() const {
    const auto all = pulses();
    if (all.size() < 20) return {};
    constexpr double close = 5;
    double line = true_line, first = 0;
    int most = 0;
    for (double ppm = -most_off; ppm <= most_off; ppm += 10) {
        const double l = line_at(ppm);
        for (const Pulse& a : all) {
            const double from = a.end - a.row * l;
            const auto n = std::count_if(all.begin(), all.end(), [&](const Pulse& b) {
                return std::abs(b.end - b.row * l - from) < close;
            });
            if (n > most) most = static_cast<int>(n), line = l, first = from;
        }
    }
    // A straight line through those that agree: how much later than on time each pulse ends.
    std::vector<std::pair<double, double>> good;
    for (const Pulse& p : all)
        if (std::abs(p.end - p.row * line - first) < close)
            good.emplace_back(p.row, p.end - p.row * true_line);
    const auto n = static_cast<double>(good.size());
    double x = 0, y = 0, xx = 0, xy = 0;
    for (const auto& [row, late] : good)
        x += row / n, y += late / n, xx += row * row / n, xy += row * late / n;
    const double spread = xx - x * x;
    if (n < 20 || spread < 30) return {};
    const double slope = (xy - x * y) / spread, start = y - slope * x;
    double wrong = 0;
    for (const auto& [row, late] : good) wrong += std::pow(late - slope * row - start, 2);
    const double unsure = std::sqrt(wrong / n / (n * spread)) / true_line * 1e6;
    return Known{slope / true_line * 1e6, std::max(1.0, unsure)};
}

// How sharp the mean of all lines is, laid one on the other at this length. The fourth power: one edge that
// runs all the way down (a frame, a black bar, a meridian) says more than many slanting coasts, which are
// sharpest at some wrong length.
double Finisher::sharpness(double line, int every, int columns) const {
    stop_if_ending();
    const int n = static_cast<int>(static_cast<double>(n_) / line) - 1;
    std::vector<double> sum(static_cast<size_t>(columns));
    for (int row = 0; row < n; row += every)
        for (int x = 0; x < columns; ++x)
            sum[static_cast<size_t>(x)] += shade(row * line + x * line / columns);
    double out = 0;
    for (int x = 0; x < columns; ++x)
        out += std::pow(
            (sum[static_cast<size_t>((x + 2) % columns)] - sum[static_cast<size_t>(x)]) * every / n, 4);
    return out;
}

Finisher::Best Finisher::sharpest(double around, double range) const {
    const double lines = static_cast<double>(n_) / true_line;
    const int every = std::max(1, static_cast<int>(lines) / 300);
    const double step = std::max(1.0, 1e6 / (256.0 * lines));
    std::vector<double> all;
    Best best{around, -1, 0};
    for (double ppm = around - range; ppm <= around + range; ppm += step) {
        all.push_back(sharpness(line_at(ppm), every, 512));
        if (all.back() > best.sharp) best.sharp = all.back(), best.ppm = ppm;
    }
    best.stands_out = best.sharp / (middle_of(all) + 1e-9);
    return best;
}

// Golden section.
double Finisher::sharpest_in(double low, double high) const {
    const double part = (std::sqrt(5.0) - 1) / 2;
    const auto sharp = [&](double ppm) { return sharpness(line_at(ppm), 1, 1024); };
    double x = high - part * (high - low), y = low + part * (high - low);
    double at_x = sharp(x), at_y = sharp(y);
    for (int i = 0; i < 12; ++i) {
        if (at_x > at_y) {
            high = y, y = x, at_y = at_x;
            at_x = sharp(x = high - part * (high - low));
        } else {
            low = x, x = y, at_x = at_y;
            at_y = sharp(y = low + part * (high - low));
        }
    }
    return (low + high) / 2;
}

// Whether there was anything to go by.
bool Finisher::clock() {
    constexpr double usual = 400;  // a radio's and a station's clock are nearer than that
    const auto known = clock_by_pulses();
    Best best = sharpest(known && std::abs(known->ppm) > usual * 0.85 ? known->ppm : 0, usual);
    if (!known && (best.stands_out < 9 || std::abs(best.ppm) > usual * 0.85)) {
        // Sound that went through a cheap sound card on its way.
        const Best far = sharpest(0, most_off);
        if (far.sharp >= 1.5 * best.sharp) best = far;
    }
    if (!known && best.stands_out < sharp_enough) return false;
    if (best.stands_out < sharp_enough) best.ppm = known->ppm;

    const double step = std::max(1.0, 1e6 / (256.0 * static_cast<double>(n_) / true_line));
    double low = best.ppm - step, high = best.ppm + step;
    // The ruled lines of a chart say it better than the pulses, unless they are far from them.
    if (known && (!paper_ || std::abs(best.ppm - known->ppm) > 60)) {
        low = known->ppm - 2 * known->unsure - 1;
        high = known->ppm + 2 * known->unsure + 1;
    }
    const double ppm = sharpest_in(low, high);
    line_ = line_at(ppm);
    out_.clock_ppm = -ppm;
    return true;
}

// ---- The frame

// How much of a line is this tone.
double Finisher::tone(int row, double hz) const {
    const auto from = static_cast<size_t>(row * line_);
    const size_t n = std::min(static_cast<size_t>(true_line), n_ - from);
    double mean = 0, all = 0;
    for (size_t i = 0; i < n; ++i) mean += shades_[from + i] / static_cast<double>(n);
    Dot2 sum, t(1, 0);
    const Dot2 w = std::polar(1.0, -2 * pi * hz / kept_rate);
    for (size_t i = 0; i < n; ++i) {
        const double v = shades_[from + i] - mean;
        sum += v * t;
        all += v * v;
        t *= w;
    }
    return 2 * std::norm(sum) / (static_cast<double>(n) * all + 1e-9);
}

bool Finisher::side_by_pulses() {
    auto all = pulses();
    for (Pulse& p : all) p.end = std::fmod(p.end - p.row * line_ + 2 * line_, line_);
    const auto apart = [&](double a, double b) { return std::remainder(a - b, line_); };
    constexpr double close = 12;
    double best = 0;
    int most = 0;
    for (const Pulse& p : all) {
        const auto n = std::count_if(all.begin(), all.end(),
                                     [&](const Pulse& q) { return std::abs(apart(p.end, q.end)) < close; });
        if (n > most) most = static_cast<int>(n), best = p.end;
    }
    if (most < 6) return false;
    double sum = 0;
    int last = 0;
    for (const Pulse& p : all) {
        if (std::abs(apart(p.end, best)) >= close) continue;
        sum += apart(p.end, best);
        if (!last || p.row - last <= 12) last = p.row;
    }
    side_ = std::fmod(best + sum / most + line_, line_);
    first_ = last + 1;
    return true;
}

// Many stations draw a black bar down the edge of every chart, 2 to 7 of 100 of its width. The line begins
// after it.
bool Finisher::side_by_bar(const Plane& p) {
    std::vector<bool> black;
    for (int x = 0; x < p.w; ++x) {
        float sum = 0;
        for (int y = 0; y < p.h; ++y) sum += p.at(x, y);
        black.push_back(sum < 0.12f * static_cast<float>(p.h));
    }
    int run = 0, longest = 0, end = 0;
    for (int x = 0; x < 2 * p.w; ++x) {
        run = black[static_cast<size_t>(x % p.w)] ? run + 1 : 0;
        if (run > longest && run <= p.w) longest = run, end = x % p.w;
    }
    if (longest < p.w / 50 || longest > p.w * 7 / 100) return false;
    side_ = (end + 1) % p.w * line_ / p.w;
    return true;
}

// Neighbouring columns are alike, except where one line ends and the next begins.
void Finisher::side_by_seam(const Plane& p) {
    if (p.h < 60) return;
    const auto columns = static_cast<size_t>(p.w);
    std::vector<double> mean(columns), power(columns), alike(columns);
    for (int x = 0; x < p.w; ++x) {
        const auto i = static_cast<size_t>(x);
        for (int y = 0; y < p.h; ++y) mean[i] += p.at(x, y) / static_cast<double>(p.h);
        for (int y = 0; y < p.h; ++y) power[i] += std::pow(p.at(x, y) - mean[i], 2);
    }
    for (int x = 0; x < p.w; ++x) {
        const int next = (x + 1) % p.w, down = next == 0;  // after the last column comes the next line
        const auto i = static_cast<size_t>(x), j = static_cast<size_t>(next);
        double sum = 0;
        for (int y = 0; y + down < p.h; ++y) sum += (p.at(x, y) - mean[i]) * (p.at(next, y + down) - mean[j]);
        alike[i] = sum / (std::sqrt(power[i] * power[j]) + 1e-9);
    }
    const double usual = middle_of(alike);
    double spread = 0;
    for (const double a : alike) spread += std::pow(a - usual, 2) / p.w;
    const auto least = std::min_element(alike.begin(), alike.end());
    if ((usual - *least) / (std::sqrt(spread) + 1e-9) < 4.5) return;
    side_ = static_cast<double>((least - alike.begin() + 1) % p.w) * line_ / p.w;
    out_.side_known = true;
}

void Finisher::frame() {
    const int n = rows();
    last_ = n;
    if (side_by_pulses()) {
        out_.side_known = out_.whole_beginning = true;
    } else {
        for (int row = 0; row < std::min(n, 60); ++row)
            if (tone(row, 300) > 0.3) first_ = row + 1;
        const int high = std::min(last_ - first_, 1500);
        if (high >= 40) {
            Plane p{600, high, std::vector<float>(static_cast<size_t>(600 * high))};
            for (int y = 0; y < p.h; ++y)
                for (int x = 0; x < p.w; ++x) p.at(x, y) = shade((first_ + y) * line_ + x * line_ / p.w);
            if (side_by_bar(p))
                out_.side_known = true;
            else
                side_by_seam(p);
        }
    }
    int run = 0;
    for (int row = first_ + 20; row < n; ++row) {
        run = tone(row, 450) > 0.3 ? run + 1 : 0;
        if (run < 3) continue;
        last_ = row - 2;
        out_.stopped = true;
        break;
    }
    last_ = std::max(last_, first_ + 1);
}

// ---- The picture

void Finisher::draw() {
    Plane p{chart_width, last_ - first_, {}};
    p.v.resize(static_cast<size_t>(p.w) * static_cast<size_t>(p.h));
    shades_ = {};
    {
        Plane strength = p;
        for (int y = 0; y < p.h; ++y)
            for (int x = 0; x < p.w; ++x) {
                const Dot d = between(dots_, (first_ + y) * line_ + side_ + (x + 0.5) * line_ / p.w);
                p.at(x, y) = grey(d) * 255;
                strength.at(x, y) = std::abs(d);
            }
        dots_ = {};
        weak_moments(p, strength);
    }
    stop_if_ending();
    streaks(p);
    stop_if_ending();
    out_.grain = grain(p);
    smooth(p, 1.8f * out_.grain, ending_);
    stop_if_ending();

    // A chart is mostly paper: that becomes white and the ink black. A satellite picture stays as it is.
    std::vector<float> some;
    for (size_t i = 0; i < p.v.size(); i += 7) some.push_back(p.v[i]);
    std::sort(some.begin(), some.end());
    const auto at = [&](int percent) { return some[some.size() * static_cast<size_t>(percent) / 100]; };
    const float paper = at(55), ink = at(1), rough = paper - at(25);
    const bool drawn = paper > 215 && ink < 90 && rough < 40;
    const float low = drawn ? ink : 0, high = drawn ? paper - std::clamp(rough, 4.0f, 40.0f) : 255;
    out_.picture = Raster(p.w, p.h, 1);
    std::transform(p.v.begin(), p.v.end(), out_.picture.dots.begin(), [&](float v) {
        return static_cast<uint8_t>(std::clamp((v - low) / (high - low), 0.0f, 1.0f) * 255 + 0.5f);
    });
}

// A moment much weaker than the lines above and below it is drawn mostly from those.
void Finisher::weak_moments(Plane& p, Plane& strength) {
    constexpr int wide = 61, half = wide / 2;
    std::vector<float> old(static_cast<size_t>(p.w));
    for (int y = 0; y < p.h; ++y) {
        for (int x = 0; x < p.w; ++x) old[static_cast<size_t>(x)] = strength.at(x, y);
        float sum = 0;
        for (int x = 0; x < wide; ++x) sum += old[static_cast<size_t>(x)];
        for (int x = half; x + half + 1 < p.w; ++x) {
            strength.at(x, y) = sum / wide;
            sum += old[static_cast<size_t>(x + half + 1)] - old[static_cast<size_t>(x - half)];
        }
    }
    const Plane was = p;
    for (int y = 1; y + 1 < p.h; ++y)
        for (int x = 0; x < p.w; ++x) {
            const float above = strength.at(x, y - 1), below = strength.at(x, y + 1),
                        here = strength.at(x, y);
            if (here >= 0.35f * std::min(above, below)) continue;
            p.at(x, y) = (above * was.at(x, y - 1) + below * was.at(x, y + 1) + here * was.at(x, y)) /
                         (above + below + here);
        }
}

// Noise and fades hit one line at a time and smear along it. What is drawn goes on in the next line.
void Finisher::streaks(Plane& p) {
    constexpr int wide = 9, half = wide / 2;
    const Plane was = p;
    const auto columns = static_cast<size_t>(p.w);
    std::vector<float> usual(columns), away(columns);
    for (int y = 1; y + 1 < p.h; ++y) {
        for (int x = 0; x < p.w; ++x) {
            const float a = was.at(x, y - 1), b = was.at(x, y), c = was.at(x, y + 1);
            const auto i = static_cast<size_t>(x);
            usual[i] = std::max(std::min(a, b), std::min(std::max(a, b), c));
            away[i] = b - usual[i];
        }
        float sum = 0;
        for (size_t x = 0; x < wide; ++x) sum += away[x];
        for (int x = half; x + half + 1 < p.w; ++x) {
            const auto i = static_cast<size_t>(x);
            if (std::abs(sum / wide) > 23 || std::abs(away[i]) > 92) p.at(x, y) = usual[i];
            sum += away[i + half + 1] - away[i - half];
        }
    }
}
}  // namespace

// ---- Keeping the sound

ChartSound::ChartSound() : step_(std::polar(1.0, -2 * pi * 1500 / rate)) {
    constexpr int taps = 63;
    constexpr double cut = 1150.0 / (rate / 2.0);
    double sum = 0;
    for (int i = 0; i < taps; ++i) {
        const double k = i - (taps - 1) / 2.0, t = static_cast<double>(i) / (taps - 1);
        const double wave = k == 0 ? cut : std::sin(pi * cut * k) / (pi * k);
        const double window = 0.42 - 0.5 * std::cos(2 * pi * t) + 0.08 * std::cos(4 * pi * t);
        filter_.push_back(static_cast<float>(wave * window));
        sum += filter_.back();
    }
    for (float& h : filter_) h /= static_cast<float>(sum);
}

void ChartSound::hear(std::span<const float> samples) {
    for (const float v : samples) {
        waiting_.push_back(Dot(turn_) * v);
        turn_ *= step_;
    }
    turn_ /= std::abs(turn_);
    constexpr size_t every = rate / static_cast<int>(kept_rate);
    const auto small = [](float v) {
        return static_cast<int16_t>(std::clamp(v * 32767, -32767.0f, 32767.0f));
    };
    size_t i = 0;
    for (; i + filter_.size() <= waiting_.size(); i += every) {
        Dot sum;
        for (size_t k = 0; k < filter_.size(); ++k) sum += filter_[k] * waiting_[i + k];
        kept_.push_back(small(sum.real()));
        kept_.push_back(small(sum.imag()));
    }
    waiting_.erase(waiting_.begin(), waiting_.begin() + static_cast<int64_t>(i));
}

static size_t values(double s) {
    return 2 * static_cast<size_t>(s * kept_rate);
}

void ChartSound::keep_only(double last_s) {
    // Not for every little piece.
    if (kept_.size() > values(last_s + 2)) kept_ = last(last_s);
}

void ChartSound::drop_last(double s) {
    kept_.resize(kept_.size() - std::min(kept_.size(), values(s)));
}

std::vector<int16_t> ChartSound::last(double s) const {
    return {kept_.end() - static_cast<int64_t>(std::min(kept_.size(), values(s))), kept_.end()};
}

Chart finish_chart(std::vector<int16_t> sound, const std::function<bool()>& ending) {
    try {
        return Finisher(std::move(sound), ending).run();
    } catch (const GaveUp&) {
        return {};
    }
}
}  // namespace ox::digital
