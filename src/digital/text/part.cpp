// Running text: RTTY, PSK31, PSK63 and Olivia. What is read and sent, Next signal and Squelch.
#include <algorithm>
#include <chrono>
#include <cmath>

#include "digital/digital.hpp"
#include "page.hpp"
#include "text_modes.hpp"

namespace ox::digital::text {
namespace {
constexpr size_t calls_shown = 6;
constexpr Millis tell_every(200);
constexpr double heard_again_s = 60;  // the Logbook counts how often a station was heard: once a minute

const char* words(Quality q) {
    return q == Quality::clear ? "clear" : q == Quality::fair ? "fair" : q == Quality::weak ? "weak" : "none";
}

class Text : public Part {
public:
    explicit Text(Digital& digital) : digital_(digital), logbook_(digital.service().bus(), "Logbook") {
        digital.service().look("text", [this](const json&, const Caller&) { return look(); });
        digital.on_listen("next_signal", [this](const json&, const Caller&) {
            next_signal();
            return json();
        });
        digital.on_listen("squelch", [this](const json& a, const Caller&) {
            squelch(a.at("on").get<bool>());
            return json();
        });
    }
    ~Text() override {
        for (const Loop::Id id : {telling_, typing_}) digital_.loop().cancel(id);
    }

    std::vector<Mode> modes() override {
        std::vector<Mode> all;
        for (const TextMode& t : text_modes()) {
            Mode m;
            m.name = t.name;
            m.label = t.label;
            m.kinds = t.kinds;
            m.places = t.places;
            m.reader = [this, &t](const Start& s) { return reader(t, s); };
            m.sender = [this, &t](const Start& s) { return sender(t, s); };
            all.push_back(std::move(m));
        }
        return all;
    }

    void opened() override {
        if (!reader_) return;
        const Open& open = *digital_.open_now();
        // The weather service is exactly in the middle there, wherever the mark was last.
        if (open.kind->name == "weather") digital_.mark(1500);
        arrive();
    }
    void closed() override {
        stop_typing();
        reader_ = nullptr;
        nobody();
    }
    void moved() override {
        if (!reader_) return;
        stop_typing();
        nobody();
        arrive();
    }

    void read(const Words& w) override {
        if (!reader_) return;
        page_.read(w.time, w.text);
        for (const std::string& call : w.calls) {
            page_.found(call);
            heard(call, w.time);
        }
        changed();
    }

    // The letters appear as they go out.
    void sending(const Wave& w) override {
        if (!reader_) return;
        stop_typing();
        page_.end_line();
        text_ = w.text;
        typed_ = 0;
        began_ = std::chrono::steady_clock::now();
        typing_ = digital_.loop().every(tell_every, [this] { type(); });
    }
    void sent(bool) override {
        if (!typing_) return;
        type(text_.size());
        stop_typing();
    }
    void stopped() override { stop_typing(); }

private:
    json look() const {
        json calls = json::array(), signals = json::array();
        for (const auto& [call, time] : calls_) calls.push_back({{"call", call}, {"time", time}});
        for (const float hz : signals_) signals.push_back(std::lround(hz));
        return {{"lines", page_.lines()},
                {"quality", words(quality_)},
                {"heard_calls", calls},
                {"squelch", squelch_},
                {"signals_hz", signals}};
    }
    // As often as somebody can read it. Each time the whole text is asked for.
    void changed() {
        if (!telling_)
            telling_ = digital_.loop().after(tell_every, [this] {
                telling_ = 0;
                digital_.service().changed("text");
            });
    }

    // ---- What the frame makes for a mode

    std::unique_ptr<Reader> reader(const TextMode& mode, const Start& s) {
        mode_ = &mode;
        reach_hz_ = mode.reads(s.kind).reach_hz;
        // The squelch is what the person last chose. Whoever else listens always begins with it on.
        by_person_ = digital_.open_now()->by == "person";
        squelch_ = !by_person_ || digital_.kept().get("text.squelch", true);
        TextLinks links;
        links.on_air = [this] {
            const json& radio = digital_.radio();
            return radio.is_object() && radio.value("on_air", false);
        };
        links.quality = [this, reading = s.finds.reading](Quality q) {
            quality_ = q;
            reading(q != Quality::none);
            changed();
        };
        links.signals = [this](const std::vector<float>& hz) {
            signals_ = hz;
            changed();
        };
        links.mark = [this](float hz) { digital_.mark(hz); };
        auto reader = std::make_unique<TextReader>(s, mode.reads(s.kind), squelch_, std::move(links));
        reader_ = reader.get();
        return reader;
    }
    std::unique_ptr<Sender> sender(const TextMode& mode, const Start& s) {
        return text_sender(
            s, [&mode, kind = s.kind](const std::string& text) { return mode.sends(kind, text); },
            [this](std::vector<double> out_at) { out_at_ = std::move(out_at); });
    }

    // ---- Where the radio is, and who is there

    void arrive() {
        const int64_t hz = digital_.open_now()->hz;
        if (hz != std::exchange(hz_, hz)) page_.moved(digital_.clock().now(), hz);
        page_.end_line();
        changed();
    }
    void nobody() {
        calls_.clear();
        signals_.clear();
        quality_ = Quality::none;
        changed();
    }
    void heard(const std::string& call, double time) {
        std::erase_if(calls_, [&](const auto& c) { return c.first == call; });
        calls_.insert(calls_.begin(), {call, time});
        if (calls_.size() > calls_shown) calls_.pop_back();

        std::erase_if(told_, [&](const auto& t) { return std::fabs(time - t.second) > heard_again_s; });
        const Open& open = *digital_.open_now();
        const std::string name = open.kind->name.find('/') == std::string::npos
                                     ? mode_->label
                                     : mode_->label + " " + open.kind->name;
        if (!told_.emplace(call + " " + open.band + " " + name, time).second) return;
        logbook_.listen("heard_add", {{{"call", call},
                                       {"hz", open.hz + std::lround(open.mark_hz)},
                                       {"mode", name},
                                       {"time", std::llround(time)}}});
    }

    void next_signal() {
        if (!reader_) throw Refused("Open RTTY, PSK or Olivia first.");
        if (signals_.empty()) throw Refused("No signals here.");
        const float after = digital_.open_now()->mark_hz + reach_hz_ / 2;
        const auto next =
            std::find_if(signals_.begin(), signals_.end(), [&](float hz) { return hz > after; });
        digital_.mark(next == signals_.end() ? signals_.front() : *next);
    }
    void squelch(bool on) {
        if (!reader_) throw Refused("Open RTTY, PSK or Olivia first.");
        squelch_ = on;
        if (by_person_) digital_.kept().set("text.squelch", on);
        reader_->squelch(on);
        changed();
    }

    // ---- What goes out

    void type() {
        const std::chrono::duration<double> since = std::chrono::steady_clock::now() - began_;
        const auto next = std::upper_bound(out_at_.begin(), out_at_.end(), since.count());
        type(static_cast<size_t>(next - out_at_.begin()));
    }
    void type(size_t until) {
        until = std::min(until, text_.size());
        if (until <= typed_) return;
        page_.sent(digital_.clock().now(), text_.substr(typed_, until - typed_));
        typed_ = until;
        changed();
    }
    // Where it was stopped it ends on the screen too.
    void stop_typing() {
        if (!typing_) return;
        type();
        digital_.loop().cancel(std::exchange(typing_, 0));
        page_.end_line();
    }

    Digital& digital_;
    Client logbook_;
    TextReader* reader_ = nullptr;  // the frame has it, as long as one of our modes is open
    const TextMode* mode_ = nullptr;
    float reach_hz_ = 0;
    bool squelch_ = true, by_person_ = false;
    int64_t hz_ = 0;

    Page page_;
    Quality quality_ = Quality::none;
    std::vector<float> signals_;
    std::vector<std::pair<std::string, double>> calls_;  // the newest first
    std::map<std::string, double> told_;                 // to the Logbook
    Loop::Id telling_ = 0;

    std::string text_;  // that is going out, and how much of it is on the page
    size_t typed_ = 0;
    std::vector<double> out_at_;
    std::chrono::steady_clock::time_point began_;
    Loop::Id typing_ = 0;
};
}  // namespace
}  // namespace ox::digital::text

namespace ox::digital {
std::unique_ptr<Part> text_part(Digital& digital) {
    return std::make_unique<text::Text>(digital);
}
}  // namespace ox::digital
