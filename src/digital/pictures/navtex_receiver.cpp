#include "navtex_receiver.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

#include "digital/reader.hpp"
#include "fourier.hpp"

namespace ox::digital {
namespace {
constexpr double pi = std::numbers::pi;
constexpr double kept_rate = 4000;
constexpr double half_shift = 85;
constexpr double bit = kept_rate / 100;  // samples
constexpr int64_t second = static_cast<int64_t>(kept_rate);
constexpr double middle_hz = 1000, search_hz = 100;
constexpr size_t window = 2048;  // of the spectrum
constexpr size_t looks_back = 4 * 4000;

double bessel(double x) {
    double sum = 1, term = 1;
    for (int k = 1; k < 200 && term > 1e-18 * sum; ++k) {
        term *= x / (2 * k) * (x / (2 * k));
        sum += term;
    }
    return sum;
}

template <class T>
T middle_of(std::vector<T>& v) {
    const auto m = v.begin() + std::ssize(v) / 2;
    std::nth_element(v.begin(), m, v.end());
    return *m;
}

// The difference between two times in a bit, the short way round.
double around(double samples) {
    samples += bit / 2;
    return samples - bit * std::floor(samples / bit) - bit / 2;
}

void mixed(std::span<const Dot> in, Mixer& mixer, LowPass& filter, std::vector<Dot>& out) {
    std::vector<Dot> moved(in.begin(), in.end());
    for (Dot& d : moved) d *= mixer.next();
    filter.run(moved, out);
}
}  // namespace

// ---- Mixer and filter

void Mixer::set(double samples_a_second, double hz) {
    step_ = std::polar(1.0, -2 * pi * hz / samples_a_second);
}

Dot Mixer::next() {
    const Dot out(now_);
    now_ *= step_;
    if (++n_ % 1024 == 0) now_ /= std::abs(now_);
    return out;
}

// A sinc in a Kaiser window.
LowPass::LowPass(double samples_a_second, double cutoff, double transition, double down_db, size_t one_of)
    : one_of_(one_of) {
    const double high = samples_a_second / 2, beta = 0.1102 * (down_db - 8.7);
    const int n = static_cast<int>(std::ceil((down_db - 7.95) / 2.285 / (pi * transition / high) + 1)) | 1;
    double sum = 0;
    for (int i = 0; i < n; ++i) {
        const double k = i - (n - 1) / 2.0, c = cutoff / high, r = 2.0 * i / (n - 1) - 1;
        const double wave = k == 0 ? 1 : std::sin(pi * c * k) / (pi * c * k);
        taps_.push_back(
            static_cast<float>(wave * bessel(beta * std::sqrt(std::max(0.0, 1 - r * r))) / bessel(beta)));
        sum += taps_.back();
    }
    for (float& h : taps_) h /= static_cast<float>(sum);
    before_.resize(taps_.size() - 1);
}

void LowPass::run(std::span<const Dot> in, std::vector<Dot>& out) {
    work_ = before_;
    work_.insert(work_.end(), in.begin(), in.end());
    out.clear();
    size_t i = skip_;
    for (; i < in.size(); i += one_of_) {
        float re = 0, im = 0;
        for (size_t k = 0; k < taps_.size(); ++k) {  // the taps are the same from both ends
            re += taps_[k] * work_[i + k].real();
            im += taps_[k] * work_[i + k].imag();
        }
        out.emplace_back(re, im);
    }
    skip_ = i - in.size();
    std::copy(work_.end() - std::ssize(before_), work_.end(), before_.begin());
}

// ---- Sound in

NavtexReceiver::NavtexReceiver()
    : first_(rate, 2000, 800, 60, 3),
      own_filter_(kept_rate, 170, 100, 60),
      above_filter_(own_filter_),
      below_filter_(own_filter_),
      mark_filter_(kept_rate, 70, 100, 50),
      space_filter_(mark_filter_) {
    to_middle_.set(rate, middle_hz);
    half_.set(kept_rate, half_shift);
    late_ = (own_filter_.length() - 1) / 2.0 - (mark_filter_.length() - 1) / 2.0 + 0.0225 * bit;
    tune(0);
}

void NavtexReceiver::hear(std::span<const float> samples, std::vector<NavtexLetter>& out) {
    std::vector<Dot> moved, less;
    moved.reserve(samples.size());
    for (const float x : samples) moved.push_back(to_middle_.next() * x);
    first_.run(moved, less);
    silence_clicks(less);
    read_bits(out);
}

// What is more than 6 times as strong as usual in its half second goes, with one sample on either side.
void NavtexReceiver::silence_clicks(std::span<const Dot> in) {
    constexpr size_t half = static_cast<size_t>(second / 2);
    raw_.insert(raw_.end(), in.begin(), in.end());
    while (raw_.size() - click_.size() >= half) {
        std::vector<float> strong;
        for (size_t i = click_.size(); strong.size() < half; ++i) strong.push_back(std::abs(raw_[i]));
        std::vector<float> sorted = strong;
        const float limit = 6 * middle_of(sorted);
        for (const float s : strong) click_.push_back(s > limit);
    }
    if (click_.size() < 2) return;
    const size_t n = click_.size() - 1;
    std::vector<Dot> out(n);
    for (size_t i = 0; i < n; ++i) {
        if (!click_before_ && !click_[i] && !click_[i + 1]) out[i] = raw_[i];
        click_before_ = click_[i];
    }
    raw_.erase(raw_.begin(), raw_.begin() + static_cast<int64_t>(n));
    click_.erase(click_.begin(), click_.begin() + static_cast<int64_t>(n));
    whole_seconds(out);
}

// In pieces that end on whole seconds, so the size of what comes in changes nothing.
void NavtexReceiver::whole_seconds(std::span<const Dot> in) {
    while (!in.empty()) {
        if (in_ % second == 0) search();
        const auto piece = in.first(std::min(in.size(), static_cast<size_t>(second - in_ % second)));
        in = in.subspan(piece.size());
        in_ += std::ssize(piece);
        recent_.insert(recent_.end(), piece.begin(), piece.end());
        if (recent_.size() > looks_back) recent_.erase(recent_.begin(), recent_.end() - looks_back);
        demodulate(piece);
        if (have_ && in_ % second == 0 && new_steps_ >= 100) follow_tones();
    }
}

// ---- Where the station is

void NavtexReceiver::search() {
    if (recent_.size() < looks_back || (have_ && in_ < next_look_)) return;
    if (have_) next_look_ = in_ + 8 * second;
    const Found f = look();
    if (f.stands_out < 2.5) return;
    if (have_) {
        // Only for one that is clearly elsewhere and stronger, and when ours isn't read well.
        const bool ours_is_fine = healthy_ > 0 && bits_ - healthy_ <= 600;
        if (std::abs(f.hz - off_) < 25 || f.both < 1.5 * f.here || ours_is_fine) return;
    }
    tune(f.hz);
    placed_ = f.hz;
    have_ = true;
    silent_ = 0;
    healthy_ = 0;
}

NavtexReceiver::Found NavtexReceiver::look() const {
    std::vector<float> power(window), smooth(window);
    std::vector<Dot2> x(window);
    for (size_t s = 0; s + window <= recent_.size(); s += window / 2) {
        for (size_t i = 0; i < window; ++i)
            x[i] = Dot2(recent_[s + i]) * (0.5 - 0.5 * std::cos(2 * pi * static_cast<double>(i) / window));
        fourier(x);
        for (size_t i = 0; i < window; ++i)
            power[(i + window / 2) % window] += static_cast<float>(std::norm(x[i]));
    }
    constexpr double step = kept_rate / window;
    constexpr size_t wide = 10;  // 20 Hz
    double sum = 0;
    for (size_t i = 0; i < window + wide; ++i) {
        if (i < window) sum += power[i];
        if (i >= wide) sum -= power[i - wide];
        if (i >= wide / 2 && i - wide / 2 < window) smooth[i - wide / 2] = static_cast<float>(sum / wide);
    }
    const auto at = [&](double hz) {
        const double k = hz / step + window / 2.0;
        const auto i = static_cast<size_t>(std::clamp(static_cast<int>(k), 0, static_cast<int>(window) - 2));
        return smooth[i] + (k - static_cast<double>(i)) * (smooth[i + 1] - smooth[i]);
    };
    const auto weaker = [&](double hz) { return std::min(at(hz - half_shift), at(hz + half_shift)); };
    // The usual level comes from 400 Hz to either side, the station only from where one may be.
    std::vector<double> sums, weak;
    Found out{0, -1, 0, weaker(off_)};
    double top = 0;
    for (double hz = -400; hz <= 400; hz += 0.5) {
        sums.push_back(at(hz - half_shift) + at(hz + half_shift));
        weak.push_back(weaker(hz));
        if (std::abs(hz) > search_hz) continue;
        top = std::max(top, sums.back());
        if (weak.back() > out.both) out.both = weak.back(), out.hz = hz;
    }
    out.stands_out = std::min(top / (middle_of(sums) + 1e-30), out.both / (middle_of(weak) + 1e-30));
    return out;
}

void NavtexReceiver::tune(double hz) {
    off_ = hz;
    own_.set(kept_rate, hz);
    above_.set(kept_rate, hz + 350);
    below_.set(kept_rate, hz - 350);
    mark_.set(kept_rate, hz + half_shift);
    space_.set(kept_rate, hz - half_shift);
    ignore_ = (second_ + 2) * 100;
    steps_hz_.clear();
    new_steps_ = 0;
}

void NavtexReceiver::follow_tones() {
    std::vector<float> high, low;
    for (const float v : steps_hz_) (v > 0 ? high : low).push_back(v);
    if (steps_hz_.size() < 200 || high.size() < 60 || low.size() < 60) return;
    const float up = middle_of(high), down = middle_of(low);
    const double wrong = (up + down) / 2;
    new_steps_ = 0;
    if (std::min(up, -down) >= 0.4 * half_shift && std::abs(wrong) <= 30) healthy_ = bits_;
    if (std::abs(wrong) < 0.5) return;
    const double to = off_ + std::clamp(0.7 * wrong, -20.0, 20.0);
    if (const double hz = std::clamp(to, placed_ - 30, placed_ + 30); hz != off_) tune(hz);
}

// ---- The tones

void NavtexReceiver::demodulate(std::span<const Dot> in) {
    std::vector<Dot> own, above, below, mark, space;
    mixed(in, own_, own_filter_, own);
    mixed(in, above_, above_filter_, above);
    mixed(in, below_, below_filter_, below);
    mixed(in, mark_, mark_filter_, mark);
    mixed(in, space_, space_filter_, space);
    for (size_t i = 0; i < own.size(); ++i) {
        own_step_.push_back(own[i] * std::conj(last_));
        last_ = own[i];
        const Dot half = half_.next();
        own_mark_.push_back(own[i] * half);
        own_space_.push_back(own[i] * std::conj(half));
        own_power_ += std::norm(own[i]);
        above_power_ += std::norm(above[i]);
        below_power_ += std::norm(below[i]);
        // It falls to nothing where one tone gives way to the other, and that is the edge of a bit.
        const float p = std::norm(mark[i]), q = std::norm(space[i]);
        const float sure = (p - q) * (p - q) / (p + q + 1e-20f);
        const auto quarter = static_cast<size_t>(4 * (n_ % second) / second);
        const double part = static_cast<double>(n_ % static_cast<int64_t>(bit)) / bit;
        clock_[quarter] += std::polar(static_cast<double>(sure), -2 * pi * part);
        weight_[quarter] += sure;
        if (++n_ % second == 0) second_over();
    }
}

// ---- When the bits begin

double NavtexReceiver::begins(Dot2 clock) const {
    return -std::arg(clock) / (2 * pi) * bit + late_;
}

// Once a second: where do the bits begin, and is there a signal at all?
void NavtexReceiver::second_over() {
    Dot2 all;
    double weight = 0;
    for (size_t k = 0; k < 4; ++k) all += clock_[k], weight += weight_[k];
    // The quieter side counts, so that a strong neighbour on one side doesn't hide the station.
    const double beside = std::min(above_power_, below_power_);
    const double over_db = 10 * std::log10((own_power_ + 1e-20) / (beside + 1e-20));
    if (std::abs(all) / (weight + 1e-20) >= 0.015 && over_db >= 1.5) {
        const double at = begins(all), in_bit = at - bit * std::floor(at / bit);
        begin_ = clocked_ ? begin_ + 0.4 * around(in_bit - begin_) : in_bit;
        clocked_ = true;
        lost_ = 0;
    } else if (++lost_ >= 3) {
        clocked_ = false;
    }
    silent_ = clocked_ ? 0 : silent_ + 1;
    if (silent_ >= 10 && have_) {
        have_ = false;
        steps_hz_.clear();
    }
    std::array<double, 4> quarters;
    quarters.fill(begin_);
    if (clocked_)
        follow_jumps(quarters);
    else
        may_have_jumped_ = false;
    for (int i = 0; i < 100; ++i)
        waiting_.push_back(
            {static_cast<double>(second_ * 100 + i) * bit + quarters[static_cast<size_t>(i / 25)], clocked_});
    ++second_;
    clock_ = {};
    weight_ = {};
    own_power_ = above_power_ = below_power_ = 0;
}

// A station may begin its next message with a jump. Two quarters of a second in a row that agree are believed
// at once.
void NavtexReceiver::follow_jumps(std::array<double, 4>& quarters) {
    struct Jump {
        bool there = false;
        double by = 0;
    };
    const auto far = [](double by) { return std::abs(by) > 0.1 * bit; };
    std::array<Jump, 5> jumps;  // the last quarter of the second before, and this one's
    if (may_have_jumped_) {
        const double by = around(jumped_to_ - begin_);
        jumps[0] = {far(by), by};
    }
    for (size_t k = 0; k < 4; ++k) {
        const double by = around(begins(clock_[k]) - begin_);
        jumps[k + 1] = {std::abs(clock_[k]) / (weight_[k] + 1e-20) >= 0.03 && far(by), by};
    }
    const auto agree = [](const Jump& a, const Jump& b) {
        return a.there && b.there && std::abs(a.by - b.by) <= 0.075 * bit;
    };
    bool moved = false;
    for (size_t k = 1; k <= 4; ++k) {
        if (!agree(jumps[k], jumps[k - 1]) && !(k < 4 && agree(jumps[k], jumps[k + 1]))) continue;
        quarters[k - 1] = begin_ + jumps[k].by;
        moved = k == 4;
    }
    may_have_jumped_ = jumps[4].there && !moved;
    jumped_to_ = begin_ + jumps[4].by;
    if (moved) begin_ += jumps[4].by;
}

// ---- The bits

Dot NavtexReceiver::sum(const std::vector<Dot>& v, double from, double to) const {
    const auto i = static_cast<int64_t>(std::floor(from)), j = static_cast<int64_t>(std::floor(to));
    const auto at = [&](int64_t k) { return v[static_cast<size_t>(k - from_)]; };
    Dot out;
    for (int64_t k = i; k < j; ++k) out += at(k);
    return out + static_cast<float>(to - static_cast<double>(j)) * at(j) -
           static_cast<float>(from - static_cast<double>(i)) * at(i);
}

float NavtexReceiver::bit_at(double from, double to) {
    const float mark = std::abs(sum(own_mark_, from, to)), space = std::abs(sum(own_space_, from, to));
    if (usual_mark_ == 0 || usual_space_ == 0) usual_mark_ = usual_space_ = mark + space;
    // Each tone against its own usual strength, as one of them may fade alone.
    float& usual = mark > space ? usual_mark_ : usual_space_;
    usual += 0.04f * (std::max(mark, space) - usual);
    if (have_ && bits_ >= ignore_) {
        const double hz = std::arg(sum(own_step_, from, to)) * kept_rate / (2 * pi);
        steps_hz_.push_back(static_cast<float>(std::clamp(hz, -127.5, 127.5)));
        if (steps_hz_.size() > 300) steps_hz_.erase(steps_hz_.begin());
        ++new_steps_;
    }
    return std::clamp(mark / (usual_mark_ + 1e-20f) - space / (usual_space_ + 1e-20f), -1.5f, 1.5f);
}

void NavtexReceiver::read_bits(std::vector<NavtexLetter>& out) {
    size_t done = 0;
    for (; done < waiting_.size(); ++done) {
        const double from = waiting_[done].at - bit / 2, to = waiting_[done].at + bit / 2;
        if (from >= 0 && to > static_cast<double>(n_) - 1) break;
        const bool there = from >= 0 && waiting_[done].good && std::floor(from) >= static_cast<double>(from_);
        const float b = there ? bit_at(from, to) : 0;
        ++bits_;
        letters_.hear(b, out);
    }
    waiting_.erase(waiting_.begin(), waiting_.begin() + static_cast<int64_t>(done));
    forget_old();
}

void NavtexReceiver::forget_old() {
    double keep = static_cast<double>(second_ * second) + std::min(begin_, 0.0) - 3 * bit;
    keep = std::min(keep, waiting_.empty() ? static_cast<double>(n_) : waiting_[0].at - bit / 2 - 1);
    const auto n = std::min<int64_t>(static_cast<int64_t>(std::floor(keep)) - from_, std::ssize(own_mark_));
    if (n <= 0) return;
    for (auto* v : {&own_step_, &own_mark_, &own_space_}) v->erase(v->begin(), v->begin() + n);
    from_ += n;
}
}  // namespace ox::digital
