#include "dictation.hpp"

#include <algorithm>
#include <cmath>

#include "speech.hpp"

namespace ox {
namespace {
constexpr double longest_s = 60;
constexpr double silence_s = 3;
// What is still on its way from the receiver when the chip changes to the microphone must never be sent.
// PipeWire knows its own part of that way. The chip's is a guess.
constexpr Millis on_its_way(100);
constexpr Millis mic_limit(3000);
constexpr auto nothing_heard = "Nothing heard. Recording needs the hand microphone.";
constexpr auto no_mic = "The microphone can't be used right now.";
}  // namespace

Dictation::Dictation(Loop& loop, Speaker& speaker, std::function<void()> changed,
                     std::function<void(const std::string&)> tell)
    : loop_(loop), speaker_(speaker), changed_(std::move(changed)), tell_(std::move(tell)) {}

void Dictation::start(int n, int rate, std::function<void(std::vector<float>)> done) {
    if (n_) throw Refused("It's already recording a message.");
    speaker_.use_mic([this](bool lent) {
        if (!lent) stop_because(no_mic);
    });
    n_ = n;
    rate_ = rate;
    done_ = std::move(done);
    samples_.clear();
    mic_since_.reset();
    level_db_ = -100;
    heard_something_ = false;
    // Already now, because it takes a moment to begin, and that would be missing from the first word.
    listener_ = std::make_unique<Listener>(
        "ox62.radio", rate, [this](std::span<const float> s, Moment from) { heard(s, from); }, &loop_);
    waits_for_mic_ = loop_.after(mic_limit, [this] {
        waits_for_mic_ = 0;
        stop_because(no_mic);
    });
    changed_();
}

void Dictation::hears_mic(bool now) {
    if (!n_ || !now || mic_since_) return;
    mic_since_ = std::chrono::steady_clock::now() + on_its_way;
}

void Dictation::heard(std::span<const float> samples, Moment from) {
    if (!mic_since_) return;
    if (waits_for_mic_) {  // this is the first piece
        const double early = std::chrono::duration<double>(*mic_since_ - from).count();
        samples = samples.subspan(std::min(samples.size(), size_t(std::max(early, 0.0) * rate_)));
        if (samples.empty()) return;
        loop_.cancel(std::exchange(waits_for_mic_, 0));
        changed_();
    }
    const auto longest = static_cast<size_t>(longest_s * rate_);
    samples_.insert(samples_.end(), samples.begin(), samples.end());
    level_db_ = level_db(samples);
    heard_something_ |= level_db_ > heard_nothing_db;
    if (samples_.size() >= longest) return stop(true);
    if (!heard_something_ && static_cast<double>(samples_.size()) > silence_s * rate_)
        stop_because(nothing_heard);
}

void Dictation::stop(bool keep) {
    if (!n_) return;
    auto samples = std::move(samples_);
    const auto done = std::move(done_);
    const int rate = rate_;
    end();
    if (!keep) return;
    samples = clean_speech(std::move(samples), rate);
    samples.empty() ? tell_(nothing_heard) : done(std::move(samples));
}

void Dictation::stop_because(const std::string& sentence) {
    if (!n_) return;
    end();
    tell_(sentence);
}

void Dictation::end() {
    listener_.reset();
    loop_.cancel(std::exchange(waits_for_mic_, 0));
    speaker_.leave_mic();
    samples_.clear();
    n_ = 0;
    changed_();
}

json Dictation::now() const {
    if (!n_) return nullptr;
    const double seconds = static_cast<double>(samples_.size()) / rate_;
    return {{"n", n_},
            {"state", waits_for_mic_ ? "starting" : "recording"},  // what is said now isn't in it yet
            {"left_s", std::round((longest_s - seconds) * 10) / 10},
            {"level_db", std::round(level_db_)}};
}
}  // namespace ox
