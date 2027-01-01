#pragma once
// Only for the tests of the real program: a chip that writes down what it is told, Settings and System beside
// it, and programs that ask it things.
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <fstream>
#include <thread>

#include "check.hpp"
#include "chip/fake_chip.hpp"
#include "common/bus.hpp"
#include "common/paths.hpp"

namespace ox::testing {
using namespace std::chrono_literals;
using chip::FakeChip;

constexpr uint32_t mic = 0x40000, linux_sound = 0x4000, tune = 0x2000, speaker_bit = 0x8;
constexpr uint32_t transmit_bits = mic | linux_sound | tune | 0x8000 | 0x80000;

// Whoever sends, and a page in control, has to say again and again that it's still there. The programs in
// these tests do that while the test waits for something.
inline std::vector<std::function<void()>> renewals;
inline void renew() {
    static auto next = FakeChip::Clock::now();
    if (FakeChip::Clock::now() < next) return;
    for (const auto& fn : std::vector(renewals)) fn();
    next = FakeChip::Clock::now() + 200ms;
}

// It was told to cut the radio's power.
inline bool power_cut(const FakeChip& chip) {
    for (const auto& e : chip.events())
        if (e.kind == 'W' && e.address == 0xfffe && e.data == std::vector<uint8_t>{0x09, 0x80}) return true;
    return false;
}

inline bool until(const std::function<bool()>& fn, Millis limit = 3000ms) {
    return FakeChip::until([&] { return renew(), fn(); }, limit);
}
// The chip's table of bands is only written 3 seconds after the last moment that it could have been sending.
constexpr Millis for_the_table = 6000ms;
inline void rest(Millis time) {
    const auto end = FakeChip::Clock::now() + time;
    while (renew(), FakeChip::Clock::now() < end)
        std::this_thread::sleep_until(std::min(end, FakeChip::Clock::now() + 20ms));
}
// Nobody says anything meanwhile, as when they all hang.
inline void hang(Millis time) {
    std::this_thread::sleep_for(time);
}

// What every setting is on a new radio, from the list itself, so a name written wrongly shows.
inline void starts(const json& entry, json& values) {
    if (entry.is_object() && entry.contains("name") && entry.contains("start"))
        values[entry["name"].get<std::string>()] = entry["start"];
    if (entry.is_structured())
        for (const json& inner : entry) starts(inner, values);
}

// Settings and System, on a thread of their own because Radio asks them while the test waits for Radio.
class Others {
public:
    // kept: what Settings has for Radio, besides where the dial is.
    Others(const json& changes, bool settings, bool with_system, const json& kept = json::object()) {
        place_.update(kept);
        std::ifstream file(OX62_SETTINGS);
        starts(json::parse(file), values_);
        if (!CHECK(values_.size() > 100)) return;
        CHECK_EQ(values_["transmit.rx_only"], true);  // a new radio only receives
        values_["transmit.rx_only"] = false;
        change(changes);
        std::atomic<bool> there = false;
        thread_ = std::thread([this, settings, with_system, &there] {
            Loop loop;
            Bus bus(loop);
            Service s(bus, "Settings"), system(bus, "System");
            s.look("settings", [this](const json&, const Caller&) {
                std::lock_guard lock(mutex_);
                return values_;
            });
            s.look("place", [this](const json&, const Caller&) {
                rest(place_takes);
                return place();
            });
            s.change("set", [this](const json& a, const Caller&) -> json {
                change(a);
                return nullptr;
            });
            s.change("place", [this](const json& a, const Caller&) -> json {
                std::lock_guard lock(mutex_);
                place_ = a;
                ++places;
                return nullptr;
            });
            system.look("versions", [this](const json&, const Caller&) -> json {
                return {{"radio_firmware", {{"unfinished", unfinished.load()}}}};
            });
            system.change("switch_off", [this](const json&, const Caller&) -> json {
                ++switched_off;
                return nullptr;
            });
            if (settings) s.start();
            if (with_system) system.start();
            there = true;
            while (!stop_) {
                sd_event_run(loop.raw(), 5000);
                json changed;
                {
                    std::lock_guard lock(mutex_);
                    changed = std::exchange(changed_, nullptr);
                }
                if (!changed.is_null()) s.changed("settings", changed);
            }
        });
        while (!there) rest(1ms);
    }
    ~Others() {
        stop_ = true;
        thread_.join();
    }
    void change(const json& changes) {
        std::lock_guard lock(mutex_);
        for (const auto& [name, value] : changes.items()) {
            CHECK(values_.contains(name));
            values_[name] = changed_[name] = value;
        }
    }
    json place() const {
        std::lock_guard lock(mutex_);
        return place_;
    }
    json value(const std::string& name) const {
        std::lock_guard lock(mutex_);
        return values_[name];
    }
    std::atomic<int> switched_off = 0, places = 0;
    std::atomic<bool> unfinished = false;  // the chip's firmware
    std::atomic<Millis> place_takes = 0ms;

private:
    mutable std::mutex mutex_;
    json values_ = json::object(), changed_;
    json place_ = {
        {"vfos",
         {{"A", {{"hz", 14'200'000}, {"mode", "usb"}}}, {"B", {{"hz", 7'100'000}, {"mode", "lsb"}}}}}};
    std::atomic<bool> stop_ = false;
    std::thread thread_;
};

class Program {
public:
    Program() { start(); }
    ~Program() { CHECK_EQ(end(SIGTERM), 0); }  // also what the memory checks say about it
    // What it writes goes to a file, when there is the name of one.
    void start(const std::string& log = "") {
        pid_ = ::fork();
        if (pid_ > 0) return;
        if (!log.empty()) ::dup2(::open(log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600), 2);
        ::execl(OX62_RADIO, "ox62-radio", nullptr);
        ::_exit(127);
    }
    int end(int signal) {
        if (pid_ <= 0) return 0;
        int status = 0;
        ::kill(pid_, signal);
        ::waitpid(pid_, &status, 0);
        pid_ = -1;
        return WIFEXITED(status) ? WEXITSTATUS(status) : 0;
    }

    // Every thread of it, as when Linux has nothing left for it.
    void freeze(bool on) const { ::kill(pid_, on ? SIGSTOP : SIGCONT); }

private:
    pid_t pid_ = -1;
};

// One of the other programs. The name it has on D-Bus says who it is.
struct App {
    Loop loop;
    Bus bus{loop};
    Service me;
    Client radio{bus, "Radio"};
    uint64_t sending = 0;  // what it holds
    bool in_control = false;
    explicit App(const std::string& name) : me(bus, name) {
        me.start();
        renewals.emplace_back([this] {
            if (sending && !radio.wait(Door::send, "hold", {{"id", sending}}).ok) sending = 0;
            if (in_control) in_control = radio.wait(Door::listen, "hold_control").ok;
        });
        renewal_ = renewals.size();
    }
    ~App() {
        renewals[renewal_ - 1] = [] {};
    }

    json look(const std::string& what) { return radio.wait(Door::look, what).value; }
    json state(const std::string& part) {
        const json s = look("state");
        return s.is_object() ? s.value(part, json()) : json("no answer");
    }
    bool listen(const std::string& action, const json& args = json::object()) {
        const bool ok = radio.wait(Door::listen, action, args).ok;
        if (ok && action == "take_control") in_control = !args.contains("hold_ms");
        return ok;
    }
    Answer send(const std::string& action, const json& args = json::object()) {
        const Answer a = radio.wait(Door::send, action, args);
        const bool began = a.ok && a.value.is_object() && a.value.contains("id");
        if (began && !args.contains("hold_ms")) sending = a.value["id"];
        return a;
    }
    // The transmission's number, or 0 when it was refused, which always comes with a reason. With hold_ms the
    // test says itself that it goes on.
    uint64_t start(const json& args) {
        const Answer a = send("start", args);
        if (!a.ok) CHECK(a.error.size() > 10);
        if (!a.ok && std::getenv("SAY")) std::fprintf(stderr, "refused: %s\n", a.error.c_str());
        return a.ok ? a.value["id"].get<uint64_t>() : 0;
    }
    uint64_t start(const char* why, const char* sound) { return start({{"why", why}, {"sound", sound}}); }
    bool may() { return state("can_send").is_null(); }

private:
    size_t renewal_ = 0;
};

struct Bench {
    FakeChip chip;
    Others others;
    Program radio;
    App display{"Display"};

    // On the pretend radio's 14.2 MHz, where everything is allowed.
    explicit Bench(const json& settings = json::object(), bool with_settings = true, bool with_system = true,
                   const json& place = json::object())
        : chip((::setenv("OX62_CHIP", ("unix:" + paths::run("chip/chip")).c_str(), 1),
                ::setenv("OX62_STREAM", paths::run("chip/stream").c_str(), 1), paths::run("chip"))),
          others(settings, with_settings, with_system, place) {
        CHECK(until([this] { return !display.look("state").is_null(); }, 8000ms));
        if (with_settings && !settings.value("transmit.rx_only", false))
            CHECK(until([this] { return display.may(); }, for_the_table));
    }

    uint32_t pressed() const { return chip.word(12) & transmit_bits; }
    double watts() const { return (chip.word(15) >> 8) / 10.0; }
    bool quiet() const { return !pressed() && !chip.key_down(); }
    // Whether anything ever pressed something, however short, since this many events ago.
    bool ever_pressed(size_t from = 0) const {
        const auto events = chip.events();
        for (size_t i = from; i < events.size(); ++i) {
            const auto& e = events[i];
            if (e.kind == 'G' && e.address == 203 && !e.data[0]) return true;
            if (e.kind != 'W' || (e.address != 48 && !(e.address == 0 && e.data.size() == 216))) continue;
            const size_t at = e.address ? 0 : 48;
            if ((e.data[at] | e.data[at + 1] << 8 | e.data[at + 2] << 16) & static_cast<int>(transmit_bits))
                return true;
        }
        return false;
    }
    void set(const json& settings) { others.change(settings); }
};
}  // namespace ox::testing
