#include "time_station.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

#include "digital/plain.hpp"
#include "digital/worker.hpp"

namespace ox::digital {
namespace {
constexpr double usual_s = 360, with_code_s = 600;  // WWV's code takes 5 to 10 minutes on a poor day
constexpr double no_sound_s = 15;
constexpr double stands_out_db = 6;
// RWM keys its carrier, a tenth of the time, and its minute is found when 9 dB weaker than WWV's.
constexpr double rwm_is_worth_db = 15;

constexpr const char* nobody = "No time station heard. Try again later, or from another place.";
constexpr const char* far_out = "The clock is more than 30 seconds out. Set it by hand first.";
constexpr const char* no_sound = "No sound comes from the radio.";
constexpr const char* stopped = "Stopped. The clock wasn't changed.";

double seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

double worth(TimeGroup group, double clear_db) {
    return clear_db + (group == TimeGroup::rwm ? rwm_is_worth_db : 0);
}
}  // namespace

// Its reader. The listening is done on a thread.
class TimeStation::Ears : public Reader {
public:
    Ears(TimeStation& to, Loop& loop) : to_(to), worker_(loop) { moved(); }

    void hear(const Sound& piece) override {
        worker_.hear(
            [this, time = piece.time, anew = piece.anew, samples = plain(piece.samples)] {
                if (anew) ear_.emplace(group_, clock_is_set_);
                ear_->hear(time, samples);
                if (ear_->heard().clear_db)
                    worker_.tell([this, dial = dial_, h = ear_->heard()] { to_.heard(dial, h); });
            },
            [this] { moved(); });
    }
    void moved() override {
        const Open* open = to_.digital_.open_now();
        const int64_t dial = open ? open->hz : 0;
        worker_.work([this, dial, group = to_.group_at(dial), set = to_.clock_is_set_] {
            dial_ = dial;
            group_ = group;
            clock_is_set_ = set;
            ear_.emplace(group, set);
        });
    }

private:
    TimeStation& to_;
    // The thread's
    int64_t dial_ = 0;
    TimeGroup group_ = TimeGroup::wwv;
    bool clock_is_set_ = true;
    std::optional<TimeEar> ear_;
    Worker worker_;
};

TimeStation::TimeStation(Digital& digital, std::function<void(const json&)> changed)
    : digital_(digital), changed_(std::move(changed)) {}

TimeStation::~TimeStation() {
    digital_.loop().cancel(ticking_);
}

std::unique_ptr<Reader> TimeStation::reader(const Start& start) {
    return std::make_unique<Ears>(*this, start.loop);
}

TimeGroup TimeStation::group_at(int64_t dial) const {
    for (const Place& p : places_)
        if (p.carrier_hz - below_carrier(p.group) == dial) return p.group;
    return TimeGroup::wwv;
}

void TimeStation::start(const Caller& caller) {
    if (running_) return;
    clock_is_set_ = digital_.clock().is_set();
    places_.clear();
    // RWM can't say which minute it is, and is quiet for a third of each hour.
    if (clock_is_set_ && marks_soon(TimeGroup::rwm, digital_.clock().now()) >= 3)
        for (const int64_t khz : {4996, 9996, 14996}) places_.push_back({TimeGroup::rwm, khz * 1000});
    for (const int64_t khz : {5000, 10000, 15000}) places_.push_back({TimeGroup::wwv, khz * 1000});
    at_ = 0;
    heard_ = {};
    const Place& first = places_.front();
    digital_.open_to_listen("time_station", first.carrier_hz - below_carrier(first.group), caller);
    running_ = choosing_ = true;
    came_ = seconds();
    listened_ = 0;
    most_s_ = clock_is_set_ ? usual_s : with_code_s;
    ticking_ = digital_.loop().every(Millis(500), [this] { tick(); });
    say({{"step", "listening"}});
}

void TimeStation::go_to(size_t place) {
    // On the one it has listened to last, it goes on with what it has.
    if (std::exchange(at_, place) != place) {
        listened_ += heard_.s;
        heard_ = {};
        digital_.tune(places_[place].carrier_hz - below_carrier(places_[place].group));
    }
    came_ = seconds();
    if (running_) say({{"step", "listening"}});
}

void TimeStation::heard(int64_t dial, const TimeHeard& what) {
    if (!running_ || dial != places_[at_].carrier_hz - below_carrier(places_[at_].group)) return;
    came_ = seconds();
    const bool first = heard_.name.empty() && !what.name.empty();
    if (what.s < heard_.s) listened_ += heard_.s;  // the clock was set, so its reader began again
    heard_ = what;
    if (choosing_) {
        places_[at_].clear_db = what.clear_db.value_or(-100);
        return next_place();
    }
    if (what.other_minute) most_s_ = with_code_s;
    if (what.ahead_s) return end({{"step", "done"}, {"ahead_s", *what.ahead_s}});
    if (first) say({{"step", "heard"}});
    // Its code may have said another minute, but too poorly to go by it.
    if (listened_ + what.s > most_s_) fail(what.other_minute || !clock_is_set_ ? far_out : nobody);
}

void TimeStation::next_place() {
    if (at_ + 1 < places_.size()) return go_to(at_ + 1);
    stay();
}

// On the clearest. The marks are found far below what 5 seconds can show, so without one it stays where the
// marks are easiest to find and the path is good by day and by night.
void TimeStation::stay() {
    choosing_ = false;
    size_t best = 0;
    for (size_t i = 0; i < places_.size(); ++i) {
        const Place &a = places_[i], &b = places_[best];
        if (worth(a.group, a.clear_db) > worth(b.group, b.clear_db)) best = i;
    }
    if (places_[best].clear_db < stands_out_db) best = 1;
    go_to(best);
}

void TimeStation::tick() {
    if (seconds() - came_ > no_sound_s) fail(no_sound);
}

void TimeStation::stop() {
    if (!now_.is_object()) return;
    end({{"step", "failed"}, {"words", stopped}});
    changed_(now_ = nullptr);
}

void TimeStation::closed() {
    fail(stopped);
}

void TimeStation::fail(const std::string& words) {
    end({{"step", "failed"}, {"words", words}});
}

// The radio goes back in a moment, and not now: this may be the reader's own call.
void TimeStation::end(const json& last) {
    if (!std::exchange(running_, false)) return;
    digital_.loop().cancel(std::exchange(ticking_, 0));
    digital_.loop().post([this, alive = std::weak_ptr(alive_)] {
        if (!alive.lock() || running_) return;
        const Open* open = digital_.open_now();
        if (open && open->mode->name == "time_station") digital_.close();
    });
    say(last);
}

void TimeStation::say(const json& now) {
    now_ = now;
    const Place& p = places_[at_];
    now_["hz"] = p.carrier_hz;
    now_["name"] = !heard_.name.empty() ? heard_.name : p.group == TimeGroup::rwm ? "RWM" : "WWV";
    changed_(now_);
}
}  // namespace ox::digital
