#include "text_reader.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ox::digital::text {
namespace {
constexpr int64_t rest = rate / 2;  // so long after the last click of the knob the mark counts
constexpr int64_t look_every = rate / 2;
constexpr size_t piece = rate / 10;   // of older sound, between two looks at whether to end
constexpr size_t most_waiting = 250;  // pieces: 5 s behind
constexpr double pipe_s = 1.2;        // the letters that a decoder still has when the sound ends
}  // namespace

TextReader::TextReader(const Start& start, TextKind kind, bool squelch, TextLinks links)
    : kind_(std::move(kind)),
      links_(std::move(links)),
      finds_(start.finds),
      wanted_(start.mark_hz),
      mark_(start.mark_hz),
      squelched_(squelch),
      squelch_(kind_.squelch),
      callsigns_(start.me.call),
      worker_(start.loop) {
    work([this] { begin_anew(); });
}

// ---- On the loop

void TextReader::hear(const Sound& s) {
    if (links_.on_air()) {
        if (!std::exchange(sending_, true))
            work([this] {
                decoder_->feed(std::vector<float>(static_cast<size_t>(pipe_s * rate)));
                tell_words();
            });
        return;
    }
    if (worker_.waiting() > most_waiting) {
        lost_ = true;
        return;
    }
    const bool sent = std::exchange(sending_, false), lost = std::exchange(lost_, false);
    const bool anew = s.anew || sent || lost;
    work([this, anew, time = s.time, samples = std::vector<float>(s.samples.begin(), s.samples.end())] {
        if (anew) begin_anew();
        put(time, samples);
    });
}

void TextReader::moved() {
    ++era_;
    work([this] {
        callsigns_.forget();
        begin_anew();
    });
}

void TextReader::mark(float hz) {
    wanted_ = hz;
    work([this, hz] {
        if (std::fabs(hz - mark_) < .5f) return;  // where it was put by ourselves
        mark_ = hz;
        rested_at_ = now_ + rest;
    });
}

void TextReader::squelch(bool on) {
    work([this, on] {
        squelched_ = on;
        squelch_.close();
        decoder_->certain(on);
    });
}

void TextReader::work(std::function<void()> job) {
    worker_.work([this, era = era_, job = std::move(job)] {
        doing_ = era;
        job();
    });
}

// ---- On the worker

void TextReader::tell(std::function<void()> fn) {
    worker_.tell([this, era = doing_, fn = std::move(fn)] {
        if (era == era_) fn();
    });
}

void TextReader::begin_anew() {
    kept_.clear();
    signals_ = kind_.signals();
    last_letter_ = -1;
    begin_decoder(mark_);
    look_around();
}

// The new decoder also gets the last few seconds, as whoever is there may have begun before we came. But not
// what was shown already.
void TextReader::begin_decoder(float hz) {
    const auto since = static_cast<size_t>(now_ - last_letter_);
    const bool shown = last_letter_ >= 0 && std::fabs(hz - decoder_->hz()) <= kind_.reach_hz;
    if (shown && since < kept_.size()) kept_.erase(kept_.begin(), kept_.end() - static_cast<long>(since));
    last_letter_ = -1;
    began_hz_ = hz;
    beside_ = 0;
    squelch_.close();
    decoder_ = kind_.decoder(hz, [this](const Letter& l) { found(l); });
    decoder_->certain(squelched_);
    for (size_t at = 0; at < kept_.size() && !worker_.ending(); at += piece)
        decoder_->feed(std::span(kept_).subspan(at, std::min(piece, kept_.size() - at)));
}

void TextReader::put(double time, std::span<const float> samples) {
    time_ = time + static_cast<double>(samples.size()) / rate;
    now_ += static_cast<int64_t>(samples.size());
    keep(samples);
    decoder_->feed(samples);
    signals_->feed(samples);
    if (rested_at_ >= 0 && now_ >= rested_at_) settle();
    if (now_ >= look_at_) look_around();
    tell_words();
}

void TextReader::keep(std::span<const float> samples) {
    kept_.insert(kept_.end(), samples.begin(), samples.end());
    const auto most = static_cast<size_t>(kind_.kept_s * rate);
    if (kept_.size() > most + rate) kept_.erase(kept_.begin(), kept_.end() - static_cast<long>(most));
}

void TextReader::found(const Letter& letter) {
    if (!letter.text) {  // the signal is there, and nobody types
        if (squelch_.is_open()) last_letter_ = now_;
        return;
    }
    if (!squelched_) return show(letter);
    for (const Letter& l : squelch_.put(letter)) show(l);
}

void TextReader::show(const Letter& letter) {
    last_letter_ = now_;
    heard_ = letter.heard;
    if (const auto call = callsigns_.put(letter.text, letter.sure)) words_.calls.push_back(*call);
    const char c = letter.text;
    if ((c >= ' ' && c < 127) || c == '\n' || c == '\r' || c == '\b') words_.text += c;
}

void TextReader::tell_words() {
    if (words_.text.empty() && words_.calls.empty()) return;
    words_.time = time_;
    tell([this, words = std::exchange(words_, {})] { finds_.words(words); });
}

bool TextReader::reading() const {
    return last_letter_ >= 0 && static_cast<double>(now_ - last_letter_) < kind_.quiet_s * rate;
}

std::optional<float> TextReader::signal_near(float hz) const {
    std::optional<float> best;
    for (const float p : places_)
        if (std::fabs(p - hz) <= kind_.reach_hz && (!best || std::fabs(p - hz) < std::fabs(*best - hz)))
            best = p;
    return best;
}

void TextReader::look_around() {
    look_at_ = now_ + look_every;
    if (auto places = signals_->now(); places != std::exchange(places_, places))
        tell([this, places] { links_.signals(places); });
    if (!reading()) {
        if (const auto call = callsigns_.end()) words_.calls.push_back(*call);
        if (rested_at_ < 0) look_for_signal();
    } else if (rested_at_ < 0 && std::fabs(decoder_->hz() - mark_) > kind_.off_hz) {
        move_mark(decoder_->hz());
    }
    tell_quality();
}

// Nothing is read at the mark. Perhaps the signal is a little beside it, or the last one has gone.
void TextReader::look_for_signal() {
    const auto signal = signal_near(mark_);
    const bool beside = signal && std::fabs(*signal - began_hz_) > kind_.near_hz;
    const float before = std::exchange(beside_, beside ? *signal : 0);
    // Seen twice at the same place, so that it isn't a crackle.
    if (beside && std::fabs(*signal - before) <= kind_.near_hz) return begin_decoder(*signal);
    // One that read a loud signal is hard of hearing afterwards.
    if (last_letter_ >= 0) begin_decoder(decoder_->hz());
}

// The knob has stopped: on to the signal under the mark, which may be the one that is being read already.
void TextReader::settle() {
    rested_at_ = -1;
    const auto signal = signal_near(mark_);
    const float now = decoder_->hz();
    const bool same = reading() && std::fabs(now - mark_) <= kind_.reach_hz &&
                      (!signal || std::fabs(*signal - now) <= kind_.reach_hz);
    if (same) return move_mark(now);
    begin_decoder(signal.value_or(mark_));
    if (signal && std::fabs(*signal - mark_) > kind_.off_hz) move_mark(*signal);
}

void TextReader::move_mark(float hz) {
    const float before = std::exchange(mark_, hz);
    if (std::fabs(before - hz) < 1) return;
    tell([this, before, hz] {
        if (std::fabs(wanted_ - before) < .5f) links_.mark(hz);  // unless the knob was turned meanwhile
    });
}

void TextReader::tell_quality() {
    Quality q = quality_;
    if (!reading()) {
        // PSK is silent while nobody types, but it's still there.
        if (last_letter_ < 0 || !signal_near(decoder_->hz())) q = Quality::none;
    } else if (heard_ < kind_.squelch.close) {
        q = Quality::none;
    } else {
        q = heard_ >= kind_.clear ? Quality::clear : heard_ >= kind_.fair ? Quality::fair : Quality::weak;
    }
    if (q == quality_) return;
    quality_ = q;
    tell([this, q] { links_.quality(q); });
}
}  // namespace ox::digital::text
