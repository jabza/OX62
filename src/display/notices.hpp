#pragma once
// What the radio tells by itself: a part that has stopped, a bad antenna, what the tuner found, an empty
// battery. All of it follows from what the services say, so there is nothing here to call.
#include <optional>
#include <string>
#include <vector>

#include "services.hpp"

namespace ox {
class Display;

class Notices {
public:
    explicit Notices(Display& display);
    ~Notices();
    Notices(const Notices&) = delete;
    Notices& operator=(const Notices&) = delete;
    void look();                                     // something may be new: before the next picture
    void tick();                                     // now and then, for what goes by time
    void touched_the_web() { touched_web_ = true; }  // somebody at the radio has just stopped the web page

    void step_asked();  // with FST: the one that comes next is said

    // The Morse key has sent for 10 seconds without a pause: it's stuck, or its plug is the wrong one.
    bool key_stuck() const { return key_stuck_; }

    void ask_about_wr12();  // what Radio wants to know about it. It asks by itself, and its row asks again

    // It stopped three times in five minutes, so it stays off until the radio starts again.
    bool not_working(const std::string& service) const;
    // It's on D-Bus. A screen that needs one that isn't says so: see Screen::Kind.
    bool running(const std::string& service) const;

private:
    struct Part {
        const char *service, *name;  // what a person calls it
        Bus::Watch watch;
        bool there = false, seen = false, given_up = false;
        std::vector<uint32_t> stops;  // when, in the last five minutes
    };
    void came_or_went(Part& part, bool there);
    void look_at_key();
    void look_at_antenna();
    void look_at_warning();
    void look_at_headphones();
    void look_at_step();
    void look_at_borrowing();
    void look_at_the_web();
    void look_at_battery();
    void look_at_chip();
    void look_at_wr12();
    const Part* part(const std::string& service) const;

    Display& display_;
    Look tuner_, stopped_, versions_;
    std::vector<Part> parts_;
    bool lowered_ = false, tuning_ = false, mcp_ = false, web_ = false, touched_web_ = false;
    std::optional<int64_t> cut_off_;  // the last transmission that had to end early
    std::optional<uint32_t> battery_told_;
    std::string warned_of_;  // what the radio has warned of last, and when that was said
    uint32_t warned_ = 0;
    int seconds_left_ = -1;
    int step_ = 0;
    std::optional<uint32_t> step_asked_;
    bool silent_ = false, firmware_told_ = false, tone_told_ = false;
    bool key_stuck_ = false;
    uint32_t key_down_since_ = 0, key_last_down_ = 0;
    std::string wr12_asked_;  // the last question about it. It comes once, and stays in Settings
    bool wr12_card_ = false;  // that question is on the screen
    std::optional<int> wr12_news_;
};

// What is said about a part, by the name of its service: "Station names" for "Stations".
std::string part_name(const std::string& service);
std::string keeps_stopping(const std::string& service);
}  // namespace ox
