#pragma once
// What makes messages, text or pictures out of sound. Each mode has one, and one runs at a time.
//
// Everything here is called on the service's loop, and nothing may keep that waiting: hear() only takes the
// piece, and the work is done on a thread of the reader's own (worker.hpp) or in a program of its own
// (child.hpp).
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace ox::digital {
constexpr int rate = 12'000;  // samples a second, of all sound here: what is heard and what is sent

// A piece of what the receiver hears, about 20 ms long. What was lost on the way is in it as silence.
struct Sound {
    double time = 0;    // of its first sample: UTC, in seconds
    bool anew = false;  // it doesn't join on to the piece before: the first one, or the clock was set
    std::span<const float> samples;
};

// A message in a mode with turns, as it was read. A mode fills in what it knows.
struct Row {
    double time = 0;                 // when its turn began, UTC
    std::string text;                // "CQ Q0ABC IO91", and from WSPR "Q0ABC IO91 37"
    float snr_db = 0;                // in 2500 Hz. This is what is sent as a report
    float reads_low_db = 0;          // from JS8, where everybody's reports are too low: add it to show it here
    float late_s = 0;                // against the turn's own beginning
    float hz = 0;                    // its mark in the sound
    float drift_hz = 0;              // a minute, from WSPR
    std::string speed;               // from JS8: one of its kinds
    bool first = true, last = true;  // from JS8, whose messages come in parts
    bool sure = true;                // false: the decoder itself says that it may be wrong
};

// Running text, as it comes.
struct Words {
    double time = 0;  // when they were heard, UTC
    std::string text;
    // The callsigns that end with these words and count: after "de" or read twice, and read for certain.
    // text/ finds them and tells the Logbook's Heard, so nobody has to look for them again.
    std::vector<std::string> calls;
};

// A picture that is coming in, or that has come. The file grows while it does.
struct Picture {
    std::string file;  // its name in Digital's folder of pictures
    double time = 0;   // when it began, UTC
    std::string kind;  // "Scottie 1", "Weather chart"
    int percent = 0;
    double left_s = 0;
    bool ended = false, complete = false;
};

// How much work one look at a turn was. It goes into the log, a fault report and what MCP can ask.
struct Effort {
    double turn_time = 0;
    double sound_s = 0;  // how much of the turn it had
    double took_s = 0;
    int messages = 0;
    int cores = 1;
};

// Where a reader puts what it finds. To be called on the loop.
struct Finds {
    std::function<void(const Row&)> row;
    std::function<void(const Words&)> words;
    std::function<void(const Picture&)> picture;
    std::function<void(bool)> reading;  // it begins to work on what it heard, and has done with it
    std::function<void(const Effort&)> effort;
};

class Reader {
public:
    // Ends the work at once, without waiting for it longer than 0.2 s. Nothing is found after this.
    virtual ~Reader() = default;

    // One piece after the other. Quick: it's called fifty times a second.
    virtual void hear(const Sound& piece) = 0;
    // The radio is on another frequency from here on, so what came before belongs to somebody else.
    virtual void moved() {}
    virtual void mark(float) {}
    // Who the person is in contact with, or "": their next message is worth a harder look.
    virtual void talking_to(const std::string&) {}
};
}  // namespace ox::digital
