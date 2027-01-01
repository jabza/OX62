#pragma once
// The lessons with their sound: plays what Lesson wants on the speaker, and gives it what the key says.
// Nothing here can send. The radio is borrowed without the power to, and no note is played before Radio says
// that the chip has that; when Radio is gone, the lesson stops.
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "borrow.hpp"
#include "common/settings.hpp"
#include "common/sound.hpp"
#include "hearing.hpp"
#include "kept.hpp"
#include "lesson.hpp"
#include "news.hpp"

namespace ox::morse {
class Practice {
public:
    Practice(Service& service, Settings& settings, Hearing& hearing, Borrow& borrow, Kept& kept, News& news,
             std::function<void(const std::string& why)> lost);
    ~Practice();
    Practice(const Practice&) = delete;
    Practice& operator=(const Practice&) = delete;

    void known();  // Kept is ready
    void open();
    void close(bool alone = false);  // alone: nobody closed it
    void radio_says(const json& state);

private:
    using Steady = std::chrono::steady_clock;
    void offer();
    void must_be_open() const;
    void tick();
    void play(const Lesson::Play& what);
    void played();
    void silence();
    void key_speed();
    void expect_key();
    bool safe() const;  // Radio says that nothing can be sent
    std::optional<std::string> notice() const;
    void after();
    json look() const;

    Service& service_;
    Settings& settings_;
    Loop& loop_;
    Hearing& hearing_;
    Borrow& borrow_;
    Kept& kept_;
    News& news_;
    std::function<void(const std::string&)> lost_;
    Client radio_;

    Lesson lesson_;
    json state_;
    bool open_ = false, known_ = false, same_speed_ = true, keyed_ = false;
    Steady::time_point opened_{};
    int speed_ = 0;     // the key's, as Radio was asked for it. 0: its own
    int taken_ = 0;     // and as Radio has it
    int expected_ = 0;  // what is read as

    std::unique_ptr<Player> player_;
    std::optional<Steady::time_point> ended_;  // the notes
    std::optional<Steady::time_point> free_;   // and Sound has given the speaker back
    Steady::time_point must_end_{};
    bool no_sound_ = false;
    Loop::Id ticking_ = 0;
    json told_, told_scores_;
};
}  // namespace ox::morse
