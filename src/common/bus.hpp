#pragma once
// How the services talk to each other.
//
// Every service has a name on D-Bus, org.ox62.NAME, and up to four doors. Which door an action is behind
// decides who can use it, and D-Bus itself enforces that (system/org.ox62.conf). Who may ask whom is a table
// in docs/services.md, and what D-Bus can't see is in who.hpp.
//
//   Look    read something, or be told when it changes
//   Listen  anything about receiving
//   Change  settings, deleting, approving, updating
//   Send    anything that can make the radio transmit
//
// What goes through a door is JSON, so the web page and MCP can use what the screen uses without
// translating it. Constant streams (the spectrum, live sound) don't come this way: see ring.hpp and PipeWire.
#include <systemd/sd-bus.h>

#include <functional>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <vector>

#include "loop.hpp"

namespace ox {
using json = nlohmann::json;

enum class Door { look, listen, change, send };

// "No", with a sentence a person can read. It reaches whoever asked as it is, so it may end up on the screen.
struct Refused : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Who is asking. The name disappears from D-Bus when that program ends, however it ends.
struct Caller {
    std::string name;  // D-Bus's own name for the connection, like ":1.42"
    std::string user;  // the Linux user it runs as, like "ox62-web"
};

class Bus {
public:
    explicit Bus(Loop& loop);  // the system bus, or the one in OX62_BUS (tests)
    ~Bus();
    Bus(const Bus&) = delete;
    Bus& operator=(const Bus&) = delete;

    Loop& loop() { return loop_; }
    sd_bus* raw() { return bus_; }

    // Calls fn with whether the name is on D-Bus now, and again each time it appears or goes.
    // It stops when the last copy of what this returns is gone.
    using Watch = std::shared_ptr<void>;
    [[nodiscard]] Watch on_presence(const std::string& name, std::function<void(bool)> fn);

    uint64_t patience_us = 20'000'000;  // for an answer. Less in the tests

private:
    Loop& loop_;
    sd_bus* bus_ = nullptr;
};

class Service {
public:
    using Handler = std::function<json(const json& args, const Caller& caller)>;

    Service(Bus& bus, std::string name);
    ~Service();

    void look(const std::string& what, Handler fn) { add(Door::look, what, std::move(fn)); }
    void listen(const std::string& action, Handler fn) { add(Door::listen, action, std::move(fn)); }
    void change(const std::string& action, Handler fn) { add(Door::change, action, std::move(fn)); }
    void send(const std::string& action, Handler fn) { add(Door::send, action, std::move(fn)); }

    // Tells everyone who is watching. For something big, like a list, leave the value out: those who follow
    // it ask for it again, and those who don't aren't sent it. Never put a password or a key in it.
    void changed(const std::string& what, const json& value = nullptr);

    // Takes the name and tells systemd that the service is ready. Call it once everything above is set up.
    void start();

    // Calls fn once when the caller's program ends, however it ends. Keep what it returns for as long as it
    // matters.
    [[nodiscard]] Bus::Watch when_gone(const Caller& caller, std::function<void()> fn);

    Bus& bus() { return bus_; }
    Loop& loop() { return bus_.loop(); }

private:
    static int on_call(sd_bus_message*, void*, sd_bus_error*) noexcept;
    void add(Door door, const std::string& what, Handler fn);
    const std::string& user(sd_bus_message* m);

    Bus& bus_;
    std::string name_, path_;
    std::map<std::pair<Door, std::string>, Handler> handlers_;
    std::map<std::string, std::string> users_;  // by D-Bus's name for the caller
};

struct Answer {
    bool ok = false;
    json value;            // when ok
    std::string error;     // a sentence, when not
    bool refused = false;  // it's a "no", and not that nobody answered
    bool late = false;     // it's there, and took too long
};

class Client {
public:
    using OnAnswer = std::function<void(const Answer&)>;

    Client(Bus& bus, std::string service);
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    // The answer comes later, on the loop. Without a function to call, a failure is only logged.
    void look(const std::string& what, const json& args, OnAnswer fn) {
        call(Door::look, what, args, std::move(fn));
    }
    void listen(const std::string& action, const json& args = json::object(), OnAnswer fn = {}) {
        call(Door::listen, action, args, std::move(fn));
    }
    void change(const std::string& action, const json& args = json::object(), OnAnswer fn = {}) {
        call(Door::change, action, args, std::move(fn));
    }
    void send(const std::string& action, const json& args = json::object(), OnAnswer fn = {}) {
        call(Door::send, action, args, std::move(fn));
    }

    // Waits for the answer. Only for programs that have nothing else to do, like the tests.
    Answer wait(Door door, const std::string& what, const json& args = json::object(),
                Millis limit = Millis(5000));

    // fn gets the value now, on every change, and again if the service restarts. What needs arguments has a
    // function that gives them, and ask() asks again when they are others than before. An answer that comes
    // after that to the question before isn't given to fn. When no answer comes in time, it's asked again.
    void follow(const std::string& what, std::function<void(const json&)> fn,
                std::function<json()> args = {});
    void ask(const std::string& what);
    void on_presence(std::function<void(bool)> fn) {
        watches_.push_back(bus_.on_presence("org.ox62." + name_, std::move(fn)));
    }

private:
    struct Pending;
    static int on_answer(sd_bus_message*, void*, sd_bus_error*) noexcept;
    static int on_changed(sd_bus_message*, void*, sd_bus_error*) noexcept;
    void call(Door door, const std::string& what, const json& args, OnAnswer fn);

    Bus& bus_;
    std::string name_;
    sd_bus_slot* changed_slot_ = nullptr;
    struct Follower {
        std::function<void(const json&)> fn;
        std::function<json()> args;
    };
    std::multimap<std::string, Follower> followers_;
    std::map<Pending*, std::unique_ptr<Pending>> pending_;
    std::map<std::string, Loop::Id> again_;  // what is asked again in a moment
    std::vector<Bus::Watch> watches_;
};
}  // namespace ox
