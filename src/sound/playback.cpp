#include "playback.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>

#include "common/paths.hpp"
#include "recordings.hpp"
#include "watch_recorder.hpp"

namespace ox {
namespace {
// Closer to live than this is live.
constexpr double live_s = 0.5;
double tenths(double s) {
    return std::round(s * 10) / 10;
}
}  // namespace

Playback::Playback(Speaker& speaker, const Past& past, std::function<void()> changed)
    : speaker_(speaker), past_(past), changed_(std::move(changed)) {}

void Playback::play(int rate, Player::Fill fill, Now now) {
    speaker_.play(rate, std::move(fill), [this] {
        now_.reset();
        changed_();
    });
    now.since = std::chrono::steady_clock::now();
    now_ = std::move(now);
    changed_();
}

void Playback::file(const std::string& file, double from_s) {
    play_from(Recordings::open(file), {{"file", file}}, from_s);
}

void Playback::watch(const std::string& watch, const std::string& file, double from_s) {
    play_from(WatchRecorder::open(watch, file), {{"watch", watch}, {"file", file}}, from_s);
}

void Playback::play_from(WavReader open, json what, double from_s) {
    auto wav = std::make_shared<WavReader>(std::move(open));
    Now now{std::move(what), std::clamp(from_s, 0.0, wav->seconds()), wav->seconds(), {}, {}};
    wav->go_to(now.from_s);
    play(wav->rate(), [wav](std::span<float> room) { return wav->read(room); }, std::move(now));
}

void Playback::example(const std::string& name) {
    const bool plain =
        !name.empty() && name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") == name.npos;
    auto found = plain ? WavReader::open(paths::share("guide/examples/" + name + ".wav")) : std::nullopt;
    if (!found) throw Refused("There is no such example.");
    auto wav = std::make_shared<WavReader>(std::move(*found));
    play(wav->rate(), [wav](std::span<float> room) { return wav->read(room); },
         {{{"example", name}}, 0, wav->seconds(), {}, {}});
}

void Playback::message(int n, std::vector<float> voice, int rate) {
    const double seconds = static_cast<double>(voice.size()) / rate;
    play(rate, Player::all_of(std::move(voice)), {{{"message", n}}, 0, seconds, {}, {}});
}

void Playback::past(double back_s) {
    const uint64_t at = past_.ago(back_s);
    const bool live = back_s < live_s || (in_past() && at >= now_->past->end);
    if (live) return stop();
    if (in_past()) {
        now_->past->at = at;
        return changed_();
    }
    const uint64_t now = past_.now();
    if (at == now) throw Refused("Nothing was heard yet.");
    auto moment = std::make_shared<Moment>(at, speaker_.headset() ? UINT64_MAX : now);
    const auto fill = [moment, &past = past_](std::span<float> room) {
        const uint64_t at = moment->at;
        const auto samples = past.between(at, std::min(at + room.size(), moment->end));
        std::transform(samples.begin(), samples.end(), room.begin(),
                       [](int16_t s) { return static_cast<float>(s) / 32768; });
        // Unless it was moved in the meantime.
        uint64_t before = at;
        moment->at.compare_exchange_strong(before, at + samples.size());
        return samples.size();
    };
    play(Past::rate, fill, {{{"past", true}}, 0, 0, {}, moment});
}

void Playback::stop() {
    speaker_.stop();
    if (!std::exchange(now_, std::nullopt)) return;
    changed_();
}

json Playback::now() const {
    if (!now_) return nullptr;
    json out = now_->what;
    if (now_->past) {
        const double behind = static_cast<double>(past_.now() - now_->past->at) / Past::rate;
        out["behind_s"] = tenths(behind);
        out["time"] = tenths(static_cast<double>(std::time(nullptr)) - behind);
    } else {
        const std::chrono::duration<double> since = std::chrono::steady_clock::now() - now_->since;
        out["at_s"] = tenths(std::min(now_->from_s + since.count(), now_->of_s));
        out["of_s"] = tenths(now_->of_s);
    }
    return out;
}
}  // namespace ox
