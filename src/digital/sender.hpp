#pragma once
// What makes the sound for a message. It never sends anything: it hands over the sound, and OnAir is the
// only one that puts it on the air.
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ox::digital {
// Where a signal sits in the sound that is sent, whatever the mark is: in the middle of what the transmitter
// lets through (180 to 2,900 Hz). Radio moves the dial by the rest.
constexpr float sent_mark_hz = 1325;

struct Message {
    std::string text;     // in the mode's own words: "Q9XYZ Q0ABC -07"
    std::string picture;  // a file, in a mode that sends pictures
};

// What goes out in one turn; without turns, all of it.
struct Wave {
    std::string text;  // what is really in it, read back from the sound's own bits where a mode can do that
    // From -1 to 1, and 1 gives the power that is set. A mode with a mark has it at sent_mark_hz. It begins
    // and ends softly.
    std::vector<float> samples;
};

class Sender {
public:
    virtual ~Sender() = default;

    // Calls one of the two on the loop, once: ready with the sound of the whole message, so its length is
    // known before the radio sends, or no with a sentence for the person. A later call takes the place of
    // one that isn't answered yet. Slow work goes on a thread or into a program of its own, as a reader's
    // does.
    using Ready = std::function<void(std::vector<Wave>)>;
    using No = std::function<void(const std::string&)>;
    virtual void make(const Message& message, Ready ready, No no) = 0;
};
}  // namespace ox::digital
