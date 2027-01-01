#pragma once
// The whole service with a pretend radio, whose readers get the test's own sound as fast as they can take it.
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "common/paths.hpp"
#include "digital/digital.hpp"
#include "digital/pictures/pictures.hpp"
#include "digital/tests/pretend.hpp"
#include "made_sound.hpp"

namespace ox::digital {
// This part, whose readers the test can get at.
class Tap : public Part {
public:
    struct Heard : Reader {
        Heard(std::unique_ptr<Reader> r, Tap& t) : reader(std::move(r)), tap(t) { tap.now = this; }
        ~Heard() override {
            if (tap.now == this) tap.now = nullptr;
        }
        // What PipeWire brings doesn't count.
        void hear(const Sound&) override {}
        void moved() override { reader->moved(); }
        void talking_to(const std::string& call) override { reader->talking_to(call); }
        std::unique_ptr<Reader> reader;
        Tap& tap;
    };

    explicit Tap(Digital& digital) : part_(std::make_unique<Pictures>(digital)) { last = this; }
    std::vector<Mode> modes() override {
        std::vector<Mode> all = part_->modes();
        for (Mode& m : all)
            m.reader = [this, reader = m.reader](const Start& s) {
                return std::make_unique<Heard>(reader(s), *this);
            };
        return all;
    }
    void opened() override { part_->opened(); }
    void closed() override { part_->closed(); }
    void moved() override { part_->moved(); }
    void read(const Picture& p) override { part_->read(p); }

    static inline Tap* last = nullptr;  // the service that was begun last has it
    Heard* now = nullptr;

private:
    std::unique_ptr<Part> part_;
};

// In place of the one in part.cpp.
std::unique_ptr<Part> pictures_part(Digital& digital) {
    return std::make_unique<Tap>(digital);
}

struct Bench {
    Loop loop;
    PretendRadio radio{loop};
    PretendSettings settings{loop};
    Person display{loop, "Display"}, system{loop, "System"}, online{loop, "Activity"}, mcp{loop, "Mcp"};
    std::unique_ptr<Bus> bus;
    double time = 1'798'718'400;  // 31 December 2026, 12:00 UTC
    std::unique_ptr<Digital> digital;
    Tap* tap = nullptr;

    explicit Bench(double begins = 1'798'718'400) : time(begins) {
        std::filesystem::create_directories(paths::run(""));
        radio.me.start();
        start();
        settings.me.start();
        CHECK(wait_for(loop, 10'000, [&] { return there(); }));
    }
    // Or again, as after a crash.
    void start() {
        digital.reset();
        bus = std::make_unique<Bus>(loop);
        digital = std::make_unique<Digital>(*bus, Clock([this] { return time; }));
        tap = Tap::last;
    }
    bool there() {
        std::optional<bool> ok;
        display.digital->look("state", json::object(), [&](const Answer& a) { ok = a.ok; });
        wait_for(loop, 1000, [&] { return ok.has_value(); });
        return ok.value_or(false);
    }
    // The person opens a mode, and the radio is there.
    void open(const std::string& mode) {
        const int before = radio.count("receive");
        CHECK_EQ(display.listen("open", {{"mode", mode}}), "");
        CHECK(until([&] { return radio.count("receive") > before; }));
        wait_for(loop, 50);
    }
    // One part of what a Look says, or null.
    json part(const std::string& look, const std::string& name) {
        const json all = display.look(look);
        return all.is_object() ? all.value(name, json()) : json();
    }
    // The time goes on with the sound.
    void hear(const Samples& s) {
        size_t n = 0;
        in_pieces(s, time, [&](double t, std::span<const float> piece) {
            if (tap->now) tap->now->reader->hear({t, false, piece});
            if (++n % 50 == 0) wait_for(loop, 1);
        });
        time += static_cast<double>(s.size()) / rate;
    }
    template <class Fn>
    bool until(Fn fn, int ms = 10'000) {
        return wait_for(loop, ms, fn);
    }
};
}  // namespace ox::digital
