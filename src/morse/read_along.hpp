#pragma once
// Reads along where the radio is tuned, and says what the box on the main screen shows. Nothing shows until
// somebody really keys: Finder looks for that all the time, which costs little; the reader, which costs a
// lot, only starts when it found somebody, with the last seconds of sound so nothing is lost; and prove()
// has to agree.
//
// It has no thread, and what happens depends only on the sound it's given. ReadAlongThread runs it.
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "callsigns.hpp"
#include "finder.hpp"
#include "guard.hpp"
#include "reader.hpp"

namespace ox::morse {
// What was sent without a pause of 4 seconds. Its beginning never changes, so the screen can break it from
// there.
struct Line {
    uint64_t number = 0;  // never used again, also when the dial has moved
    int64_t time = 0;     // when it began, UTC in seconds
    std::string text;
    size_t sure = 0;            // so many characters won't change any more
    std::vector<float> likely;  // of each character, as in Letter
    std::vector<Call> calls;    // only in what is sure
};

struct Reading {
    bool live = false;  // somebody is being read: show the box
    std::vector<Line> lines;
    bool ended = true;           // nobody sends just now, so the last line is whole
    std::optional<Sender> from;  // who is sending, once the words say it
    int wpm = 0;                 // 0 while it isn't known
    float hz = 0;                // their tone
    float over_db = 0;           // over the noise in 19 Hz; under 13 more and more letters are wrong
};

class ReadAlong {
public:
    explicit ReadAlong(std::unique_ptr<Reader> reader) : reader_(std::move(reader)) {}

    void tone(float hz) { finder_.tone(hz); }  // the tone set on KEY
    void moved();                              // the dial did: what was heard belongs to another frequency
    void sending(bool on);  // while the radio does, nobody else is heard and nothing is read
    void hear(std::span<const float> sound);  // quick

    // Whether there is something to do that takes its time, and doing it.
    bool due() const;
    void work();

    const Reading& reading() const { return reading_; }
    // Somebody keys here, whether it can be read or not. It costs next to nothing to ask.
    Keyed keyed() const { return sending_ ? Keyed{} : finder_.who(); }
    const Proof& proof() const { return proof_; }  // the last one, to see why something showed

private:
    double now_s() const { return static_cast<double>(heard_) / rate; }
    std::vector<float> kept(double from_s) const;
    void start();
    void read(bool last);
    struct Pen {
        double at_s = 0;     // the last letter's moment
        bool space = false;  // comes before the next one
    };
    void add(std::vector<Line>& lines, Pen& pen, const Letter& l) const;
    void show();
    void hide();

    static constexpr int keeps_s = 9;
    std::unique_ptr<Reader> reader_;
    Finder finder_;
    std::vector<float> past_ = std::vector<float>(size_t{keeps_s} * rate);
    uint64_t heard_ = 0;  // samples, all moments below are seconds of them
    double fresh_s_ = 0;  // what came before belongs to another frequency, or was read already
    double skip_until_s_ = 0;

    bool sending_ = false;
    bool reading_now_ = false, proved_ = false;
    double began_s_ = 0, read_s_ = 0;  // the reader's zero, and the last time it read
    std::vector<Letter> letters_;      // of this time it runs, as it looks now
    size_t sure_ = 0;                  // so many of them are
    std::vector<Letter> before_;       // as it looked one reading earlier
    Proof proof_;
    double proof_s_ = 0;  // when it last agreed
    bool known_ = false;  // somebody was read shortly before the reader started

    uint64_t next_line_ = 1;
    std::vector<Line> lines_;  // what is sure
    size_t shown_ = 0;         // so many of letters_ are in lines_
    Pen pen_;                  // behind those
    double last_letter_s_ = 0;
    Reading reading_;
};
}  // namespace ox::morse
