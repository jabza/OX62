#include "night.hpp"

#include <algorithm>
#include <numeric>
#include <utility>

namespace ox::scanner {
namespace {
constexpr Ms look_ms = 1000;
constexpr Ms quiet_ms = 5000;  // and then it's over
constexpr Ms a_minute = 60'000;
constexpr Ms longest_ms = 600'000;  // of a recording
constexpr double before_s = 5;
constexpr size_t together = 3;         // so many readings, so that one crackle isn't a station
constexpr size_t enough_pictures = 5;  // one alone is a decibel or two off
constexpr double stays_db = 3;         // as in the engine
constexpr double unsure_db = 6;        // the picture and the meter don't agree better than this
constexpr int first_looks = 3;

void keep(std::vector<double>& last, double one, size_t most) {
    last.push_back(one);
    if (last.size() > most) last.erase(last.begin());
}
double middle(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}
}  // namespace

Night::Night(WatchStore& store, WatchHands& hands, std::vector<std::string> groups, Moment now)
    : store_(store), hands_(hands), rows_(groups.size()), told_(now.ms) {
    quiet_.start(groups);
    over_picture_.start(std::move(groups));
    turn(0, now);
}

// ---- Taking turns

void Night::turn(size_t row, Moment now) {
    at_ = row;
    tuned_ = now.ms;
    sum_ = 0;
    readings_ = 0;
    last_.clear();
    from_picture_.reset();
    pictures_.clear();
    staying_ = idle_ = false;
    hands_.tune(store_.running()->rows[at_]);
}

// The next one that's due. When none is, it waits where it is.
void Night::next(Moment now) {
    for (size_t k = 1; k <= rows_.size(); ++k) {
        const size_t i = (at_ + k) % rows_.size();
        if (rows_[i].due > now.ms) continue;
        if (i != at_ || idle_) return turn(i, now);
        // The same one again: nothing to tune, and it's heard on.
        tuned_ = now.ms;
        sum_ = 0;
        readings_ = 0;
        return;
    }
    idle_ = true;
}

// With the noise beside the frequency in sight it's known what quiet is even while somebody talks there, and
// also when a lamp comes on next door. What the meter says over that is learned; before that, and for
// somebody who never stops, it's taken as no more than unsure_db.
std::optional<double> Night::level() const {
    std::optional<double> least = quiet_.at(at_);
    if (from_picture_)
        least = *from_picture_ + std::min(over_picture_.at(at_).value_or(unsure_db), unsure_db);
    return least ? std::optional(*least + Engine::over_quiet_db) : std::nullopt;
}

bool Night::hears() const {
    const auto least = level();
    if (!least || last_.size() < together) return false;
    if (*std::min_element(last_.begin(), last_.end()) < *least - stays_db) return false;
    return std::accumulate(last_.begin(), last_.end(), 0.) / together >= *least;
}

// The middle one of the last three, so that a crackle now and then doesn't keep somebody on air who has gone.
bool Night::still_hears() const {
    const auto least = level();
    return least && middle(last_) >= *least - stays_db;
}

void Night::reading(Moment now, double dbm, std::optional<double> quiet_dbm) {
    if (paused_ || idle_) return;
    if (quiet_dbm) {
        keep(pictures_, *quiet_dbm, enough_pictures);
        from_picture_ = middle(pictures_);
    }
    Row& r = here();
    keep(last_, dbm, together);
    if (staying_) {
        if (still_hears()) still_on(now, dbm);
        return;
    }
    sum_ += dbm;
    ++readings_;
    if (!hears()) return;
    if (!r.mark) return begins(now);
    // It was on air a minute ago and still is.
    still_on(now, dbm);
    leave(now);
}

void Night::tick(Moment now) {
    if (paused_) return;
    if (now.ms - told_ >= 5 * a_minute) {
        told_ = now.ms;
        store_.still_here(now.utc);
    }
    look_at_recording(now);
    if (idle_) return next(now);
    const Row& r = here();
    if (staying_ || (r.mark && r.lasts)) {
        if (now.ms - std::max(r.last_on, tuned_) >= quiet_ms) return ends(now);
        if (staying_ && !alone() && now.ms - r.began >= stays_) return leave(now);
        if (staying_ && now.ms - written_ >= a_minute) write(now);
    } else if (now.ms - tuned_ >= look_ms) {
        look_is_over(now);
    }
}

// A second, and nobody was there.
void Night::look_is_over(Moment now) {
    Row& r = here();
    if (readings_) {
        const double dbm = sum_ / readings_;
        quiet_.learn(at_, dbm);
        if (from_picture_) over_picture_.learn(at_, dbm - *from_picture_);
        r.looks = first_looks;  // whoever comes now wasn't there from the start
    }
    next(now);
}

// ---- Somebody is on air

void Night::begins(Moment now) {
    Row& r = here();
    staying_ = true;
    r.began = r.last_on = written_ = now.ms;
    WatchMark m;
    m.n = ++number_;
    m.row = at_;
    m.from = now.utc;
    m.peak_dbm = *std::max_element(last_.begin(), last_.end());
    r.mark = m;
    if (r.always) return leave(now);  // he has been recorded once
    // At the first look nobody knows yet whether he'll ever stop.
    stays_ = r.looks == 0 && !alone() ? a_minute : longest_ms;
    may_record(now);
    write(now);
}

void Night::still_on(Moment now, double dbm) {
    Row& r = here();
    r.last_on = now.ms;
    r.mark->peak_dbm = std::max(r.mark->peak_dbm, dbm);
}

void Night::write(Moment now) {
    const Row& r = here();
    written_ = now.ms;
    WatchMark m = *r.mark;
    m.seconds = static_cast<double>(r.last_on - r.began) / 1000;
    store_.write(m);
}

void Night::ends(Moment now) {
    Row& r = here();
    stop_recording();
    write(now);
    r.mark.reset();
    r.lasts = false;
    r.looks = first_looks;
    r.due = r.always ? now.ms + a_minute : 0;
    staying_ = false;
    tuned_ = now.ms;
    next(now);
}

// On to the others, and back in a minute to see whether he's still there.
void Night::leave(Moment now) {
    Row& r = here();
    stop_recording();
    write(now);
    r.lasts = true;
    r.due = now.ms + a_minute;
    if (r.looks < first_looks && ++r.looks == first_looks) r.always = true;
    staying_ = false;
    next(now);
}

// ---- Recording

void Night::may_record(Moment now) {
    Row& r = here();
    if (store_.full() || !store_.room_to_record()) return;
    r.mark->file = std::to_string(r.mark->n) + ".wav";
    recording_ = true;
    room_checked_ = now.ms;
    hands_.record(r.mark->file, static_cast<double>(stays_) / 1000, alone() ? before_s : 0);
}

void Night::stop_recording() {
    if (std::exchange(recording_, false)) hands_.record_stop();
}

void Night::not_recorded(Moment now) {
    if (!std::exchange(recording_, false) || !here().mark) return;
    here().mark->file.clear();
    write(now);
}

void Night::look_at_recording(Moment now) {
    if (!recording_) return;
    if (now.ms - here().began >= stays_) {
        stop_recording();
        write(now);
    } else if (now.ms - room_checked_ >= 10'000) {
        room_checked_ = now.ms;
        if (!store_.room_to_record()) stop_recording();
    }
}

// ---- The radio comes and goes

void Night::pause(Moment now) {
    if (std::exchange(paused_, true)) return;
    stop_recording();
    if (!staying_) return;
    write(now);
    here().mark.reset();
    staying_ = false;
}

void Night::go_on(Moment now) {
    if (!std::exchange(paused_, false)) return;
    turn(at_, now);
}

void Night::stop(Moment now) {
    pause(now);
    // Those that it only looks at once a minute are on the card already, as of the last look.
}
}  // namespace ox::scanner
