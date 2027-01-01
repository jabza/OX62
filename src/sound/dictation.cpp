#include "dictation.hpp"

#include <algorithm>
#include <cmath>

#include "speech.hpp"

namespace ox {
namespace {
constexpr double longest_s = 60;
constexpr double silence_s = 3;
// The chip makes way for the microphone a moment after it's asked to, and what was still on its way from the
// receiver must never be sent.
constexpr double receiver_s = 0.3;
constexpr auto nothing_heard = "Nothing heard. Recording needs the hand microphone.";
}  // namespace

Dictation::Dictation(Loop& loop, Speaker& speaker, std::function<void()> changed,
                     std::function<void(const std::string&)> tell)
    : loop_(loop), speaker_(speaker), changed_(std::move(changed)), tell_(std::move(tell)) {}

void Dictation::start(int n, int rate, std::function<void(std::vector<float>)> done) {
    if (n_) throw Refused("It's already recording a message.");
    speaker_.use_mic([this](bool lent) {
        if (!lent) return stop_because("The microphone can't be used right now.");
        listener_ = std::make_unique<Listener>(
            "ox62.radio", rate_, [this](std::span<const float> s) { heard(s); }, &loop_);
    });
    n_ = n;
    rate_ = rate;
    done_ = std::move(done);
    samples_.clear();
    to_skip_ = static_cast<size_t>(receiver_s * rate);
    level_db_ = -100;
    heard_something_ = false;
    changed_();
}

void Dictation::heard(std::span<const float> samples) {
    const size_t skipped = std::min(to_skip_, samples.size());
    to_skip_ -= skipped;
    samples = samples.subspan(skipped);
    if (samples.empty()) return;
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
    speaker_.leave_mic();
    samples_.clear();
    n_ = 0;
    changed_();
}

json Dictation::now() const {
    if (!n_) return nullptr;
    const double seconds = static_cast<double>(samples_.size()) / rate_;
    return {{"n", n_},
            {"state", "recording"},
            {"left_s", std::round((longest_s - seconds) * 10) / 10},
            {"level_db", std::round(level_db_)}};
}
}  // namespace ox
