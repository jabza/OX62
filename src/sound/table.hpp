#pragma once
// For the tests: the whole Sound service as a program of its own, with a real PipeWire, a pretend sound card
// and a pretend Radio.
#include "check.hpp"
#include "ears.hpp"
#include "pretend_radio.hpp"

namespace ox {
// Everything there is while a test runs. card is the wire to the radio chip, air is ox62.send.
struct Table {
    Loop loop;
    Bus bus{loop}, screen{loop};
    PretendSettings settings{bus};
    PretendDisplay display{screen};
    PretendRadio radio{bus};
    SoundProgram sound{screen};  // asked by who sits at the radio
    Ears card{loop, "ox62.card"}, air{loop, "ox62.send"};

    // How much had been on the wire when Radio last began to send, and when it last stopped. 0 is not yet.
    size_t on = 0, off = 0;

    Table() {
        radio.on_start = [this] { on = card.count(); };
        radio.on_stop = [this] { off = card.count(); };
        sound.start();
    }
    json state() { return sound.state(); }
    bool wait(int ms, std::function<bool()> fn) { return wait_for(loop, ms, std::move(fn)); }
    void wait(int ms) { wait_for(loop, ms); }

    // Records a tone as the voice of message 1, the way a person does.
    void record_voice(double hz, double seconds, int n = 1) {
        CHECK(sound.ask(Door::change, "message_record", {{"n", n}}).ok);
        CHECK(wait(2000, [&] { return radio.state["speaker"] == "mic"; }));
        wait(300);
        {
            bool done = false;
            Player voice(loop, "pretend.receiver", 48000, Player::all_of(tone(hz, seconds, 48000, 0.1f)),
                         [&] { done = true; });
            CHECK(wait(static_cast<int>(seconds * 1000) + 3000, [&] { return done; }));
        }
        wait(200);
        CHECK(state()["message"]["state"] == "recording");
        CHECK(sound.ask(Door::change, "message_record_stop", {{"keep", true}}).ok);
        CHECK(wait(2000, [&] { return radio.state["speaker"] == "receiver"; }));
    }
    json message(int n) { return sound.ask(Door::look, "messages").value[static_cast<size_t>(n) - 1]; }
    bool idle(int ms = 5000) {
        return wait(ms, [&] { return radio.state["sending"].is_null() && state()["message"].is_null(); });
    }
};

inline std::span<const float> between(const std::vector<float>& s, size_t from, size_t to) {
    to = std::min(to, s.size());
    return std::span(s).subspan(std::min(from, to), to - std::min(from, to));
}
inline bool silent(std::span<const float> s) {
    return loud_part(s, 0.001f).length() == 0;
}
}  // namespace ox
