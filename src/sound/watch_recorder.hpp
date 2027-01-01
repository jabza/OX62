#pragma once
// What Watch records: files in the folder that Scanner made for it in /data/ox62/watch. It runs beside a
// recording of your own, and isn't in the list of those.
#include <memory>
#include <span>
#include <string>

#include "past.hpp"
#include "wav.hpp"

namespace ox {
class WatchRecorder {
public:
    explicit WatchRecorder(const Past& past);

    // For that many seconds, or until stop(). It begins with what was heard in the before_s until now.
    // Instead of one that still runs.
    void start(const std::string& watch, const std::string& file, double seconds, double before_s);
    void stop() { writer_.reset(); }
    bool running() const { return writer_ != nullptr; }
    void heard(std::span<const int16_t> samples);  // from the receiver, or silence while there is none

    // One of them, ready to play.
    static WavReader open(const std::string& watch, const std::string& file);

private:
    const Past& past_;
    std::unique_ptr<WavWriter> writer_;
    double seconds_ = 0;
};
}  // namespace ox
