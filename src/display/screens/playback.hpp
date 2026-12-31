#pragma once
// Playback: hear, see or save what you just missed. A press of the double knob on the main screen opens and
// closes it. Sound keeps the last minute and plays it; what is shown follows what Sound says.
#include <vector>

#include "../display.hpp"

namespace ox {
// The last minute as a line: how far back you are, and where there is nothing to hear.
struct MinuteLook {
    int at = 1000;  // thousandths, from a minute ago to now
    struct Part {
        int from, to;  // thousandths
        bool operator==(const Part&) const = default;
    };
    std::vector<Part> heard;  // from left to right
    bool operator==(const MinuteLook&) const = default;
};
constexpr Box minute_box{278, 390, 516, 30};
void draw_minute(Canvas& canvas, const MinuteLook& look);

class Playback {
public:
    explicit Playback(Display& display);

    bool open() const { return bool(sound_); }
    void press();  // the double knob
    void close();  // something else is opened: live again, but a recording goes on
    void turn(const Turn& turn);
    void follow();            // before every picture
    bool moves() const;       // it needs the next picture too
    double behind_s() const;  // the moment that is heard and shown, 0 is live
    Buttons buttons();
    KnobLook knob() const;
    MinuteLook line() const;

private:
    enum class Sends { now, after_the_last_click };
    void go(double back_s, Sends when);
    void ask_sound();
    double told_s() const;  // as Sound says
    double kept_s() const;
    double since_told_s() const { return double(now_ms() - told_ms_) / 1000; }
    const json& recording() const { return display_.known.sound["recording"]; }
    bool records() const;
    void save_last_minute();
    void start_recording();
    void stop_recording();

    Display& display_;
    // Sound tells of itself only when something changes, and how much it keeps grows all the time. So it's
    // asked again when the menu opens.
    std::unique_ptr<Look> sound_;
    uint32_t told_ms_ = 0;

    std::optional<double> wish_s_;  // where the knob or a button wants to go, until Sound is there
    bool asked_ = false;
    uint32_t wished_ms_ = 0;  // the last click, and then when Sound was asked
    json tuned_;              // what the radio was on
    std::optional<uint32_t> record_asked_ms_, minute_saved_ms_;
};
}  // namespace ox
