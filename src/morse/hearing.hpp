#pragma once
// Reads what is sent where the radio is tuned: theirs with the reader, and yours from the tone that the chip
// makes for your key. Only while somebody wants it and the radio is in Morse, as it takes its share of the
// processor.
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "common/settings.hpp"
#include "common/sound.hpp"
#include "own_key.hpp"
#include "pitch.hpp"
#include "read_along_thread.hpp"
#include "transcript.hpp"

namespace ox::morse {
// In the 2,500 Hz that everybody gives strengths of Morse in. The reader has the noise of 19 Hz.
float snr_db(const Reading& r);
const char* quality_of(const Reading& r);  // "none", "weak", "fair" or "clear"
json from_of(const Reading& r);            // who sends, or null

class Hearing {
public:
    struct Told {
        std::function<void()> read;                            // there is something new in now()
        std::function<void()> changed;                         // or in any of the others
        std::function<void(const std::string& letter)> keyed;  // by you, by hand
        std::function<void()> touched;                         // the key is held while the radio keys a text
    };
    Hearing(Service& service, Settings& settings, Told told);
    ~Hearing();
    Hearing(const Hearing&) = delete;
    Hearing& operator=(const Hearing&) = delete;

    void radio_says(const json& state);  // null while Radio is away
    void chat(bool open);                // it wants it too
    // A lesson has the radio, and nobody is read. Only the key is, while it's wanted.
    void lesson(bool on, std::function<void(const std::string& letter)> keyed = {});
    void lesson_wants_key(bool wants) { key_wanted_ = wants; }
    void expect_key(double wpm) { key_.expect(wpm); }

    const Reading& now() const { return reading_; }
    std::optional<int> off_hz() const;  // their tone less yours, while somebody keys
    // What to add to the dial so that their tone is yours, by the middle of their last message. Nothing when
    // too little was heard.
    std::optional<int> to_their_tone() const;
    void sent(const std::string& letters);  // a text of ours, as it goes out
    void sent_all() { text_.ours_ended(); }
    std::vector<Transcript::HeardCall> calls_since(int64_t time) const { return text_.calls_since(time); }
    bool deaf() const { return deaf_; }  // no sound comes from the receiver although it should
    bool can_read() const { return !no_reader_; }
    double key_wpm() const { return key_.wpm(); }
    bool heard_key_wpm() const { return key_.heard_speed(); }
    bool key_down() const { return key_.down(); }
    json look() const;  // `reading`
    json all_text() const { return {{"lines", text_.all()}}; }

private:
    using Steady = std::chrono::steady_clock;
    void ask(bool on, const Caller& caller);
    void wanted();
    void begin();
    void end();
    void hear(std::span<const float> sound);
    void hear_ours(std::span<const float> sound);
    void heard_own(const std::string& letter);
    void news();
    void moved(int64_t from_hz, int64_t to_hz, bool other_mode);
    void who_keys(const json& sending);
    void measure();
    void tick();
    bool own_lately() const;
    void changed();

    Service& service_;
    Settings& settings_;
    Loop& loop_;
    Told told_;
    std::function<void(const std::string&)> lesson_keyed_;

    json radio_;
    std::map<std::string, Bus::Watch> askers_;
    bool chat_ = false, lesson_ = false, key_wanted_ = false, no_reader_ = false;
    bool on_ = false;

    std::unique_ptr<ReadAlongThread> along_;
    std::unique_ptr<Listener> listener_;
    Pitch pitch_;
    OwnKey key_;
    OwnKey over_ours_{[](const std::string&) {}};  // the tone while the radio keys a text
    Transcript text_;
    Reading reading_;
    uint64_t lines_ = 0, lines_before_ = 0;  // each reader counts its own from the beginning
    bool sending_ = false, was_live_ = false;
    std::optional<Steady::time_point> by_hand_;  // until when the key counts
    Steady::time_point own_time_{}, theirs_time_{}, heard_{}, moved_{}, measured_{};
    int own_wpm_ = 0;
    std::vector<float> theirs_hz_;  // their tone in their last message, as often as it was measured
    bool deaf_ = false;
    Loop::Id ticking_ = 0;
    json told_look_;
    std::shared_ptr<void> alive_ = std::make_shared<char>();
};
}  // namespace ox::morse
