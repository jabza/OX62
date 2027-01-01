#pragma once
// The other services as far as Antenna needs them, on the test's own loop, and antennas to hang on the radio.
// The radio here keeps the rules that Antenna counts on (docs/services.md): it stops when nobody renews, it
// puts everything back when its borrower is gone, and it tells everybody.
#include <chrono>
#include <cmath>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "check.hpp"
#include "common/bus.hpp"
#include "until.hpp"

namespace ox::antenna {
using Steady = std::chrono::steady_clock;
using AnAntenna =
    std::function<double(int64_t hz)>;  // its SWR as the meter shows it, and 0 for no signal at all

// Takes the name once whoever had it is really gone, as the test before may have ended only now.
inline void take_name(Loop& loop, Bus& bus, Service& me, const std::string& name) {
    std::optional<bool> taken;
    const auto watch = bus.on_presence("org.ox62." + name, [&](bool there) { taken = there; });
    const bool free = wait_for(loop, 3000, [&] { return taken.has_value() && !*taken; });
    CHECK_EQ(free ? "" : name, "");
    me.start();
}

// Best at one frequency, and worse to both sides.
inline AnAntenna best_at(int64_t best, double at_best, double per_100_khz) {
    return [=](int64_t hz) {
        return std::min(25.5, at_best + per_100_khz * std::abs(static_cast<double>(hz - best)) / 1e5);
    };
}
inline AnAntenna always(double swr) {
    return [swr](int64_t) { return swr; };
}

struct PretendRadio {
    explicit PretendRadio(Loop& l) : loop(l), bus(l), me(bus, "Radio") {
        me.look("state", [this](const json&, const Caller&) { return state; });
        me.look("stopped", [](const json&, const Caller&) { return json(); });
        me.look("chip", [this](const json&, const Caller&) { return json{{"answering", answering}}; });
        me.look("meter", [this](const json&, const Caller&) { return meter(); });
        me.listen("borrow", [this](const json& a, const Caller& c) -> json {
            called("borrow", a);
            if (!state["borrowed"].is_null()) throw Refused("Something else is using the radio.");
            borrower = me.when_gone(c, [this] {
                stop("The program that was sending has stopped.");
                give_back();
            });
            own = state;
            state["borrowed"] = {{"by", "antenna"}, {"why", a["why"]}};
            tell();
            return nullptr;
        });
        me.listen("give_back", [this](const json& a, const Caller&) -> json {
            called("give_back", a);
            give_back();
            return nullptr;
        });
        me.listen("receive", [this](const json& a, const Caller&) -> json {
            called("receive", a);
            if (on_air()) relays_under_power = true;
            atu = a.value("radio.atu", atu);
            return nullptr;
        });
        me.listen("tune", [this](const json& a, const Caller&) -> json {
            called("tune", a);
            if (state["borrowed"].is_null()) throw Refused("Somebody took the radio back.");
            if (on_air()) moved_on_air = true;
            if (!moves) return nullptr;
            state.update(a);
            state["send_hz"] = a["hz"];
            tell();
            return nullptr;
        });
        me.send("start", [this](const json& a, const Caller& c) -> json {
            called("start", a);
            if (state["can_send"].is_string()) throw Refused(state["can_send"].get<std::string>());
            if (!state["sending"].is_null()) throw Refused("The radio is already sending.");
            sender = me.when_gone(c, [this] { stop("The program that was sending has stopped."); });
            start(a.at("hold_ms").get<int>());
            return {{"id", id}};
        });
        me.send("hold", [this](const json& a, const Caller&) -> json {
            if (a.at("id") != id || state["sending"].is_null()) throw Refused("That isn't on the air.");
            ++holds;
            renew();
            return nullptr;
        });
        me.send("stop", [this](const json& a, const Caller&) -> json {
            called("stop", a);
            if (a.at("id") == id) stop("");
            return nullptr;
        });
        says = loop.every(Millis(4), [this] {
            if (on_air() && measures) me.changed("meter", meter());
        });
    }
    ~PretendRadio() {
        for (Loop::Id t : {limit, coming, going, says}) loop.cancel(t);
    }

    void begin() { take_name(loop, bus, me, "Radio"); }
    bool on_air() const { return state["on_air"].get<bool>(); }
    json meter() {
        if (!on_air()) return {{"s", -90}, {"watts", nullptr}, {"swr", nullptr}};
        const int64_t hz = state["hz"];
        if (measured.empty() || measured.back() != hz) measured.push_back(hz);
        const double swr = antenna(hz);
        if (swr <= 0) return {{"watts", 0.0}, {"swr", nullptr}};
        return {{"watts", watts}, {"swr", swr}};
    }

    void start(int hold_ms) {
        hold = hold_ms;
        if (quiet) shortest_rest = std::min<Steady::duration>(shortest_rest, Steady::now() - *quiet);
        ++id;
        state["sending"] = {{"id", id}, {"why", "antenna"}, {"by", "antenna"}, {"name", nullptr}};
        tell();
        renew();
        coming = loop.after(Millis(comes_on_ms), [this] {
            coming = 0;
            state["on_air"] = true;
            places.push_back(state["hz"]);
            tell();
        });
    }
    void renew() {
        loop.cancel(limit);
        limit = loop.after(Millis(hold), [this] {
            limit = 0;
            ran_out = true;
            stop("The connection dropped, so the radio stopped.");
        });
    }
    // Empty for who began it, as they know why.
    void stop(const std::string& why) {
        loop.cancel(std::exchange(limit, 0));
        loop.cancel(std::exchange(coming, 0));
        if (state["sending"].is_null()) return;
        off = Steady::now();
        if (!why.empty()) me.changed("stopped", {{"id", id}, {"name", nullptr}, {"why", why}});
        state["sending"] = nullptr;
        // The chip's flag goes a moment later.
        if (on_air())
            going = loop.after(Millis(20), [this] {
                going = 0;
                quiet = Steady::now();
                state["on_air"] = false;
                tell();
            });
        tell();
    }
    void give_back() {
        if (state["borrowed"].is_null()) return;
        borrower.reset();
        atu = own_atu;
        for (const char* name : {"hz", "send_hz", "mode", "borrowed"}) state[name] = own[name];
        tell();
    }
    void set(const json& changes) {
        state.update(changes);
        tell();
    }
    void tell() { me.changed("state", state); }

    void called(const std::string& action, const json& args) {
        calls.push_back({action, args});
        if (const auto f = just_then.find(action); f != just_then.end()) f->second();
        if (const auto no = refuses.find(action); no != refuses.end()) throw Refused(no->second);
    }
    int count(const std::string& action) const {
        int n = 0;
        for (const auto& [name, args] : calls) n += name == action;
        return n;
    }
    json last(const std::string& action) const {
        for (auto c = calls.rbegin(); c != calls.rend(); ++c)
            if (c->first == action) return c->second;
        return nullptr;
    }

    Loop& loop;
    Bus bus;
    Service me;
    AnAntenna antenna = always(1.1);
    double watts = 1;
    bool own_atu = true, atu = true;
    json state{{"hz", 14'200'000},   {"send_hz", 14'200'000}, {"mode", "usb"},       {"on_air", false},
               {"sending", nullptr}, {"can_send", nullptr},   {"borrowed", nullptr}, {"control", nullptr}};
    std::map<std::string, std::string> refuses;  // action: what it says
    bool answering = true, measures = true, moves = true;
    std::map<std::string, std::function<void()>> just_then;  // action: what happens before its answer
    int comes_on_ms = 15;

    std::vector<std::pair<std::string, json>> calls;
    std::vector<int64_t> places;    // where a signal began
    std::vector<int64_t> measured;  // and everywhere it has been
    Steady::time_point off;
    std::optional<Steady::time_point> quiet;                 // since when nothing is on the air
    Steady::duration shortest_rest = std::chrono::hours(1);  // between two signals
    int hold = 0, id = 0, holds = 0;
    bool ran_out = false, moved_on_air = false, relays_under_power = false;

private:
    json own;
    Bus::Watch borrower, sender;
    Loop::Id limit = 0, coming = 0, going = 0, says = 0;
};

struct PretendSettings {
    explicit PretendSettings(Loop& l) : loop(l), bus(l), me(bus, "Settings") {
        me.look("settings", [this](const json&, const Caller&) { return values; });
        me.look("kept",
                [this](const json& a, const Caller&) { return a.at("name") == "antenna" ? kept : json(); });
        me.change("keep", [this](const json& a, const Caller&) -> json {
            CHECK_EQ(a.at("name"), "antenna");
            kept = a.at("value");
            ++keeps;
            return nullptr;
        });
    }
    void begin() { take_name(loop, bus, me, "Settings"); }
    void set(const json& changes) {
        values.update(changes);
        me.changed("settings", changes);
    }

    Loop& loop;
    Bus bus;
    Service me;
    json values{{"me.grid", "IO91WM"},
                {"transmit.rx_only", false},
                {"transmit.allowed", "ham"},
                {"transmit.max_watts", 8.0},
                {"transverter.1.on", false},
                {"transverter.1.from_hz", 144'000'000},
                {"transverter.1.to_hz", 148'000'000},
                {"transverter.1.shift_hz", 116'000'000}};
    json kept;
    int keeps = 0;
};

// Who presses. The name on D-Bus says who it is.
struct Person {
    explicit Person(Loop& l, const std::string& name)
        : loop(l), bus(l), me(bus, name), antenna(bus, "Antenna") {
        take_name(loop, bus, me, name);
    }
    // Empty when it was done, else the sentence it was refused with.
    std::string ask(Door door, const std::string& action, const json& args) {
        std::optional<Answer> answer;
        const auto take = [&](const Answer& a) { answer = a; };
        if (door == Door::look) antenna.look(action, args, take);
        if (door == Door::change) antenna.change(action, args, take);
        if (door == Door::send) antenna.send(action, args, take);
        if (!CHECK(wait_for(loop, 6000, [&] { return answer.has_value(); }))) return "no answer";
        value = answer->value;
        return answer->ok ? "" : answer->error;
    }
    std::string change(const std::string& action, const json& args = json::object()) {
        return ask(Door::change, action, args);
    }
    std::string send(const std::string& action, const json& args = json::object()) {
        return ask(Door::send, action, args);
    }
    json look(const std::string& what) {
        CHECK_EQ(ask(Door::look, what, json::object()), "");
        return value;
    }
    json state(const std::string& part) { return look("state").at(part); }

    Loop& loop;
    Bus bus;
    Service me;
    Client antenna;
    json value;
};
}  // namespace ox::antenna
