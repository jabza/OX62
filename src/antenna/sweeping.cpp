#include "sweeping.hpp"

#include <cmath>
#include <cstdio>
#include <utility>

#include "common/clock.hpp"

namespace ox::antenna {
namespace {
constexpr double usual_s = 1.2;  // for a reading, until it's known
// About half a second. The first packets of a transmission can show a short pulse that is no harm.
constexpr int too_strong_for = 4;
// With Repeat left on and no antenna connected it would go on for hours. Somebody who trims one has three
// minutes to get it near the band.
constexpr int without_a_match = 3;

std::string megahertz(int64_t hz) {
    char text[32];
    std::snprintf(text, sizeof text, "%.3f MHz", static_cast<double>(hz) / 1e6);
    return text;
}
}  // namespace

Sweeping::Sweeping(Bus& bus, const Pace& pace, std::function<void()> changed,
                   std::function<void(const std::vector<Swept>&)> swept)
    : loop_(bus.loop()),
      pace_(pace),
      changed_(std::move(changed)),
      swept_(std::move(swept)),
      radio_(bus, "Radio"),
      carrier_(
          bus, pace.pause, [this] { arrived(); },
          [this](const std::string& why) {
              // Radio can end it just before we do.
              const bool silent = reading_ && Clock::now() - heard_ > pace_.limit / 2;
              if (chip_answers_ && !silent) return stop({"other", why});
              stop({"no_readings", "Stopped: the radio chip isn't answering."});
          },
          [this] { changed_(); }) {
    radio_.follow("meter", [this](const json& m) { meter(m); });
}

Sweeping::~Sweeping() {
    loop_.cancel(tick_);
}

void Sweeping::radio_says(const json& state) {
    carrier_.radio_says(state);
}

void Sweeping::start(Plan plan, const Carrier::For& whom) {
    plan_ = std::move(plan);
    watts_ = whom.watts;
    ended_ = {};
    goes_on_ = true;
    no_match_ = 0;
    from_the_first();
    tick_ = loop_.every(pace_.limit / 10, [this] { look_at_the_time(); });
    carrier_.begin(whom, hz());
    changed_();
}

void Sweeping::from_the_first() {
    at_ = point_ = 0;
    began_.reset();
    too_strong_ = 0;
    now_.clear();
    now_.push_back({stretch(), {0, watts_, stretch().whole, !plan_.all_bands, {}}});
}

void Sweeping::stop(const Ended& how) {
    if (!goes_on_) return;
    goes_on_ = false;
    ended_ = how;
    reading_.reset();
    now_.clear();
    loop_.cancel(std::exchange(tick_, 0));
    carrier_.leave();
    changed_();
}

// ---- One reading after the other

void Sweeping::arrived() {
    heard_ = Clock::now();
    if (!began_) began_ = heard_;
    reading_.emplace(pace_, heard_);
}

void Sweeping::meter(const json& m) {
    if (!reading_ || !m.is_object()) return;
    heard_ = Clock::now();
    const auto number = [&m](const char* name) {
        const auto it = m.find(name);
        return it != m.end() && it->is_number() ? it->get<double>() : 0.0;
    };
    const double watts = number("watts"), swr = number("swr");
    // Radio's antenna protection leaves one watt alone, as it can't hurt. If the chip sends more than it was
    // told, it can.
    const bool harms = watts > 2 * watts_ + 0.2 && swr >= no_match_from;
    too_strong_ = harms ? too_strong_ + 1 : 0;
    if (too_strong_ >= too_strong_for)
        return stop({"other", "The antenna doesn't match, so the radio stopped. Is it connected?"});
    if (reading_->meter(heard_, watts, swr)) next(reading_->swr());
}

void Sweeping::look_at_the_time() {
    if (reading_ && Clock::now() - heard_ > pace_.limit)
        stop({"no_readings", "Stopped: the radio chip isn't answering."});
}

void Sweeping::next(std::optional<double> swr) {
    reading_.reset();
    if (!swr && !plan_.all_bands)
        return stop({"no_power", "Stopped: no signal went out at " + megahertz(hz()) + ".", hz()});
    now_.back().sweep.readings.push_back({hz(), swr});
    // Elsewhere other filters can come in anywhere, so there the signal stops between two readings.
    const bool same_band = point_ + 1 < plan_.points[at_].size();
    const bool without_a_break = same_band && stretch().band != elsewhere;
    if (same_band) {
        ++point_;
    } else if (at_ + 1 < plan_.stretches.size()) {
        ++at_;
        point_ = 0;
        now_.push_back({stretch(), {0, watts_, stretch().whole, !plan_.all_bands, {}}});
    } else {
        return whole();
    }
    carrier_.go(hz(), without_a_break);
    changed_();
}

void Sweeping::whole() {
    for (Swept& s : now_) s.sweep.swept = static_cast<double>(utc_us() / 1'000'000);
    swept_(now_);
    if (!plan_.repeat || plan_.all_bands) return stop({});
    no_match_ = judge(now_.back().sweep).advice == "no_match" ? no_match_ + 1 : 0;
    if (no_match_ >= without_a_match)
        return stop(
            {"other", "Stopped: no match anywhere in three sweeps. Check the antenna and the cable."});
    from_the_first();
    carrier_.go(hz(), false);
    changed_();
}

int Sweeping::left_s() const {
    size_t left = 0;
    for (size_t i = at_; i < plan_.points.size(); ++i) left += plan_.points[i].size();
    left -= point_;
    const size_t done = [this] {
        size_t n = 0;
        for (const Swept& s : now_) n += s.sweep.readings.size();
        return n;
    }();
    const double passed = began_ ? std::chrono::duration<double>(Clock::now() - *began_).count() : 0;
    const double each = done ? passed / static_cast<double>(done) : usual_s;
    return static_cast<int>(std::ceil(each * static_cast<double>(left)));
}
}  // namespace ox::antenna
