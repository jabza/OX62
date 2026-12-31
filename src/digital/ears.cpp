#include "ears.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ox::digital {
namespace {
using namespace std::chrono_literals;
using Seconds = std::chrono::duration<double>;
using std::chrono::steady_clock;

// More than this is sound that is missing: PipeWire loses 21 ms at a time, and the moments it gives waver by
// less than 0.1 ms on a computer. It has to be under half of a piece, and more than twice what they waver.
constexpr Seconds wavers = 10ms;
// The sound card's clock and the computer's go apart, by some seconds a day. This much of what they are apart
// is taken back with each piece, which is far less than anybody could hear.
constexpr double follows = 0.02;
// A longer hole isn't filled: no turn is that long, so nothing could go on after it.
constexpr Seconds longest_hole = 150s;
constexpr double clock_was_set_s = 0.05;
constexpr auto deaf_after = 5s;

Seconds length(size_t samples) {
    return Seconds(static_cast<double>(samples) / rate);
}

steady_clock::duration whole(Seconds s) {
    return std::chrono::duration_cast<steady_clock::duration>(s);
}
}  // namespace

void Joiner::piece(std::span<const float> samples, Moment at) {
    if (next_) {
        const Seconds apart = at - *next_;
        if (apart > longest_hole || apart < -longest_hole) {
            next_.reset();
        } else if (apart > wavers) {
            silence(static_cast<size_t>(std::lround(apart.count() * rate)));
        } else if (apart < -wavers) {
            // It was heard already, as silence or before PipeWire began anew.
            const auto old = static_cast<size_t>(std::lround(-apart.count() * rate));
            if (old >= samples.size()) return;
            samples = samples.subspan(old);
        } else {
            *next_ += whole(follows * apart);
        }
    }
    if (!next_) {
        next_ = at;
        next_time_.reset();
    }
    give(samples);
}

void Joiner::silence(size_t samples) {
    static const std::vector<float> nothing(1200);
    while (samples) {
        const size_t n = std::min(samples, nothing.size());
        give(std::span(nothing).first(n));
        samples -= n;
    }
}

void Joiner::give(std::span<const float> samples) {
    const double time = clock_.at(*next_);
    const bool anew = !next_time_ || std::abs(time - *next_time_) > clock_was_set_s;
    next_time_ = time + length(samples.size()).count();
    *next_ += whole(length(samples.size()));
    joined_({time, anew, samples});
}

Ears::Ears(Loop& loop, const Clock& clock, std::function<void(const Sound&)> heard,
           std::function<void(bool)> deaf, const std::string& node)
    : loop_(loop),
      joiner_(clock, std::move(heard)),
      deaf_(std::move(deaf)),
      last_(steady_clock::now()),
      timer_(loop.every(500ms, [this] { look(); })) {
    listener_ = std::make_unique<Listener>(
        node, rate,
        [this](std::span<const float> s, steady_clock::time_point at) {
            last_ = steady_clock::now();
            if (is_deaf_) look();
            joiner_.piece(s, at);
        },
        &loop);
}

Ears::~Ears() {
    loop_.cancel(timer_);
}

void Ears::look() {
    const bool now = steady_clock::now() - last_ > deaf_after;
    if (std::exchange(is_deaf_, now) != now) deaf_(now);
}
}  // namespace ox::digital
