// What goes on the air, with a pretend radio and a real PipeWire: when it begins, how loud it is, and that
// it ends.
#include <cmath>

#include "digital/asker.hpp"
#include "digital/on_air.hpp"
#include "digital/reader.hpp"
#include "pretend.hpp"
#include "sound/ears.hpp"

using namespace ox::digital;
using ox::Bus, ox::json, ox::Listener, ox::Loop, ox::Refused, ox::Service, ox::tone, ox::wait_for;

namespace {
// The wire to the radio chip, with the time of every sample.
struct Wire {
    Wire(Loop& l, const Clock& c) : loop(l), clock(c) { listen(); }
    // Again after PipeWire was away. The variable is only there while the stream is made: one that PipeWire
    // refused, as it didn't know the card yet, would look for a microphone from then on. So it's a new one
    // each time.
    void listen() {
        pieces = 0;
        for (int i = 0; i < 10 && !pieces; ++i) {
            setenv("PIPEWIRE_PROPS", "{ stream.capture.sink = true }", 1);
            listener = std::make_unique<Listener>(
                "ox62.card", 48000,
                [this](std::span<const float> s, Steady::time_point at) { hear(s, clock.at(at)); }, &loop);
            unsetenv("PIPEWIRE_PROPS");
            wait_for(loop, 1500, [&] { return pieces > 3; });
        }
        CHECK(pieces > 3);
    }
    void hear(std::span<const float> s, double time) {
        if (s.empty()) return;
        if (from && time - next > 0.01) lost += time - next;
        next = time + static_cast<double>(s.size()) / 48000;
        for (size_t i = 0; i < s.size(); ++i, ++heard) {
            if (std::abs(s[i]) < 0.02f) continue;
            if (!from) {
                from = time + static_cast<double>(i) / 48000;
                first = heard;
            }
            to = time + static_cast<double>(i) / 48000;
            last = heard;
            sound.push_back(s[i]);
        }
        ++pieces;
    }
    void forget() {
        from = to = lost = 0;
        first = last = 0;
        sound.clear();
    }
    float loudest() const {
        float most = 0;
        for (float x : sound) most = std::max(most, std::abs(x));
        return most;
    }
    // Counted, so that it's exact however busy this computer is.
    double length() const { return static_cast<double>(last - first) / 48000; }

    Loop& loop;
    const Clock& clock;
    double from = 0, to = 0;  // when the first and the last sample came that is louder than nothing
    // How long PipeWire stood still since the first one, which happens when this computer has too much to do.
    // What was to be played then comes later.
    double lost = 0, next = 0;
    size_t first = 0, last = 0, heard = 0;
    std::vector<float> sound;
    int pieces = 0;
    std::unique_ptr<Listener> listener;
};

struct Bench {
    Loop loop;
    Clock clock;
    PretendRadio radio{loop};
    PretendSettings settings{loop};
    Bus bus{loop};
    Service digital{bus, "Digital"};
    Person display{loop, "Display"};
    Wire wire{loop, clock};
    std::vector<std::string> gone, ends;
    int began = 0;
    bool known = false, stranger = false;
    Asker asker{digital, [this](const std::string& why) { gone.push_back(why); }};
    std::unique_ptr<OnAir> air;
    ox::Client follow{bus, "Radio"};

    Bench() {
        digital.send("me", [this](const json& a, const ox::Caller& c) -> json {
            asker.is(a, c);
            return nullptr;
        });
        air = std::make_unique<OnAir>(
            bus, clock, asker, [this] { ++began; },
            [this](End how, const std::string& why) {
                ends.push_back(how == End::whole ? "whole" : how == End::late ? "late" : why);
            });
        digital.start();
        radio.me.start();
        follow.follow("state", [this](const json& s) {
            known = s.is_object();
            asker.radio_says(s);
            air->radio_says(s);
            const json sending = known ? s["sending"] : json();
            stranger |= !sending.is_null() && !air->ours(sending);
        });
        CHECK(wait_for(loop, 5000, [&] { return known; }));
        CHECK_EQ(display.send("me"), "");
    }
    Going going(double seconds, double at = 0, double latest = 0) {
        return {tone(1325, seconds, rate, 1.0f), at, latest, -200, 5};
    }
    bool done(int limit = 6000) {
        return wait_for(loop, limit, [&] { return !ends.empty(); });
    }
    // The sound on the wire and everything else is over, and what was counted begins again.
    void again() {
        wait_for(loop, 300);
        CHECK(!air->busy());
        CHECK(radio.state["sending"].is_null());
        CHECK(!radio.ran_out);
        wire.forget();
        ends.clear();
        radio.calls.clear();
        radio.holds.clear();
        began = 0;
    }
};

double since(Steady::time_point from, Steady::time_point to) {
    return std::chrono::duration<double>(to - from).count();
}

void a_whole_one(Bench& b) {
    const double at = b.clock.now() + 1.2;
    b.air->send(b.going(1.5, at, at + 1));
    CHECK(b.air->busy() && !b.air->on_air());
    CHECK(wait_for(b.loop, 3000, [&] { return b.radio.count("start"); }));
    CHECK(b.clock.now() > at - 0.5);  // the band isn't kept busy before its time
    CHECK(b.done());
    CHECK_EQ(b.ends[0], "whole");
    CHECK_EQ(b.began, 1);
    const json start = b.radio.last("start");
    CHECK_EQ(start["why"], "digital");
    CHECK_EQ(start["sound"], "linux");
    CHECK_EQ(start["hold_ms"], 900);
    CHECK(start["at_most_s"] >= 2 && start["at_most_s"] <= 5);
    CHECK_EQ(start["shift_hz"], -200);
    CHECK_EQ(start["watts"], 5.0);
    CHECK_EQ(start["user"], "ox62-display");
    CHECK_EQ(start["name"], "");

    wait_for(b.loop, 200);
    std::fprintf(stderr,
                 "begins %.1f ms late, is %.4f s long, %.3f loud, %.0f ms were lost; the radio went off %.0f "
                 "ms after it\n",
                 (b.wire.from - at) * 1000, b.wire.length(), b.wire.loudest(), b.wire.lost * 1000,
                 (b.clock.at(b.radio.off) - b.wire.to) * 1000);
    CHECK(std::abs(b.wire.from - at) < 0.05);
    CHECK(std::abs(b.wire.length() - 1.5) < 0.01);
    CHECK(std::abs(b.wire.to - b.wire.lost - at - 1.5) < 0.05);
    CHECK(b.wire.loudest() > 0.75f && b.wire.loudest() <= 0.81f);
    // Nothing is on the wire while the radio isn't on the air, but for its first 100 ms.
    CHECK(b.wire.from > b.clock.at(b.radio.on) + 0.09);
    CHECK(b.clock.at(b.radio.off) > b.wire.to);
    CHECK(b.clock.at(b.radio.off) < b.wire.to + 0.25);
    CHECK(b.radio.holds.size() >= 6);
    for (size_t i = 1; i < b.radio.holds.size(); ++i)
        CHECK(since(b.radio.holds[i - 1], b.radio.holds[i]) < 0.5);
    b.again();
}

void without_a_moment(Bench& b) {
    b.air->send(b.going(0.6));
    CHECK(b.done());
    CHECK_EQ(b.ends[0], "whole");
    CHECK(b.wire.from >= b.clock.at(b.radio.on) + 0.09);
    CHECK(std::abs(b.wire.length() - 0.6) < 0.01);
    b.again();
}

// Pressed in the middle of a turn: what has passed is left out, and the end is where it always is.
void in_the_middle(Bench& b) {
    const double at = b.clock.now() - 0.7;
    b.air->send(b.going(2, at, at + 1));
    CHECK(b.done());
    CHECK_EQ(b.ends[0], "whole");
    CHECK(std::abs(b.wire.to - b.wire.lost - at - 2) < 0.05);
    CHECK(b.wire.length() > 0.8 && b.wire.length() < 1.3);
    b.again();
}

void too_late(Bench& b) {
    b.air->send(b.going(2, b.clock.now() - 2, b.clock.now() - 1));
    CHECK(b.done());
    CHECK_EQ(b.ends[0], "late");
    CHECK_EQ(b.radio.count("start"), 0);
    b.again();

    b.radio.comes_on_ms = 1500;
    b.air->send(b.going(2, b.clock.now(), b.clock.now() + 0.1));
    CHECK(b.done());
    CHECK_EQ(b.ends[0], "late");
    CHECK_EQ(b.began, 0);
    CHECK(wait_for(b.loop, 1000, [&] { return b.radio.count("stop"); }));
    b.radio.comes_on_ms = 60;
    b.again();
    CHECK_EQ(b.wire.sound.size(), 0u);
}

void stopped_by_a_person(Bench& b) {
    b.air->send(b.going(5));
    CHECK(wait_for(b.loop, 3000, [&] { return b.wire.sound.size() > 9600; }));
    const auto pressed = Steady::now();
    b.air->stop();
    CHECK(!b.air->busy());
    CHECK(wait_for(b.loop, 1000, [&] { return b.radio.state["sending"].is_null(); }));
    std::fprintf(stderr, "off %.0f ms after Stop\n", since(pressed, b.radio.off) * 1000);
    CHECK(since(pressed, b.radio.off) < 0.1);
    b.again();
    CHECK_EQ(b.ends.size(), 0u);  // whoever stops it knows

    // Before it went out, and before Radio has answered.
    b.air->send(b.going(5, b.clock.now() + 1));
    b.air->stop();
    wait_for(b.loop, 1000);
    CHECK_EQ(b.radio.count("start"), 0);
    b.air->send(b.going(5));
    CHECK(wait_for(b.loop, 1000, [&] { return b.air->ours({{"id", 77}, {"why", "digital"}}); }));
    b.air->stop();
    CHECK(wait_for(b.loop, 1000, [&] { return b.radio.count("stop"); }));
    CHECK(!b.stranger);  // what Radio says of it meanwhile isn't about somebody else
    b.again();
    CHECK_EQ(b.wire.sound.size(), 0u);

    // Another one straight away waits for the first to be off the air.
    b.air->send(b.going(5));
    CHECK(wait_for(b.loop, 3000, [&] { return b.wire.sound.size() > 9600; }));
    b.air->stop();
    b.air->send(b.going(0.5));
    CHECK(b.done());
    CHECK_EQ(b.ends[0], "whole");
    CHECK_EQ(b.radio.count("start"), 2);
    b.again();
}

// Stop in the moment between the last sample and PipeWire's word that it was played. That word comes after
// Stop, and it's about a message that nobody waits for any more.
void stopped_at_the_very_end(Bench& b) {
    for (const int ms : {0, 20, 40, 60, 80}) {
        b.air->send(b.going(0.2));
        CHECK(wait_for(b.loop, 3000, [&] { return b.air->on_air(); }));
        wait_for(b.loop, static_cast<int>((b.air->ends() - b.clock.now()) * 1000) + ms);
        if (!b.ends.empty()) {
            b.ends.clear();
            continue;
        }
        b.air->stop();
        b.air->send(b.going(0.2, b.clock.now() + 1));
        wait_for(b.loop, 300);
        CHECK(b.air->busy() && !b.air->on_air());  // the next one still waits for its moment
        b.air->stop();
        b.again();
    }
    b.again();
}

// Radio counts from 1 again, so somebody's talk may have the number that our last one had.
void after_radio_restarted(Bench& b) {
    b.air->send(b.going(0.3));
    CHECK(b.done());
    const json talk{{"id", b.radio.id}, {"why", "talk"}};
    CHECK(b.air->ours(talk));
    b.air->radio_says(nullptr);
    b.air->radio_says(b.radio.state);
    CHECK(!b.air->ours(talk));
    b.again();
}

void the_radio_says_no(Bench& b) {
    b.radio.set({{"can_send", "The antenna is bad."}});
    b.air->send(b.going(1));
    CHECK(b.done());
    CHECK_EQ(b.ends[0], "The antenna is bad.");
    b.radio.set({{"can_send", nullptr}});
    b.again();

    b.air->send(b.going(5));
    CHECK(wait_for(b.loop, 3000, [&] { return b.wire.sound.size() > 9600; }));
    b.radio.stop("The radio is too hot.");
    CHECK(b.done(1000));
    CHECK_EQ(b.ends[0], "The radio is too hot.");
    wait_for(b.loop, 100);
    CHECK(b.wire.to < b.clock.at(b.radio.off) + 0.1);
    b.again();

    b.radio.comes_on_ms = 60'000;
    b.air->send(b.going(1));
    CHECK(b.done());
    CHECK_EQ(b.ends[0], "The radio didn't start sending.");
    b.radio.comes_on_ms = 60;
    b.again();

    b.radio.set({{"sending", {{"id", nullptr}, {"why", "talk"}}}, {"on_air", true}});
    wait_for(b.loop, 50);
    b.air->send(b.going(1));
    CHECK(b.done());
    CHECK_EQ(b.ends[0], "The radio is still sending something else.");
    CHECK_EQ(b.radio.count("start"), 0);
    b.radio.set({{"sending", nullptr}, {"on_air", false}});
    b.again();
}

// PipeWire is gone, so nobody takes the sound: the radio isn't kept on the air for silence.
void without_sound(Bench& b) {
    b.air->send(b.going(20));
    CHECK(wait_for(b.loop, 3000, [&] { return b.wire.sound.size() > 9600; }));
    ox::private_pipewire("--stop");
    const auto stopped = Steady::now();
    CHECK(b.done(3000));
    CHECK_EQ(b.ends[0], "The sound stopped, so the radio did too.");
    CHECK(wait_for(b.loop, 1000, [&] { return b.radio.state["sending"].is_null(); }));
    CHECK(since(stopped, b.radio.off) < 1);
    ox::private_pipewire("--start");
    b.wire.listen();
    b.again();
    CHECK(b.gone.empty());
}

void nobody_asked(Bench& b) {
    b.asker.nobody();
    bool thrown = false;
    try {
        b.air->send(b.going(1));
    } catch (const std::logic_error&) {
        thrown = true;
    }
    CHECK(thrown);
    b.again();
    CHECK_EQ(b.radio.calls.size(), 0u);
    CHECK_EQ(b.display.send("me"), "");
}

void who_may_ask(Bench& b) {
    Person web(b.loop, "Web"), mcp(b.loop, "Mcp");
    const json phone{{"user", "ox62-web"}, {"name", "Phone"}};
    CHECK(!mcp.send("me").empty());
    CHECK(!mcp.send("me", phone).empty());
    CHECK(!web.send("me", {{"user", "ox62-mcp"}}).empty());
    CHECK_EQ(web.send("me", phone), "Take control of the radio first.");
    b.radio.set({{"control", {{"who", "web"}, {"name", "Phone"}}}});
    wait_for(b.loop, 50);
    CHECK_EQ(web.send("me", phone), "Somebody else is sending.");
    b.asker.nobody();
    CHECK_EQ(web.send("me", {{"user", "ox62-web"}, {"name", "Tablet"}}), "Take control of the radio first.");
    CHECK_EQ(web.send("me", {{"user", "ox62-web"}}), "Take control of the radio first.");
    CHECK_EQ(web.send("me", phone), "");
    CHECK_EQ(b.asker.name(), "Phone");
    CHECK_EQ(b.display.send("me"), "Somebody else is sending.");
    b.radio.set({{"control", {{"who", "radio"}, {"name", nullptr}}}});
    CHECK(wait_for(b.loop, 1000, [&] { return b.gone.size() == 1; }));
    CHECK(!b.asker.anybody());

    b.gone.clear();
    {
        Person usb(b.loop, "Usb");
        CHECK_EQ(usb.send("me"), "");
    }
    CHECK(wait_for(b.loop, 1000, [&] { return b.gone.size() == 1; }));
    CHECK(!b.asker.anybody());
}
}  // namespace

int main() {
    Bench b;
    a_whole_one(b);
    without_a_moment(b);
    in_the_middle(b);
    too_late(b);
    stopped_by_a_person(b);
    stopped_at_the_very_end(b);
    after_radio_restarted(b);
    the_radio_says_no(b);
    without_sound(b);
    nobody_asked(b);
    who_may_ask(b);
    return checks_failed();
}
