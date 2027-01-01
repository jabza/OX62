#pragma once
// Reads running text: sound goes in, letters come out as they are read. It looks for the signal around the
// mark, lines up with it, and shows nothing while there is none.
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "callsigns.hpp"
#include "decoder.hpp"
#include "digital/modes.hpp"
#include "digital/worker.hpp"
#include "signals.hpp"
#include "squelch.hpp"

namespace ox::digital::text {
enum class Quality { none, weak, fair, clear };

// What is different from mode to mode.
struct TextKind {
    std::function<std::unique_ptr<Decoder>(float hz, Decoder::Found)> decoder;
    std::function<std::unique_ptr<Signals>()> signals;
    Squelch::Marks squelch;
    float fair, clear;  // how well the letters are heard for these words
    float reach_hz;     // a signal this near is the one that was meant
    float near_hz;      // the decoder finds a signal by itself that is no further off than this
    float off_hz;       // the mark follows a signal that is further off than this
    float mistaken_hz;  // so far beside a signal the decoder takes it for one, too. 0: nowhere
    double quiet_s;     // so long without a letter, and nobody is there
    double kept_s;      // sound for a decoder that begins at another place, so that nothing is lost
};

// How a reader and its part work together, on the loop. The words themselves go to Start's finds.
struct TextLinks {
    std::function<bool()> on_air;  // the radio sends, and what comes from the receiver isn't for reading
    std::function<void(Quality)> quality;
    std::function<void(const std::vector<float>&)> signals;  // in the band, lowest first
    std::function<void(float)> mark;                         // the signal is really here
};

class TextReader : public Reader {
public:
    TextReader(const Start& start, TextKind kind, bool squelch, TextLinks links);

    void hear(const Sound& piece) override;
    void moved() override;
    void mark(float hz) override;
    void squelch(bool on);

private:
    void begin_anew();
    void begin_decoder(float hz);
    void put(double time, std::span<const float> samples);
    void keep(std::span<const float> samples);
    void found(const Letter& letter);
    void show(const Letter& letter);
    void tell_words();
    void tell_quality();
    void look_around();
    void look_for_signal();
    void settle();
    void move_mark(float hz);
    bool has_strayed() const;
    bool reading() const;
    void count_looks_away();
    bool reads_wrong() const;
    std::optional<float> signal_near(float hz) const;
    void work(std::function<void()> job);
    void tell(std::function<void()> fn);

    TextKind kind_;
    TextLinks links_;
    Finds finds_;

    // On the loop.
    int era_ = 0;  // another one after each move: what was heard before it isn't told any more
    float wanted_;
    bool sending_ = false, lost_ = false;

    // On the worker.
    int doing_ = 0;  // the era of what it's working on
    float mark_;
    bool squelched_;
    std::unique_ptr<Decoder> decoder_;
    std::unique_ptr<Signals> signals_;
    Squelch squelch_;
    Callsigns callsigns_;
    std::vector<float> kept_;    // the last sound
    std::vector<float> places_;  // of the signals
    double time_ = 0;            // UTC, of the newest sound
    int64_t now_ = 0;            // in samples, as all that follow
    int64_t rested_at_ = -1;     // the mark was moved, and counts from then on
    int64_t look_at_ = 0;
    int64_t last_letter_ = -1;
    int looks_away_ = 0;      // so many in a row saw the decoder beside the mark
    float began_hz_ = 0;      // the decoder, here
    bool again_ = false;      // it has to begin once more, where it is now
    int64_t again_from_ = 0;  // but not before this
    float beside_ = 0;        // where the last look saw a signal, if the decoder isn't there
    float heard_ = 0;         // how well, of the last letter
    Words words_;             // not told yet
    Quality quality_ = Quality::none;

    Worker worker_;
};
}  // namespace ox::digital::text
