#pragma once
// Plays something to the person: a recording, a message, or the last minute again.
#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "past.hpp"
#include "speaker.hpp"
#include "wav.hpp"

namespace ox {
class Playback {
public:
    // changed is called when it begins, moves or ends.
    Playback(Speaker& speaker, const Past& past, std::function<void()> changed);

    void file(const std::string& file, double from_s);
    // One that Watch made.
    void watch(const std::string& watch, const std::string& file, double from_s);
    // One of the Field guide's, such as "rtty". They come with the system.
    void example(const std::string& name);
    void message(int n, std::vector<float> voice, int rate);
    // What was heard this long ago, and on from there. Again to move. At the end it's live again.
    void past(double back_s);
    // The moment that is heard now. Only while past() plays.
    uint64_t moment() const { return now_->past->at; }
    bool in_past() const { return now_ && now_->past; }

    void stop();
    bool running() const { return now_.has_value(); }
    json now() const;  // null, or {file, example or message, at_s, of_s}, with watch for one of those, or
                       // {past, behind_s, time}

private:
    struct Moment {
        std::atomic<uint64_t> at;
        // On the speaker the receiver is gone meanwhile, so there is nothing after this. With a headset it
        // never ends.
        uint64_t end;
    };
    struct Now {
        json what;
        double from_s = 0, of_s = 0;
        std::chrono::steady_clock::time_point since;
        std::shared_ptr<Moment> past;
    };
    void play(int rate, Player::Fill fill, Now now);
    void play_from(WavReader wav, json what, double from_s);

    Speaker& speaker_;
    const Past& past_;
    std::function<void()> changed_;
    std::optional<Now> now_;
};
}  // namespace ox
