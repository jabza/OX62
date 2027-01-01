#include "time_ear.hpp"

#include <algorithm>
#include <cmath>

#include "digital/reader.hpp"
#include "fourier.hpp"

namespace ox::digital {
namespace {
constexpr int clear_s = 5;
constexpr int look_every = 5 * rate;
constexpr double same_s = 0.010, apart_s = 60;  // two answers count when they say the same, a minute apart
constexpr int code_carrier_hz = 500;

constexpr uint64_t every_minute = ~uint64_t{0};
constexpr uint64_t from_to(int from, int to) {
    return ((uint64_t{1} << (to - from + 1)) - 1) << from;
}
constexpr uint64_t rwm_long = from_to(10, 19) | from_to(40, 49),
                   rwm_short = from_to(20, 29) | from_to(50, 59);
// In between it sends UT1, up to a second away.
constexpr uint64_t bpm = from_to(0, 9) | from_to(15, 24) | from_to(30, 39) | from_to(45, 54);

int minute_of(double time) {
    return static_cast<int>(static_cast<int64_t>(std::floor(time / 60)) % 60);
}

// How far the frequency stands out from what is usual between 300 and 2,700 Hz.
double clearness(const std::vector<float>& sound, double hz) {
    constexpr size_t size = 4096;
    constexpr double step = static_cast<double>(rate) / size;
    std::vector<double> power(size / 2);
    std::vector<std::complex<double>> x(size);
    for (size_t from = 0; from + size <= sound.size(); from += size / 2) {
        for (size_t i = 0; i < size; ++i)
            x[i] = sound[from + i] * (0.5 - 0.5 * std::cos(2 * M_PI * static_cast<double>(i) / size));
        fourier(x);
        for (size_t i = 0; i < size / 2; ++i) power[i] += std::norm(x[i]);
    }
    const auto at = static_cast<int64_t>(std::lround(hz / step));
    double here = 0;
    for (int64_t i = at - 4; i <= at + 4; ++i) here += power[static_cast<size_t>(i)] / 9;
    std::vector<double> usual(power.begin() + static_cast<int64_t>(300 / step),
                              power.begin() + static_cast<int64_t>(2700 / step));
    const auto middle = usual.begin() + std::ssize(usual) / 2;
    std::nth_element(usual.begin(), middle, usual.end());
    return 10 * std::log10((here + 1e-12) / (*middle + 1e-12));
}
}  // namespace

const std::vector<TimeEar::Station>& TimeEar::stations(TimeGroup group) {
    static const std::vector<Station> rwm{{"RWM", {1000, 0.5, 0.1}, 0, rwm_long},
                                          {"RWM", {1000, 0.5, 0.04, true}, 0, rwm_short}};
    static const std::vector<Station> others{{"WWV", {1500, 0.8, 0.005}, 0, every_minute},
                                             {"WWVH", {1700, 0.8, 0.005}, 0, every_minute},
                                             {"BPM", {1500, 0.3, 0.01}, 0.020, bpm}};
    return group == TimeGroup::rwm ? rwm : others;
}

int marks_soon(TimeGroup group, double time) {
    if (group != TimeGroup::rwm) return 5;
    int n = 0;
    for (int m = 1; m <= 5; ++m) n += (rwm_long | rwm_short) >> minute_of(time + 60 * m) & 1;
    return n;
}

TimeEar::TimeEar(TimeGroup group, bool clock_is_set) : group_(group), clock_is_set_(clock_is_set) {
    for (const Station& s : stations(group)) all_.push_back({&s, {}, 0, {}});
    if (group == TimeGroup::wwv) code_.emplace(code_carrier_hz);
}

double TimeEar::clock_at(double s) const {
    const double all = static_cast<double>(samples_) / rate;
    return time_ + s + (all > 0 ? drift_s_ * s / all : 0);
}

void TimeEar::hear(double time, std::span<const float> samples) {
    if (heard_.ahead_s) return;
    if (samples_ == 0) time_ = time;
    const double s = static_cast<double>(samples_) / rate;
    drift_s_ = time - time_ - s;
    if (!heard_.clear_db) {
        first_.insert(first_.end(), samples.begin(), samples.end());
        if (first_.size() >= static_cast<size_t>(clear_s * rate)) {
            heard_.clear_db = clearness(first_, group_ == TimeGroup::rwm ? 1000 : code_carrier_hz);
            first_ = {};
        }
    }
    for (Listening& l : all_) {
        // Only in the minutes in which it marks UTC, and anew after those in which it doesn't.
        if (clock_is_set_ && !(l.station->minutes >> minute_of(time) & 1)) {
            l.marks.reset();
            continue;
        }
        if (!l.marks) l.marks.emplace(l.station->pulses), l.begun_s = s;
        l.marks->hear(samples);
    }
    if (code_) code_->hear(samples);
    samples_ += std::ssize(samples);
    heard_.s = static_cast<double>(samples_) / rate;
    if (samples_ - looked_ >= look_every) {
        looked_ = samples_;
        look();
    }
    if (code_ && minute_) read_minute();
}

void TimeEar::look() {
    for (Listening& l : all_)
        if (l.marks && !heard_.ahead_s) look_at(l);
}

void TimeEar::look_at(Listening& l) {
    const MinuteMark::Answer a = l.marks->look();
    if (!a.found) return;
    const double at = l.begun_s + a.at;
    if (l.station == &stations(TimeGroup::wwv).front()) {
        if (!minute_) base_ = at;
        minute_ = at;
    }
    if (heard_.name.empty()) heard_.name = l.station->name;
    // The marks were laid on one another, so what they say is of the middle of all that was heard.
    const double all = static_cast<double>(samples_) / rate;
    const double mark = clock_at(at) + drift_s_ * (0.5 - at / all) + l.station->early_s;
    const double ahead = std::round(mark / 60) * 60 - mark;
    const bool sure = std::any_of(l.said.begin(), l.said.end(), [&](const Said& s) {
        return all - s.heard_s >= apart_s && std::abs(std::remainder(ahead - s.ahead_s, 60)) <= same_s;
    });
    l.said.push_back({all, ahead});
    // Marks don't say which minute it is. While WWV's code speaks of another one, it has to settle that.
    if (sure && clock_is_set_ && !heard_.other_minute) answer(l.station->name, ahead);
}

// Reads the code of the last whole minute, once.
void TimeEar::read_minute() {
    const double s = static_cast<double>(samples_) / rate;
    const double begins = *minute_ + 60 * std::floor((s - 59.9 - *minute_) / 60 + 0.001);
    const int n = static_cast<int>(std::lround((begins - base_) / 60));
    if (begins < 0 || minutes_.contains(n) || !code_->whole(begins * rate)) return;
    const MinuteLevels levels = code_->levels(begins * rate);
    const auto read = read_code(levels);
    minutes_[n] = read;
    date_.add(n, levels);

    const auto ahead = [&](std::time_t utc, int minute) {
        return static_cast<double>(utc) -
               clock_at(*minute_ + 60 * std::lround((base_ - *minute_) / 60) + 60 * minute);
    };
    if (read) {
        heard_.other_minute = std::abs(ahead(*read, n)) > 30;
        for (const auto& [m, other] : minutes_)
            if (m != n && other && *read - *other == (n - m) * 60) return answer("WWV", ahead(*read, n));
    }
    if (const auto first = date_.look()) answer("WWV", ahead(*first, 0));
}

void TimeEar::answer(const char* name, double ahead_s) {
    heard_.name = name;
    heard_.ahead_s = ahead_s;
}
}  // namespace ox::digital
