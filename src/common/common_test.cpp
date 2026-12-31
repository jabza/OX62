#include <atomic>
#include <thread>

#include "bus.hpp"
#include "check.hpp"
#include "paths.hpp"
#include "ring.hpp"

using namespace ox;

static void timers() {
    Loop loop;
    int ticks = 0, once = 0, posted = 0;
    Loop::Id t = 0;
    t = loop.every(Millis(5), [&] {
        if (++ticks == 3) loop.cancel(t);
    });
    loop.after(Millis(10), [&] { ++once; });
    std::thread other([&] { loop.post([&] { ++posted; }); });
    loop.after(Millis(60), [&] { loop.stop(); });
    loop.run();
    other.join();
    CHECK_EQ(ticks, 3);
    CHECK_EQ(once, 1);
    CHECK_EQ(posted, 1);
}

static void calls() {
    Loop loop;
    Bus here(loop), there(loop);
    Service radio(here, "Test");
    int frequency = 7'100'000;
    radio.look("frequency", [&](const json&, const Caller&) -> json { return frequency; });
    radio.listen("tune", [&](const json& a, const Caller&) -> json {
        const int f = a.at("frequency");
        if (f < 100'000) throw Refused("The radio starts at 0.1 MHz");
        frequency = f;
        radio.changed("frequency", f);
        return {{"frequency", f}};
    });
    json list = {1, 2};
    radio.look("list", [&](const json&, const Caller&) -> json { return list; });
    std::string who;
    radio.send("who", [&](const json&, const Caller& c) -> json { return who = c.user; });
    radio.send("talk", [&](const json&, const Caller&) -> json { throw std::runtime_error("inside"); });
    radio.start();

    Client client(there, "Test");
    std::vector<int> seen;
    client.follow("frequency", [&](const json& v) { seen.push_back(v); });
    std::vector<size_t> lengths;
    client.follow("list", [&](const json& v) { lengths.push_back(v.size()); });
    Answer good, no, wrong, unknown, broken;
    loop.after(Millis(50), [&] {
        client.listen("tune", {{"frequency", 14'074'000}}, [&](const Answer& a) { good = a; });
        client.listen("tune", {{"frequency", 5}}, [&](const Answer& a) { no = a; });
        client.listen("tune", {{"wrong", 5}}, [&](const Answer& a) { wrong = a; });
        client.send("tune", {{"frequency", 1'000'000}}, [&](const Answer& a) { unknown = a; });
        client.send("who");
        list.push_back(3);
        radio.changed("list");
        client.send("talk", json::object(), [&](const Answer& a) { broken = a; });
    });
    loop.after(Millis(200), [&] { loop.stop(); });
    loop.run();
    CHECK(good.ok && good.value["frequency"] == 14'074'000);
    CHECK_EQ(no.error, "The radio starts at 0.1 MHz");
    CHECK(!wrong.ok && !unknown.ok && !broken.ok);
    CHECK_EQ(broken.error.find("inside"), std::string::npos);  // what went wrong inside is for the journal
    CHECK_EQ(frequency, 14'074'000);
    CHECK(!who.empty());
    CHECK((lengths == std::vector<size_t>{2, 3}));
    CHECK((seen == std::vector<int>{7'100'000, 14'074'000}));
}

static void a_caller_that_ends() {
    Loop loop;
    Bus here(loop);
    auto there = std::make_unique<Bus>(loop);
    Service radio(here, "Test");
    std::vector<Bus::Watch> watches;
    int gone = 0;
    radio.listen("borrow", [&](const json&, const Caller& c) -> json {
        watches.push_back(radio.when_gone(c, [&] { ++gone; }));
        return true;
    });
    radio.start();
    auto client = std::make_unique<Client>(*there, "Test");
    client->listen("borrow");
    loop.after(Millis(60), [&] {
        CHECK_EQ(gone, 0);
        client.reset();
        there.reset();
    });
    loop.every(Millis(5), [&] {
        if (gone) loop.stop();
    });
    loop.after(Millis(1000), [&] { loop.stop(); });
    loop.run();
    CHECK_EQ(gone, 1);
}

static void ring() {
    const std::string path = paths::run("spectrum");
    RingReader reader(path);
    CHECK(!reader.next());
    std::vector<float> db(16);
    {
        RingWriter writer(path, 16, 8);
        CHECK(!reader.next());
        for (int i = 1; i <= 3; ++i) {
            db.assign(16, static_cast<float>(-i));
            writer.write(i, 7e6, 1e5, false, db.data());
        }
        for (int i = 1; i <= 3; ++i) {
            const auto line = reader.next();
            if (CHECK(line.has_value()))
                CHECK(line->number == static_cast<uint64_t>(i) && line->db[15] == -i);
        }
        CHECK(!reader.next());
        for (int i = 4; i <= 40; ++i) writer.write(i, 7e6, 1e5, false, db.data());
        const auto late = reader.next();
        CHECK(late && late->number > 30 && late->number <= 40);
        reader.skip_to_newest();
        const auto newest = reader.next();
        CHECK(newest && newest->number == 40);
    }
    CHECK(!reader.next());

    // A fast writer against a reader in another thread: every line must be whole.
    RingWriter writer(path, 512, 8);
    std::atomic<bool> stop = false;
    std::thread t([&] {
        std::vector<float> v(512);
        for (int i = 0; !stop; ++i) {
            v.assign(512, static_cast<float>(i));
            writer.write(i, i, 0, false, v.data());
        }
    });
    int lines = 0, torn = 0;
    const auto end = std::chrono::steady_clock::now() + Millis(300);
    while (std::chrono::steady_clock::now() < end)
        if (const auto line = reader.next()) {
            ++lines;
            for (float x : line->db) torn += x != static_cast<float>(line->centre_hz);
        }
    stop = true;
    t.join();
    CHECK(lines > 10);
    CHECK_EQ(torn, 0);
}

void settings_test();

int main() {
    settings_test();
    timers();
    calls();
    a_caller_that_ends();
    ring();
    return checks_failed();
}
