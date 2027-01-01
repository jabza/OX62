#include "js8_reader.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <variant>
#include <vector>

#include "common/log.hpp"
#include "digital/worker.hpp"
#include "js8_speeds.hpp"
#include "js8_text.hpp"
#include "js8core/decoder.hpp"
#include "turn_cutter.hpp"

namespace ox::digital {
namespace {
using Steady = std::chrono::steady_clock;
using js8core::events::Decoded;

constexpr double may_be_late_s = 0.5;  // a message, and it's still read
constexpr float unsure = 0.17f;        // JS8Call puts what is worse than this in brackets
constexpr size_t behind = 2;           // turns that wait: the next one gets a lighter look
constexpr size_t too_many = 3;         // the next one isn't read
constexpr float same_place_hz = 10;

// One turn at one speed.
js8core::DecodeState question(const Js8Speed& speed, const std::vector<int16_t>& sound, float mark_hz) {
    js8core::DecodeState q;
    q.samples.assign(js8core::kJs8NtMax * js8core::kJs8RxSampleRate, 0);
    std::copy(sound.begin(), sound.end(), q.samples.begin());
    q.params.newdat = true;
    q.params.nfqso = static_cast<int>(std::lround(mark_hz));
    q.params.nfa = 200;
    q.params.nfb = 3000;
    q.params.kin = static_cast<int>(q.samples.size());
    q.params.nsubmodes = speed.bit;
    const int length = speed.turn_s * rate;
    q.params.kszA = q.params.kszB = q.params.kszC = q.params.kszE = length;
    return q;
}

class Js8Reader : public Reader {
public:
    explicit Js8Reader(const Start& start) : finds_(start.finds), mark_hz_(start.mark_hz) {
        for (const Js8Speed& s : js8_speeds)
            hearing_.push_back(std::make_unique<Hearing>(*this, s, start.loop));
    }

    ~Js8Reader() override { closing_ = true; }  // all four threads at once

    void hear(const Sound& piece) override {
        for (const auto& h : hearing_) h->cutter.hear(piece);
    }
    void moved() override {
        ++place_;
        for (const auto& h : hearing_) h->cutter.moved();
    }
    void mark(float hz) override { mark_hz_ = hz; }

private:
    // Each speed has a thread of its own. They need about one and a half of the radio's four cores together
    // when the band is full, and nothing at all in between.
    struct Hearing {
        Hearing(Js8Reader& r, const Js8Speed& s, Loop& loop)
            : speed(s),
              cutter(s.turn_s, s.starts_s + s.length_s() + may_be_late_s,
                     {[this](const Turn& t) { turn = t, sound.clear(); },
                      [this](std::span<const float> more) {
                          for (const float v : more)
                              sound.push_back(
                                  static_cast<int16_t>(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767)));
                      },
                      [this, &r] { r.look(*this); }}),
              worker(loop) {}
        const Js8Speed& speed;
        Turn turn;
        std::vector<int16_t> sound;
        TurnCutter cutter;
        Worker worker;
    };

    void look(Hearing& h) {
        if (h.worker.waiting() >= too_many)
            return log_warning("The radio is too busy, so a turn of JS8 isn't read");
        const bool hurry = h.worker.waiting() >= behind;
        if (!working_++) finds_.reading(true);
        h.worker.work(
            [this, &h, hurry, turn = h.turn, place = place_, q = question(h.speed, h.sound, mark_hz_)] {
                const auto began = Steady::now();
                js8core::DecodeControl control;
                control.cancel_requested = [this] { return closing_.load(); };
                control.optional_allowed = [hurry] { return !hurry; };
                int messages = 0;
                const auto got = [&](const js8core::events::Variant& what) {
                    const auto* d = std::get_if<Decoded>(&what);
                    if (!d) return;
                    ++messages;
                    h.worker.tell([this, &h, turn, place, d = *d] { read(h.speed, turn, place, d); });
                };
                js8core::decode_with_control(q, got, control);
                const double took = std::chrono::duration<double>(Steady::now() - began).count();
                const double sound_s = h.speed.starts_s + h.speed.length_s() + may_be_late_s;
                h.worker.tell([this, e = Effort{turn.begins, sound_s, took, messages, 1}] {
                    finds_.effort(e);
                    if (!--working_) finds_.reading(false);
                });
            });
    }

    void read(const Js8Speed& speed, const Turn& turn, int place, const Decoded& d) {
        if (place != place_ || again(speed, turn, d)) return;
        Row row;
        row.text = js8_text(d.data, d.type);
        if (row.text.empty()) return;
        row.time = turn.begins;
        row.snr_db = static_cast<float>(d.snr);
        row.reads_low_db = speed.reads_low_db;
        row.late_s = d.xdt;
        row.hz = d.frequency;
        row.speed = speed.name;
        row.first = d.type & js8_first;
        row.last = d.type & js8_last;
        row.sure = d.quality >= unsure;
        finds_.row(row);
    }

    // The same frame may be found twice in a turn.
    bool again(const Js8Speed& speed, const Turn& turn, const Decoded& d) {
        std::erase_if(read_, [&](const Seen& s) { return turn.begins - s.time > 60; });
        for (const Seen& s : read_)
            if (s.speed == &speed && s.time == turn.begins && s.frame == d.data &&
                std::abs(s.hz - d.frequency) < same_place_hz)
                return true;
        read_.push_back({&speed, turn.begins, d.frequency, d.data});
        return false;
    }

    struct Seen {
        const Js8Speed* speed;
        double time;
        float hz;
        std::string frame;
    };

    Finds finds_;
    float mark_hz_;
    int place_ = 0;  // counts the frequencies the radio was on
    int working_ = 0;
    std::vector<Seen> read_;
    std::atomic<bool> closing_ = false;
    std::vector<std::unique_ptr<Hearing>> hearing_;  // the last, so that its threads end first
};
}  // namespace

std::unique_ptr<Reader> js8_reader(const Start& start) {
    return std::make_unique<Js8Reader>(start);
}
}  // namespace ox::digital
