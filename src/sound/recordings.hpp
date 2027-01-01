#pragma once
// Recordings of what the receiver hears: one file each, in /data/ox62/recordings.
#include <functional>
#include <future>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>

#include "common/sound.hpp"
#include "past.hpp"
#include "wav.hpp"

namespace ox {
using json = nlohmann::json;

// Where the radio is, for the name of the file.
struct Tuned {
    int64_t hz = 0;
    std::string mode;
    std::string station;  // empty when nobody knows
    int offset_s = 0;     // the radio's own time is this much ahead of UTC
};

class Recordings {
public:
    // changed is called when one starts, stops or is deleted. stopped gets a sentence when one had to stop.
    Recordings(Loop& loop, std::function<void()> changed, std::function<void(const std::string&)> stopped);

    // Records from this moment in past() until stop(), or for that many seconds. Answers the file's name.
    std::string start(const Tuned& tuned, uint64_t from, std::optional<double> seconds);
    // One of what was heard from this moment until now.
    std::string save(const Tuned& tuned, uint64_t from);
    void stop();
    // Whether what comes in now is the receiver. If not, there is silence instead.
    void receiver_is_there(bool there) { receiver_ = there; }
    // Somebody else who gets all of it, silence included.
    void on_heard(std::function<void(std::span<const int16_t>)> fn) { also_ = std::move(fn); }
    // What the receiver heard a moment ago.
    Past& past() { return past_; }
    bool running() const { return writer_ != nullptr; }
    const std::string& file() const { return file_; }
    json now() const;  // null, or {file, since}

    json list() const;  // newest first
    void remove(const std::string& file);
    // Your own name for it, and a note. They're kept in the file, so they go along wherever it goes. With an
    // empty name it's called what it was again.
    void change(const std::string& file, const json& name, const json& note);
    // Copies a sound file that the web page brought in, by its name in the Web server's folder. It's in the
    // list as soon as all of it is there.
    void add(const std::string& file, const Tuned& tuned, int64_t time, const json& name, const json& note);
    // The same with one that Watch made.
    void keep(WavReader from, const Tuned& tuned, int64_t time);
    // The file with this name, ready to play.
    static WavReader open(const std::string& file);

private:
    void heard(std::span<const int16_t> samples);
    void stop_because(const std::string& sentence);
    void copy(WavReader from, const std::string& about, const std::string& called);
    void added(const std::string& called, bool whole);

    Loop& loop_;
    std::function<void()> changed_;
    std::function<void(const std::string&)> stopped_;
    std::function<void(std::span<const int16_t>)> also_;
    std::unique_ptr<WavWriter> writer_;
    std::unique_ptr<Listener> listener_;
    Past past_;
    bool receiver_ = true;
    std::string file_;
    int64_t since_ = 0;
    double seconds_ = 0;
    int pieces_ = 0;
    std::future<void> adding_;  // the last member, so it's waited for before the others go
};

// Whether the card has room for more. The rest is for what the radio itself has to keep.
bool card_has_room();
}  // namespace ox
