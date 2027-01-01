#pragma once
// The other services as far as Morse needs them, all on the test's own loop, and a band with one station on
// it. The radio keeps the rules that Morse counts on (docs/services.md), and its sound goes the way of the
// real one.
#include <cmath>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "check.hpp"
#include "common/bus.hpp"
#include "common/morse.hpp"
#include "common/paths.hpp"
#include "common/sound.hpp"
#include "morse/service.hpp"
#include "until.hpp"

namespace ox::morse {
using Steady = std::chrono::steady_clock;

// What the receiver gives: noise, a station, or the tone of your own key. PipeWire's thread asks for it.
class Band {
public:
    static constexpr int rate = 12'000;
    explicit Band(Loop& loop)
        : player_(loop, "pretend.receiver", rate,
                  Player::FillFor([this](std::span<float> room, Steady::time_point) {
                      fill(room);
                      return room.size();
                  })) {}

    // above_hz: how far over the dial the station is.
    void station(const std::string& text, double wpm, double above_hz) {
        std::lock_guard lock(mutex_);
        theirs_ = keyed(text, wpm);
        station_hz_ = dial_ + above_hz;
        theirs_at_ = 0;
    }
    void key(const std::string& text, double wpm) {
        std::lock_guard lock(mutex_);
        yours_ = keyed(text, wpm);
        yours_at_ = 0;
    }
    bool station_done() const {
        std::lock_guard lock(mutex_);
        return theirs_at_ >= theirs_.size();
    }
    bool key_done() const {
        std::lock_guard lock(mutex_);
        return yours_at_ >= yours_.size();
    }
    void dial(double hz) {
        std::lock_guard lock(mutex_);
        dial_ = hz;
    }
    void quiet(bool on) {  // the radio sends
        std::lock_guard lock(mutex_);
        quiet_ = on;
    }

private:
    static std::vector<bool> keyed(const std::string& text, double wpm) {
        std::vector<bool> all;
        for (const MorseStep& s : morse_steps(text, wpm)) {
            const auto samples = [](std::chrono::microseconds t) {
                return static_cast<size_t>(t.count() * rate / 1'000'000);
            };
            all.insert(all.end(), samples(s.down), true);
            all.insert(all.end(), samples(s.up), false);
        }
        return all;
    }
    void fill(std::span<float> room) {
        std::lock_guard lock(mutex_);
        for (float& x : room) {
            const bool own = yours_at_ < yours_.size(), there = theirs_at_ < theirs_.size();
            shape_ += 0.05f * (static_cast<float>(there && theirs_[theirs_at_]) - shape_);
            x = 0;
            ++n_;
            if (own) {  // at volume 30, as the chip has it
                const float level = 1.41f * std::pow(10.f, (-96.8f + 0.77f * 18) / 20);
                if (yours_[yours_at_++])
                    x = level *
                        static_cast<float>(std::sin(2 * M_PI * 600 * static_cast<double>(n_ % rate) / rate));
            } else if (!quiet_) {
                // The tone rises as the dial goes up.
                turn_ += 2 * M_PI * (600 + dial_ - station_hz_) / rate;
                x = 0.01f * noise_(dice_) + 0.2f * shape_ * static_cast<float>(std::sin(turn_));
            }
            if (there) ++theirs_at_;
        }
    }
    mutable std::mutex mutex_;
    std::mt19937 dice_{62};
    std::normal_distribution<float> noise_;
    std::vector<bool> theirs_, yours_;
    size_t theirs_at_ = 0, yours_at_ = 0;
    double dial_ = 0, station_hz_ = 0, turn_ = 0;
    float shape_ = 0;
    uint64_t n_ = 0;
    bool quiet_ = false;
    Player player_;
};

struct PretendRadio {
    explicit PretendRadio(Loop& l) : loop(l), band(l) {
        band.dial(hz());
        come();
    }
    ~PretendRadio() {
        for (Loop::Id t : {limit, keying, moving, making_safe}) loop.cancel(t);
    }
    // Radio falls over, and systemd starts it again. Nothing is lent any more then.
    void away() { me.reset(), bus.reset(); }
    void back() {
        state["borrowed"] = nullptr;
        state["tone_only"] = false;
        come();
        me->start();
    }
    void come() {
        bus = std::make_unique<Bus>(loop);
        me = std::make_unique<Service>(*bus, "Radio");
        offer();
    }
    void offer() {
        me->look("state", [this](const json&, const Caller&) { return state; });
        me->look("bands", [this](const json&, const Caller&) { return json{{"may_send", may_send}}; });
        me->look("meter", [this](const json&, const Caller&) { return json{{"hz", meter_hz}}; });
        me->look("stopped", [this](const json&, const Caller&) { return stopped; });
        me->look("morse", [this](const json&, const Caller&) {
            return state["sending"].is_null() || state["sending"]["id"].is_null()
                       ? json()
                       : json{{"text", text}, {"sent", text.substr(0, sent)}};
        });
        for (const char* action : {"tune", "receive", "borrow", "give_back"})
            me->listen(action, [this, action = std::string(action)](const json& a, const Caller& c) -> json {
                called(action, a);
                if (action == "tune") tune(a);
                if (action == "borrow") borrow(a, c);
                if (action == "give_back") give_back(a.value("stay", false));
                tell();
                return nullptr;
            });
        me->send("morse", [this](const json& a, const Caller&) -> json {
            called("morse", a);
            if (state["can_send"].is_string()) throw Refused(state["can_send"].get<std::string>());
            if (!state["sending"].is_null()) throw Refused("Something else is sending.");
            sent_while_moving |= meter_hz != hz();
            text = a.at("text").get<std::string>();
            hold_ms = a.at("hold_ms").get<int>();
            start();
            return {{"id", id}};
        });
        me->send("hold", [this](const json& a, const Caller&) -> json {
            if (a.at("id") != id || state["sending"].is_null()) throw Refused("That has already ended.");
            ++holds;
            renew();
            return nullptr;
        });
        me->send("stop", [this](const json& a, const Caller&) -> json {
            called("stop", a);
            if (a.at("id") == id) stop("");
            return nullptr;
        });
    }

    int64_t hz() const { return state["hz"].get<int64_t>(); }
    void tune(const json& a) {
        for (const char* what : {"hz", "mode"})
            if (a.contains(what)) state[what] = a[what];
        band.dial(static_cast<double>(hz()));
        loop.cancel(std::exchange(moving, 0));
        if (!moves) return;
        moving = loop.after(Millis(150), [this] { moving = 0, meter_hz = hz(); });
    }
    // Somebody turns the knob.
    void knob(int64_t to) { tune({{"hz", to}}), tell(); }
    void borrow(const json& a, const Caller& c) {
        if (!lends.empty()) throw Refused(lends);
        before = {{"hz", hz()}, {"mode", state["mode"]}};
        borrower = c.name;
        state["borrowed"] = {{"by", "morse"}, {"why", a["why"]}};
        if (!a.value("no_sending", false) || !gets_safe) return;
        making_safe = loop.after(Millis(100), [this] { making_safe = 0, state["tone_only"] = true, tell(); });
    }
    void give_back(bool stay) {
        state["borrowed"] = nullptr;
        state["tone_only"] = false;
        loop.cancel(std::exchange(making_safe, 0));
        if (!stay) tune(before);
    }

    void start() {
        ++id;
        sent = 0;
        state["sending"] = {{"id", id}, {"why", "morse"}, {"by", "morse"}, {"name", nullptr}};
        state["on_air"] = true;
        band.quiet(true);
        tell();
        renew();
        keying = loop.every(Millis(letter_ms), [this] {
            if (sent == text.size()) return stop("");
            ++sent;
            me->changed("morse");
        });
    }
    void renew() {
        loop.cancel(limit);
        limit = loop.after(Millis(hold_ms), [this] {
            limit = 0;
            ran_out = true;
            stop("The connection dropped, so the radio stopped.");
        });
    }
    void stop(const std::string& why) {
        for (Loop::Id* t : {&limit, &keying}) loop.cancel(std::exchange(*t, 0));
        if (state["sending"].is_null()) return;
        me->changed("morse");
        if (!why.empty()) me->changed("stopped", stopped = {{"id", id}, {"name", nullptr}, {"why", why}});
        sends_nothing();
    }
    // The chip's keyer with somebody's hand on the key. In a lesson it only makes the tone.
    void by_hand(const std::string& what, double wpm) {
        band.key(what, wpm);
        if (state["tone_only"]) {
            CHECK(wait_for(loop, 30'000, [&] { return band.key_done(); }));
            return;
        }
        state["sending"] = {{"id", nullptr}, {"why", "morse"}, {"by", "radio"}, {"name", nullptr}};
        state["on_air"] = true;
        tell();
        CHECK(wait_for(loop, 30'000, [&] { return band.key_done(); }));
        sends_nothing();
    }
    void sends_nothing() {
        state["sending"] = nullptr;
        state["on_air"] = false;
        band.quiet(false);
        tell();
    }
    void set(const json& changes) {
        state.update(changes);
        tell();
    }
    void tell() {
        if (me) me->changed("state", state);
    }

    void called(const std::string& action, const json& args) {
        calls.push_back({action, args});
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
    std::unique_ptr<Bus> bus;
    std::unique_ptr<Service> me;
    Band band;
    json state{{"hz", 14'020'000},   {"mode", "cw"},         {"band", "20m"},       {"on_air", false},
               {"sending", nullptr}, {"can_send", nullptr},  {"borrowed", nullptr}, {"control", nullptr},
               {"tone_only", false}, {"locked", false},      {"split", false},      {"rit_hz", 0},
               {"xit_hz", 0},        {"speaker", "receiver"}};
    json may_send = {{{"from_hz", 7'000'000}, {"to_hz", 7'200'000}},
                     {{"from_hz", 14'000'000}, {"to_hz", 14'350'000}}};
    int64_t meter_hz = 14'020'000;
    json stopped, before;
    std::map<std::string, std::string> refuses;  // action: what it says
    std::vector<std::pair<std::string, json>> calls;
    std::string lends, borrower, text;
    size_t sent = 0;
    int hold_ms = 0, id = 0, holds = 0, letter_ms = 30;
    bool moves = true, gets_safe = true, ran_out = false, sent_while_moving = false;
    Loop::Id limit = 0, keying = 0, moving = 0, making_safe = 0;
};

struct PretendSettings {
    explicit PretendSettings(Loop& loop) : bus(loop), me(bus, "Settings") {
        me.look("settings", [this](const json&, const Caller&) { return values; });
        me.look("kept",
                [this](const json& a, const Caller&) { return a.at("name") == "morse" ? kept : json(); });
        me.change("keep", [this](const json& a, const Caller&) -> json {
            CHECK_EQ(a.at("name"), "morse");
            kept = a.at("value");
            return nullptr;
        });
    }
    void set(const json& changes) {
        values.update(changes);
        me.changed("settings", changes);
    }
    Bus bus;
    Service me;
    json values{{"me.call", "Q0ABC"},       {"me.ending", ""},      {"me.grid", "IO91WM"},
                {"me.name", "Ada"},         {"morse.tone_hz", 600}, {"morse.wpm", 18},
                {"morse.tone_volume", 30},  {"morse.dash", 3.0},    {"transmit.watts", 5.0},
                {"transmit.max_watts", 8.0}};
    json kept;
};

// The Logbook, Stations and Sound's messages.
struct Others {
    explicit Others(Loop& loop)
        : bus(loop), logbook(bus, "Logbook"), stations(bus, "Stations"), sound(bus, "Sound") {
        logbook.look("contacts", [this](const json& a, const Caller&) {
            json rows = json::array();
            for (auto c = contacts.rbegin(); c != contacts.rend(); ++c)
                if (!a.contains("search") || (*c)["call"] == a["search"]) rows.push_back(*c);
            return json{{"total", rows.size()}, {"contacts", rows}};
        });
        logbook.look("worked", [](const json&, const Caller&) { return json::object(); });
        logbook.listen("heard_add", [this](const json& a, const Caller&) {
            for (const json& h : a) heard.push_back(h);
            return json(a.size());
        });
        logbook.change("contact_add", [this](const json& a, const Caller&) -> json {
            if (!refuses.empty()) throw Refused(refuses);
            json c = a;
            c["id"] = contacts.size() + 1;
            contacts.push_back(c);
            logbook.changed("contacts");
            return {{"id", c["id"]}};
        });
        logbook.change("contact_change", [this](const json& a, const Caller&) -> json {
            contacts.at(a.at("id").get<size_t>() - 1).update(a);
            return nullptr;
        });
        stations.look("country_of", [](const json& a, const Caller&) {
            json all = json::array();
            for (const json& call : a.at("calls"))
                all.push_back({{"call", call},
                               {"prefix", "Q9"},
                               {"name", "Testland"},
                               {"iso", "TL"},
                               {"continent", "EU"},
                               {"lat", 50.0},
                               {"lon", 10.0}});
            return all;
        });
        sound.look("messages", [this](const json&, const Caller&) { return messages; });
        for (Service* s : {&logbook, &stations, &sound}) s->start();
    }
    Bus bus;
    Service logbook, stations, sound;
    std::vector<json> contacts, heard;
    std::string refuses;
    json messages = {{{"n", 1}, {"name", "CQ"}, {"text", "CQ CQ DE {MY} K"}},
                     {{"n", 2}, {"name", "Answer"}, {"text", "{TO} DE {MY} {MY} K"}},
                     {{"n", 3}, {"name", "Report"}, {"text", "UR {RST} {RST} {TO} DE {MY} K"}},
                     {{"n", 4}, {"name", "73"}, {"text", "TU 73 {TO} DE {MY} E E"}},
                     {{"n", 5}, {"name", ""}, {"text", ""}}};
};

// Who presses. The name on D-Bus says who it is.
struct Person {
    Person(Loop& l, const std::string& name) : loop(l), bus(l), me(bus, name), morse(bus, "Morse") {
        me.start();
    }
    // Empty when it was done, else the sentence it was refused with.
    std::string ask(Door door, const std::string& action, const json& args = json::object()) {
        std::optional<Answer> answer;
        const auto take = [&](const Answer& a) { answer = a; };
        if (door == Door::look) morse.look(action, args, take);
        if (door == Door::listen) morse.listen(action, args, take);
        if (door == Door::change) morse.change(action, args, take);
        if (door == Door::send) morse.send(action, args, take);
        if (!CHECK(wait_for(loop, 6000, [&] { return answer.has_value(); }))) return "no answer";
        value = answer->value;
        return answer->ok ? "" : answer->error;
    }
    std::string listen(const std::string& action, const json& args = json::object()) {
        return ask(Door::listen, action, args);
    }
    std::string change(const std::string& action, const json& args = json::object()) {
        return ask(Door::change, action, args);
    }
    std::string send(const std::string& action, const json& args = json::object()) {
        return ask(Door::send, action, args);
    }
    json look(const std::string& what) {
        CHECK_EQ(ask(Door::look, what), "");
        return value;
    }
    Loop& loop;
    Bus bus;
    Service me;
    Client morse;
    json value;
};

struct Bench {
    Loop loop;
    PretendRadio radio{loop};
    PretendSettings settings{loop};
    Others others{loop};
    Person display{loop, "Display"};
    std::unique_ptr<Bus> bus;
    std::unique_ptr<Morse> morse;

    explicit Bench(const json& kept = nullptr) {
        settings.kept = kept;
        radio.me->start();
        settings.me.start();
        start();
    }
    void start() {
        bus = std::make_unique<Bus>(loop);
        morse = std::make_unique<Morse>(*bus);
        CHECK(until(5000, [&] {
            std::optional<bool> ok;
            display.morse.look("chat", json::object(), [&](const Answer& a) { ok = a.ok; });
            wait_for(loop, 1000, [&] { return ok.has_value(); });
            return ok.value_or(false);
        }));
        rest(200);  // what it asks the others for
    }
    void stop() { morse.reset(), bus.reset(); }

    bool until(int limit_ms, const std::function<bool()>& fn) { return wait_for(loop, limit_ms, fn); }
    void rest(int ms) { wait_for(loop, ms); }
    json look(const char* what, const char* part) { return display.look(what).at(part); }
    bool is(const char* what, const char* part, const json& want, int limit_ms = 3000) {
        const bool ok = until(limit_ms, [&] { return look(what, part) == want; });
        if (!ok)
            std::fprintf(stderr, "%s.%s is %s, not %s\n", what, part, look(what, part).dump().c_str(),
                         want.dump().c_str());
        return ok;
    }
    // The newest thing it told.
    std::string news() {
        const json n = display.look("news");
        return n.is_object() && n["text"].is_string() ? n["text"].get<std::string>() : "";
    }
    std::string lines(const char* what = "text") {
        std::string all;
        const json now = display.look(what);
        for (const json& l : now.at("lines"))
            all += (l["yours"].get<bool>() ? ">" : "") + l["text"].get<std::string>() + "|";
        return all;
    }
};

// Where paths::share() looks for the reader's numbers and the short words.
inline void lay_out_the_data(const char* narrow, const char* words) {
    namespace fs = std::filesystem;
    const fs::path to = paths::share("");
    fs::create_directories(to);
    fs::create_symlink(narrow, to / "morse-narrow.bin");
    fs::create_symlink(words, to / "morse-words.json");
}
}  // namespace ox::morse
