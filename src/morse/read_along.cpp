#include "read_along.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <map>

namespace ox::morse {
namespace {
constexpr double settle_s = 0.3;      // after a turn of the dial, what comes is still from before
constexpr double reader_wants_s = 6;  // of the past when it starts
constexpr double pause_s = 4;         // begins a new line
constexpr double gone_s = 20;         // with nothing read: longer than between two who talk
constexpr double proof_wants_s = 8;   // letters older than that don't count
constexpr double proof_again_s = 4, proof_lasts_s = 12, proof_covers_s = 15;
constexpr size_t line_length = 400, text_length = 1200;
constexpr long speed_letters = 12;

// The letters that stand in both, with the spaces between them.
std::vector<Letter> agreed(const std::vector<Letter>& now, const std::vector<Letter>& before, double from_s) {
    std::vector<Letter> out;
    for (const Letter& l : now) {
        if (l.at < from_s) continue;
        const bool both = l.text == ' ' || std::any_of(before.begin(), before.end(), [&](const Letter& b) {
                              return b.text == l.text && std::fabs(b.at - l.at) < 0.3;
                          });
        if (both && (l.text != ' ' || !out.empty())) out.push_back(l);
    }
    return out;
}
}  // namespace

void ReadAlong::moved() {
    finder_.forget();
    reading_now_ = false;
    fresh_s_ = now_s();
    skip_until_s_ = now_s() + settle_s;
    hide();
}

void ReadAlong::sending(bool on) {
    if (on && !sending_ && reading_now_) {
        read(true);
        show();
    }
    if (on != sending_) {
        finder_.forget();
        fresh_s_ = now_s();
        skip_until_s_ = now_s() + settle_s;
        // The clock stands still while the radio sends. Whoever comes next begins a line.
        pen_.at_s = -pause_s;
    }
    sending_ = on;
}

void ReadAlong::hear(std::span<const float> sound) {
    if (sending_) return;
    for (float s : sound) past_[heard_++ % past_.size()] = s;
    if (now_s() < skip_until_s_) {
        fresh_s_ = now_s();
        return;
    }
    finder_.hear(sound);
    if (reading_now_) reader_->hear(sound);
}

std::vector<float> ReadAlong::kept(double from_s) const {
    const uint64_t oldest = heard_ - std::min<uint64_t>(heard_, past_.size());
    uint64_t at = std::max(oldest, static_cast<uint64_t>(std::max(0., from_s) * rate));
    std::vector<float> out;
    out.reserve(static_cast<size_t>(heard_ - at));
    for (; at < heard_; ++at) out.push_back(past_[at % past_.size()]);
    return out;
}

bool ReadAlong::due() const {
    if (reading_.live && now_s() - last_letter_s_ > gone_s) return true;
    if (!reading_now_) return finder_.keyed();
    // Often at first, for the box to come soon. Once is enough to go on, and for something that
    // isn't proved after some time.
    const double every = proved_ || now_s() - began_s_ > 2 * reader_wants_s ? 1 : 0.3;
    return now_s() - read_s_ >= every;
}

void ReadAlong::work() {
    if (reading_now_)
        read(!finder_.keyed());
    else if (finder_.keyed())
        start();
    if (reading_.live && now_s() - last_letter_s_ > gone_s)
        hide();
    else
        show();
}

void ReadAlong::start() {
    reading_now_ = true;
    proved_ = false;
    known_ = reading_.live;
    letters_.clear();
    before_.clear();
    sure_ = shown_ = 0;
    const std::vector<float> past = kept(std::max(fresh_s_, now_s() - reader_wants_s));
    began_s_ = now_s() - static_cast<double>(past.size()) / rate;
    reader_->forget();
    reader_->hear(past);
    read(false);
}

void ReadAlong::read(bool last) {
    read_s_ = now_s();
    before_ = letters_;
    letters_.resize(sure_);
    for (Letter l : reader_->read(finder_.hz(), last)) {
        l.at += began_s_;
        letters_.push_back(l);
        if (l.sure) ++sure_;
    }
    // Asked again now and then, as something else can start where somebody keyed.
    if (!proved_ || now_s() - proof_s_ > proof_again_s) {
        const double from_s = std::max(0., now_s() - keeps_s), wanted_s = now_s() - proof_wants_s;
        proof_ = prove(agreed(letters_, before_, wanted_s), kept(from_s), from_s, finder_.hz(),
                       known_ && !proved_);
        // What was read long before the first proof may have been anything.
        while (!proved_ && shown_ < sure_ && letters_[shown_].at < now_s() - proof_covers_s) ++shown_;
        if (proof_.morse) {
            proved_ = true;
            proof_s_ = now_s();
        } else if (proved_ && now_s() - proof_s_ > proof_lasts_s) {
            proved_ = known_ = false;
        }
    }
    if (proved_) {
        for (; shown_ < sure_; ++shown_) add(lines_, pen_, letters_[shown_]);
        if (!letters_.empty()) last_letter_s_ = letters_.back().at;
    }
    if (shown_ > 200) {
        letters_.erase(letters_.begin(), letters_.begin() + 100);
        shown_ -= 100;
        sure_ -= 100;
    }
    if (last) {
        reading_now_ = false;
        fresh_s_ = now_s();
    }
}

void ReadAlong::add(std::vector<Line>& lines, Pen& pen, const Letter& l) const {
    if (l.text == ' ') {  // a line never ends with one, so it waits for the letter after it
        pen.space = true;
        return;
    }
    const bool full = pen.space && !lines.empty() && lines.back().text.size() >= line_length;
    if (lines.empty() || full || l.at - pen.at_s > pause_s) {
        const uint64_t number = lines.empty() ? next_line_ : lines.back().number + 1;
        lines.push_back({number, std::time(nullptr) - std::lround(now_s() - l.at), {}, 0, {}, {}});
    }
    Line& line = lines.back();
    if (pen.space && !line.text.empty()) line.text += ' ';
    line.text += l.text;
    line.likely.resize(line.text.size());  // the space has 0
    line.likely.back() = l.likely;
    if (l.sure) line.sure = line.text.size();
    pen = {l.at, false};
}

void ReadAlong::show() {
    if (proved_) reading_.live = true;
    if (!reading_.live) return;
    size_t length = 0;
    for (const Line& l : lines_) length += l.text.size();
    for (; lines_.size() > 1 && length > text_length; lines_.erase(lines_.begin()))
        length -= lines_[0].text.size();

    reading_.lines = lines_;
    const bool more = proved_ && reading_now_;
    if (more) {
        Pen pen = pen_;
        for (size_t i = shown_; i < letters_.size(); ++i) add(reading_.lines, pen, letters_[i]);
        std::vector<double> dots = dots_s(letters_);
        if (dots.size() > size_t{speed_letters}) dots.erase(dots.begin(), dots.end() - speed_letters);
        if (dots.size() > 1) {
            std::nth_element(dots.begin(), dots.begin() + static_cast<long>(dots.size() / 2), dots.end());
            reading_.wpm = static_cast<int>(std::lround(1.2 / dots[dots.size() / 2]));
        }
    }
    reading_.hz = finder_.hz();
    reading_.over_db = finder_.over_db();

    // A callsign is one once its word is complete.
    std::map<std::string_view, int> times;
    std::vector<Heard> whole;
    for (Line& l : reading_.lines) {
        const bool complete = &l != &reading_.lines.back() || !more || pen_.space;
        const std::string_view sure = std::string_view(l.text).substr(0, l.sure);
        whole.push_back({complete ? sure : sure.substr(0, sure.rfind(' ') + 1), l.likely});
        l.calls = calls_in(whole.back());
        for (const Call& c : l.calls) ++times[sure.substr(c.start, c.length)];
    }
    for (Line& l : reading_.lines)
        for (Call& c : l.calls)
            if (times[std::string_view(l.text).substr(c.start, c.length)] > 1) c.certain = true;
    reading_.ended = !more;
    reading_.from = sender_in(whole, !more);
}

void ReadAlong::hide() {
    for (const auto* lines : {&lines_, &reading_.lines})
        if (!lines->empty()) next_line_ = std::max(next_line_, lines->back().number + 1);
    lines_.clear();
    pen_ = {};
    proved_ = false;
    reading_ = {};
}
}  // namespace ox::morse
