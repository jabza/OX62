#pragma once
// The other services as far as Digital needs them, all on the test's own loop. The radio here keeps the rules
// that Digital counts on (docs/services.md): it stops when nobody renews, and it tells everybody.
#include <chrono>
#include <string>
#include <utility>
#include <vector>

#include "check.hpp"
#include "common/bus.hpp"
#include "until.hpp"

namespace ox::digital {
using Steady = std::chrono::steady_clock;

struct PretendRadio {
    explicit PretendRadio(Loop& l) : loop(l), bus(l), me(bus, "Radio") {
        me.look("state", [this](const json&, const Caller&) { return state; });
        for (const char* action : {"tune", "filter", "receive", "borrow", "give_back"})
            me.listen(action, [this, action = std::string(action)](const json& a, const Caller&) -> json {
                called(action, a);
                if (action == "tune") state.update(a);
                if (action == "borrow") state["borrowed"] = {{"by", "digital"}, {"why", a["why"]}};
                if (action == "give_back") state["borrowed"] = nullptr;
                tell();
                return nullptr;
            });
        me.send("start", [this](const json& a, const Caller&) -> json {
            called("start", a);
            if (state["can_send"].is_string()) throw Refused(state["can_send"].get<std::string>());
            if (!state["sending"].is_null()) throw Refused("Something else is sending.");
            start(a.at("hold_ms").get<int>());
            return {{"id", id}};
        });
        me.send("hold", [this](const json& a, const Caller&) -> json {
            if (a.at("id") != id || state["sending"].is_null()) throw Refused("That isn't on the air.");
            holds.push_back(Steady::now());
            renew();
            return nullptr;
        });
        me.send("stop", [this](const json& a, const Caller&) -> json {
            called("stop", a);
            if (a.at("id") == id) stop("stopped by whoever began");
            return nullptr;
        });
    }
    ~PretendRadio() {
        for (Loop::Id t : {limit, coming}) loop.cancel(t);
    }

    void start(int hold) {
        hold_ms = hold;
        ++id;
        state["sending"] = {{"id", id}, {"why", "digital"}, {"by", "digital"}, {"name", nullptr}};
        tell();
        renew();
        coming = loop.after(Millis(comes_on_ms), [this] {
            coming = 0;
            state["on_air"] = true;
            on = Steady::now();
            tell();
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
        loop.cancel(std::exchange(limit, 0));
        loop.cancel(std::exchange(coming, 0));
        if (state["sending"].is_null()) return;
        off = Steady::now();
        me.changed("stopped", {{"id", id}, {"name", nullptr}, {"why", why}});
        state["sending"] = nullptr;
        state["on_air"] = false;
        tell();
    }
    void set(const json& changes) {
        state.update(changes);
        tell();
    }
    void tell() { me.changed("state", state); }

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
    Bus bus;
    Service me;
    json state{{"hz", 14'200'000},    {"mode", "usb"},       {"on_air", false},   {"sending", nullptr},
               {"can_send", nullptr}, {"borrowed", nullptr}, {"control", nullptr}};
    std::map<std::string, std::string> refuses;  // action: what it says
    std::vector<std::pair<std::string, json>> calls;
    std::vector<Steady::time_point> holds;
    Steady::time_point on, off;
    int comes_on_ms = 60, hold_ms = 0, id = 0;
    bool ran_out = false;
    Loop::Id limit = 0, coming = 0;
};

struct PretendSettings {
    explicit PretendSettings(Loop& loop) : bus(loop), me(bus, "Settings") {
        me.look("settings", [this](const json&, const Caller&) { return values; });
        me.look("kept",
                [this](const json& a, const Caller&) { return a.at("name") == "digital" ? kept : json(); });
        me.change("keep", [this](const json& a, const Caller&) -> json {
            CHECK_EQ(a.at("name"), "digital");
            kept = a.at("value");
            ++keeps;
            return nullptr;
        });
    }
    void set(const json& changes) {
        values.update(changes);
        me.changed("settings", changes);
    }

    Bus bus;
    Service me;
    json values{{"me.call", "Q0ABC"},
                {"me.ending", ""},
                {"me.grid", "IO91WM"},
                {"me.name", ""},
                {"transmit.digital_max_watts", 5.0}};
    json kept;
    int keeps = 0;
};

// Who presses. The name on D-Bus says who it is.
struct Person {
    explicit Person(Loop& l, const std::string& name) : loop(l), bus(l), me(bus, name) {
        digital = std::make_unique<Client>(bus, "Digital");
        me.change("tell", [this](const json& a, const Caller&) -> json {
            told.push_back(a.at("text"));
            return nullptr;
        });
        me.start();
    }
    // Empty when it was done, else the sentence it was refused with.
    std::string ask(Door door, const std::string& action, const json& args = json::object()) {
        std::optional<Answer> answer;
        const auto take = [&](const Answer& a) { answer = a; };
        switch (door) {
            case Door::look:
                digital->look(action, args, take);
                break;
            case Door::listen:
                digital->listen(action, args, take);
                break;
            case Door::change:
                digital->change(action, args, take);
                break;
            case Door::send:
                digital->send(action, args, take);
                break;
        }
        if (!CHECK(wait_for(loop, 6000, [&] { return answer.has_value(); }))) return "no answer";
        value = answer->value;
        return answer->ok ? "" : answer->error;
    }
    std::string listen(const std::string& action, const json& args = json::object()) {
        return ask(Door::listen, action, args);
    }
    std::string send(const std::string& action, const json& args = json::object()) {
        return ask(Door::send, action, args);
    }
    json look(const std::string& what, const json& args = json::object()) {
        CHECK_EQ(ask(Door::look, what, args), "");
        return value;
    }
    json state(const std::string& part) { return look("state").at(part); }

    Loop& loop;
    Bus bus;
    Service me;
    std::unique_ptr<Client> digital;
    std::vector<std::string> told;
    json value;
};
}  // namespace ox::digital
