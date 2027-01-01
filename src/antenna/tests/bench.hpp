#pragma once
// The whole service on a pretend radio with a made-up antenna, many times as fast as in real life.
#include "antenna/antenna.hpp"
#include "pretend.hpp"

namespace ox::antenna {
struct Bench {
    static constexpr Pace pace{Millis(10), Millis(4), Millis(200), Millis(40)};

    Loop loop;
    PretendRadio radio{loop};
    PretendSettings settings{loop};
    Person display{loop, "Display"};
    std::unique_ptr<Bus> bus;
    std::unique_ptr<Antenna> antenna;

    explicit Bench(const json& kept = nullptr) {
        settings.kept = kept;
        radio.begin();
        settings.begin();
        begin();
    }
    // The program, and its connection to D-Bus.
    void begin() {
        bus = std::make_unique<Bus>(loop);
        std::optional<bool> taken;  // by the one in the test before
        const auto watch = bus->on_presence("org.ox62.Antenna", [&](bool is) { taken = is; });
        CHECK(wait_for(loop, 3000, [&] { return taken.has_value() && !*taken; }));
        antenna = std::make_unique<Antenna>(*bus, pace);
        CHECK(
            wait_for(loop, 5000, [&] { return there() && display.state("cannot_start") != "no_readings"; }));
    }
    void ends() {
        antenna.reset();
        bus.reset();
    }
    bool there() {
        std::optional<bool> ok;
        display.antenna.look("state", json::object(), [&](const Answer& a) { ok = a.ok; });
        wait_for(loop, 1000, [&] { return ok.has_value(); });
        return ok.value_or(false);
    }
    bool is(const std::string& part, const json& want, int limit = 4000) {
        return wait_for(loop, limit, [&] { return display.state(part) == want; });
    }
    void rest(int ms) { wait_for(loop, ms); }
    bool on_air(int limit = 3000) {
        return wait_for(loop, limit, [&] { return radio.on_air(); });
    }
    // Started, and somewhere in the middle.
    void going(size_t places = 5) {
        radio.measured.clear();
        CHECK_EQ(display.send("start"), "");
        CHECK(wait_for(loop, 5000, [&] { return radio.measured.size() >= places; }));
        CHECK(radio.on_air());
    }
    // One that ends by itself.
    void sweep() {
        CHECK_EQ(display.send("start"), "");
        CHECK(is("sending", false, 20000));
        CHECK_EQ(display.state("stopped_why"), "");
        CHECK_EQ(display.state("stopped_by"), "");
    }
    json last(const std::string& band) { return display.look("sweeps").at(band).at("last"); }

    // Off the air, and the radio as it was before.
    bool all_is_back() {
        const json& s = radio.state;
        return CHECK(wait_for(loop, 1000, [&] { return s["borrowed"].is_null() && !radio.on_air(); })) &&
               CHECK(s["sending"].is_null()) && CHECK_EQ(s["hz"], 14'200'000) && CHECK_EQ(s["mode"], "usb") &&
               CHECK_EQ(radio.atu, radio.own_atu) && CHECK(!radio.relays_under_power) &&
               CHECK(!radio.ran_out) && CHECK(radio.shortest_rest >= pace.pause);
    }
};

// What the test does to end it, and what it says then. Each time the radio has to be off the air at once, as
// it was before, and stay there until somebody presses Start again.
inline void ends(Bench& b, const std::function<void()>& what, const std::string& by, const std::string& why,
                 double within_ms = 400) {
    const auto then = Steady::now();
    what();
    CHECK(b.is("sending", false, 4000));
    const double took_ms = std::chrono::duration<double, std::milli>(b.radio.off - then).count();
    if (b.radio.off > then) CHECK(took_ms < within_ms);
    b.all_is_back();
    CHECK_EQ(b.display.state("stopped_by"), by);
    CHECK_EQ(b.display.state("stopped_why"), why);
    CHECK(b.display.state("now").empty());
    // One that was cut off isn't shown as if it were whole, and it doesn't come back.
    CHECK(b.display.look("sweeps").empty());
    const int starts = b.radio.count("start");
    b.rest(150);
    CHECK_EQ(b.radio.count("start"), starts);
    CHECK(!b.radio.on_air());
}

// Between two bands, with nothing on the air and the radio still borrowed.
inline void between_two(Bench& b) {
    CHECK_EQ(b.display.change("show", {{"what", "all_bands"}}), "");
    CHECK_EQ(b.display.send("start"), "");
    CHECK(b.on_air());
    CHECK(wait_for(b.loop, 5000, [&] { return !b.radio.on_air() && b.radio.state["sending"].is_null(); }));
    CHECK(!b.radio.state["borrowed"].is_null());
}
}  // namespace ox::antenna
