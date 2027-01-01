#include "wsjt_reader.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <optional>
#include <set>
#include <utility>

#include "codec.hpp"
#include "common/log.hpp"
#include "stretch.hpp"
#include "turn_cutter.hpp"

namespace ox::digital {
namespace {
using namespace std::chrono_literals;
using Steady = std::chrono::steady_clock;

constexpr size_t behind = 2;         // so many turns to read: it doesn't keep up
constexpr size_t far_behind = 4;     // the next one isn't read
constexpr double half_speed_db = 3;  // at half the speed noise is half as wide, and that is what it measures

struct Label {
    std::string utc, digits;  // "12:00:15" to wsjt-codec, "120015" from it
};

Label label_of(const Turn& turn) {
    const auto s = static_cast<int>(std::fmod(turn.begins, 86400));
    char utc[16], digits[16];
    std::snprintf(utc, sizeof utc, "%02d:%02d:%02d", s / 3600 % 24, s / 60 % 60, s % 60);
    std::snprintf(digits, sizeof digits, "%02d%02d%02d", s / 3600 % 24, s / 60 % 60, s % 60);
    return {utc, digits};
}

// A question mark in the last of 37 places says that it may be wrong.
bool take_off_doubt(std::string& text) {
    const bool sure = !text.ends_with("  ?") && !(text.size() == 37 && text.ends_with(" ?"));
    if (!sure) text.pop_back();
    text.erase(text.find_last_not_of(' ') + 1);
    return sure;
}

class WsjtReader : public Reader {
public:
    WsjtReader(const Start& start, const WsjtMode& mode)
        : loop_(start.loop),
          finds_(start.finds),
          mode_(mode),
          cutter_(mode.turn_s, mode.wanted_s + mode.later_s,
                  {[this](const Turn& t) { begins(t); }, [this](std::span<const float> s) { sound(s); },
                   [this] { ends(); }}),
          codec_(loop_, "wsjt-read", [this] { begun(); }, [this](const json& line) { hears(line); }) {
        // Everything it has to know stays in here, for when it's started again.
        settings_ = {{"t", "configure"},
                     {"mode", mode.name},
                     {"trperiod", mode.turn_s * mode.slower},
                     {"depth", mode.looks.back()},
                     {"busy_events", true},
                     // With true it would give up a look when it's behind. So the turns are cut here.
                     {"live_audio", false},
                     {"wspr_threads", mode.name == "WSPR" ? mode.cores : 0},
                     {"mycall", start.me.call},
                     {"mygrid", start.me.grid},
                     {"nfa", mode.low_hz / mode.slower},
                     {"nfb", mode.high_hz / mode.slower},
                     {"ntol", 1000}};
        mark(start.mark_hz);
        talking_to("");
        watching_ = loop_.every(1s, [this] { watch(); });
    }
    ~WsjtReader() override { loop_.cancel(watching_); }

    void hear(const Sound& piece) override { cutter_.hear(piece); }

    void moved() override {
        cutter_.moved();
        for (Sent& s : sent_) s.elsewhere = true;
        // It remembers who was heard, to look for them again.
        codec_.tell({{"t", "configure"}, {"a7_hold", true}});
    }

    // It looks there first.
    void mark(float hz) override {
        set({{"t", "configure"}, {"rxfreq", std::lround(hz / static_cast<float>(mode_.slower))}});
    }

    void talking_to(const std::string& call) override {
        // 2 of its steps of a contact: look for both callsigns with anything after them.
        set({{"t", "configure"},
             {"his_call", call},
             {"his_grid", ""},
             {"qso_progress_state", call.empty() ? 0 : 2}});
    }

private:
    // A look, or in FT8 the three looks at one turn, that it was given to do.
    struct Sent {
        Turn turn;
        std::string label;
        double from_s = 0;       // where its sound begins in the turn
        bool whole = false;      // its answer will come
        bool silent = false;     // and at once: a long hole in the sound brings many such turns together
        bool elsewhere = false;  // the radio has gone to another frequency since
    };
    struct Look {
        Turn turn;
        Steady::time_point began;
        double sound_s;
        int messages = 0;
    };

    void set(const json& some) {
        settings_.update(some);
        codec_.tell(some);
    }

    void begun() {
        heard_ = Steady::now();
        sent_.clear();
        look_.reset();
        read(false);
        cutter_.moved();
        codec_.tell(settings_);
    }

    // ---- To it

    size_t turns_waiting() const {
        std::set<double> turns;
        for (const Sent& s : sent_)
            if (s.whole && !s.silent) turns.insert(s.turn.begins);
        return turns.size();
    }

    void begins(const Turn& turn) {
        const size_t waiting = turns_waiting();
        hurry_ = waiting >= behind;
        left_out_ = waiting >= far_behind;
        if (left_out_) return log_warning("The radio is too busy, so a turn isn't read");
        turn_ = turn;
        silent_ = true;
        sound_.clear();
        stretch_ = {};
        wanted_ = samples_in(mode_.wanted_s);
        look(hurry_ ? 1 : mode_.looks.front(), 0);
    }

    // One period begins with this for wsjt-codec, and the one before is over, whole or not.
    void look(int how_hard, double from_s) {
        const Label label = label_of(turn_);
        codec_.tell({{"t", "discontinuity"}});
        codec_.tell({{"t", "configure"}, {"utc", label.utc}, {"depth", how_hard}});
        std::erase_if(sent_, [](const Sent& s) { return !s.whole; });
        sent_.push_back({turn_, label.digits, from_s});
    }

    void sound(std::span<const float> samples) {
        if (left_out_) return;
        silent_ = silent_ && std::all_of(samples.begin(), samples.end(), [](float s) { return s == 0; });
        const auto stretched =
            mode_.slower == 1 ? std::vector(samples.begin(), samples.end()) : stretch_.twice(samples);
        if (mode_.looks.size() > 1) sound_.insert(sound_.end(), stretched.begin(), stretched.end());
        const size_t some = std::min(wanted_, stretched.size());
        if (!some) return;
        codec_.sound(std::span(stretched).first(some));
        wanted_ -= some;
        if (wanted_ || sent_.empty()) return;
        sent_.back().whole = true;
        sent_.back().silent = silent_;
        // With one look it's told not to wait for the rest of the turn. The other modes begin by themselves
        // when they have this much.
        if (mode_.looks.size() == 1) codec_.tell({{"t", "flush"}});
    }

    void ends() {
        if (left_out_ || hurry_) return;
        for (size_t i = 1; i < mode_.looks.size(); ++i) {
            look(mode_.looks[i], mode_.later_s);
            codec_.sound(std::span(sound_).subspan(samples_in(mode_.later_s)));
            sent_.back().whole = true;
            sent_.back().silent = silent_;
        }
    }

    size_t samples_in(double s) const { return static_cast<size_t>(std::lround(s * rate)) * mode_.slower; }

    // ---- From it

    void hears(const json& line) {
        heard_ = Steady::now();
        const std::string what = line.value("t", "");
        if (what == "decode") message(line);
        if (what == "busy") busy(line);
        if (what == "decode_finished") finished(line);
        if (what == "error" || what == "pass_skipped") log_warning("wsjt-codec: " + line.dump());
    }

    // Its answers come in the order it was asked, so whatever comes before this one is over.
    Sent* answered(const std::string& label) {
        const auto it =
            std::find_if(sent_.begin(), sent_.end(), [&](const Sent& s) { return s.label == label; });
        if (it == sent_.end()) return nullptr;
        sent_.erase(sent_.begin(), it);
        return &sent_.front();
    }

    void busy(const json& line) {
        end_look();
        read(line.value("busy", false));
        const Sent* s = answered(line.value("period_end", ""));
        if (reading_ && s)
            look_ = {s->turn, heard_, s->from_s + line.value("nzhsym", 0) * mode_.step_s / mode_.slower};
    }

    void message(const json& line) {
        const Sent* s = answered(line.value("time", ""));
        if (!s || s->elsewhere) return;
        Row row;
        row.text = line.value("message", "");
        row.sure = take_off_doubt(row.text);
        if (std::exchange(said_in_, s->turn.begins) != s->turn.begins) said_.clear();
        if (row.text.empty() || !said_.insert(row.text).second) return;
        row.time = s->turn.begins;
        row.snr_db = line.value("snr", 0.0f) + (mode_.slower == 1 ? 0 : half_speed_db);
        row.late_s = static_cast<float>(line.value("dt", 0.0) / mode_.slower + s->from_s);
        row.hz = line.value("audio_freq", line.value("freq", 0.0f)) * static_cast<float>(mode_.slower);
        row.drift_hz = line.value("drift", 0.0f) / 2;  // over WSPR's two minutes
        if (look_) ++look_->messages;
        finds_.row(row);
    }

    void finished(const json& line) {
        end_look();
        if (answered(line.value("period_end", ""))) sent_.pop_front();
    }

    void end_look() {
        if (!look_) return;
        const double took = std::chrono::duration<double>(Steady::now() - look_->began).count();
        const Effort e{look_->turn.begins, look_->sound_s, took, look_->messages, mode_.cores};
        look_.reset();
        finds_.effort(e);
    }

    void read(bool on) {
        if (std::exchange(reading_, on) != on) finds_.reading(on);
    }

    void watch() {
        const bool waits = std::any_of(sent_.begin(), sent_.end(), [](const Sent& s) { return s.whole; });
        const double silent = std::chrono::duration<double>(Steady::now() - heard_).count();
        if (waits && silent > mode_.hangs_s) codec_.again("it hangs");
    }

    Loop& loop_;
    Finds finds_;
    WsjtMode mode_;
    json settings_;
    TurnCutter cutter_;
    Stretch stretch_;
    Turn turn_;                 // that is coming in
    size_t wanted_ = 0;         // samples that the first look still needs
    std::vector<float> sound_;  // of the turn, for the second look
    bool silent_ = true;
    bool hurry_ = false, left_out_ = false;
    std::deque<Sent> sent_;
    std::optional<Look> look_;
    double said_in_ = 0;  // a turn, and what was read in it
    std::set<std::string> said_;
    bool reading_ = false;
    Steady::time_point heard_ = Steady::now();
    Loop::Id watching_ = 0;
    Codec codec_;
};
}  // namespace

std::unique_ptr<Reader> wsjt_reader(const Start& start, const WsjtMode& mode) {
    return std::make_unique<WsjtReader>(start, mode);
}
}  // namespace ox::digital
