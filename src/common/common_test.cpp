#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <filesystem>
#include <thread>

#include "bus.hpp"
#include "check.hpp"
#include "help_test.hpp"
#include "paths.hpp"
#include "ring.hpp"
#include "until.hpp"
#include "who.hpp"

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
    when(
        loop, [&] { return ticks >= 3 && once && posted; },
        [&] { loop.after(Millis(30), [&] { loop.stop(); }); });  // time enough for one tick too many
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
    radio.look("times", [&](const json& a, const Caller&) -> json { return frequency * int(a.at("by")); });
    std::string who;
    radio.send("who", [&](const json&, const Caller& c) -> json { return who = c.user; });
    radio.send("talk", [&](const json&, const Caller&) -> json { throw std::runtime_error("inside"); });
    radio.start();

    Client client(there, "Test");
    std::vector<int> seen;
    client.follow("frequency", [&](const json& v) { seen.push_back(v); });
    std::vector<size_t> lengths;
    client.follow("list", [&](const json& v) { lengths.push_back(v.size()); });
    int by = 1;
    std::vector<int> times;
    client.follow("times", [&](const json& v) { times.push_back(v); }, [&] { return json{{"by", by}}; });
    Answer good, no, wrong, unknown, broken;
    const auto then = [&] {
        client.listen("tune", {{"frequency", 14'074'000}}, [&](const Answer& a) { good = a; });
        client.listen("tune", {{"frequency", 5}}, [&](const Answer& a) { no = a; });
        client.listen("tune", {{"wrong", 5}}, [&](const Answer& a) { wrong = a; });
        client.send("tune", {{"frequency", 1'000'000}}, [&](const Answer& a) { unknown = a; });
        client.send("who");
        list.push_back(3);
        radio.changed("list");
        client.send("talk", json::object(), [&](const Answer& a) { broken = a; });
        by = 2;
        client.ask("times");
        by = 3;  // before the answer to the other question: that one isn't wanted any more
        client.ask("times");
    };
    const auto at_last = [&] {
        radio.changed("times", "without arguments");
        when(loop, [&] { return times.size() >= 3; }, [&] { loop.after(Millis(50), [&] { loop.stop(); }); });
    };
    when(
        loop, [&] { return !seen.empty() && !lengths.empty() && !times.empty(); },
        [&] {
            then();
            when(
                loop, [&] { return !broken.error.empty() && lengths.size() >= 2 && times.size() >= 2; },
                at_last);
        });
    loop.run();
    CHECK(good.ok && good.value["frequency"] == 14'074'000);
    CHECK_EQ(no.error, "The radio starts at 0.1 MHz");
    CHECK(!wrong.ok && !unknown.ok && !broken.ok);
    CHECK_EQ(broken.error.find("inside"), std::string::npos);  // what went wrong inside is for the journal
    CHECK_EQ(frequency, 14'074'000);
    CHECK(!who.empty());
    CHECK((lengths == std::vector<size_t>{2, 3}));
    CHECK((seen == std::vector<int>{7'100'000, 14'074'000}));
    CHECK((times == std::vector<int>{7'100'000, 42'222'000, 42'222'000}));
}

// What somebody could send, by mistake or on purpose. Each gets an answer, and the service goes on.
static void odd_calls() {
    Loop loop;
    Bus here(loop), there(loop);
    Service radio(here, "Test");
    radio.listen("say", [&](const json& a, const Caller&) -> json { return a; });
    radio.listen("cut", [&](const json& a, const Caller&) -> json {
        throw Refused(a.at("name").get<std::string>().substr(0, 4) + " isn't there.");
    });
    radio.start();
    const std::string deep = std::string(300'000, '[') + std::string(300'000, ']');
    std::string many = "[1";
    while (many.size() < 400'000) many += ",[]";
    many += "]";
    std::vector<std::string> errors;
    for (const char* text : {"\u00e9", "{\u00e9}", "\"\u00e9", "[1", deep.c_str(), many.c_str()})
        sd_bus_call_method_async(
            there.raw(), nullptr, "org.ox62.Test", "/org/ox62/Test", "org.ox62.Listen1", "Do",
            [](sd_bus_message* m, void* data, sd_bus_error*) {
                const sd_bus_error* e = sd_bus_message_get_error(m);
                static_cast<std::vector<std::string>*>(data)->push_back(e ? e->name : "");
                return 0;
            },
            &errors, "ss", "say", text);
    Client client(there, "Test");
    Answer half, air, long_one, last;
    // Half a letter: from a name that was cut short, and from a decoder.
    client.listen("cut", {{"name", "Ren\u00e9e"}}, [&](const Answer& a) { half = a; });
    client.listen("say", {{"text", "ab\xe9 cd"}}, [&](const Answer& a) { air = a; });
    // Brackets in words don't count as deep, and thousands of rows take no time.
    const json much = {{"text", "\\\"" + std::string(100, '[')}, {"rows", json(20'000, json{{"a", 1}})}};
    client.listen("say", much, [&](const Answer& a) { long_one = a; });
    client.listen("say", {{"n", json::array({1, {{"a", 2}}})}}, [&](const Answer& a) {
        last = a;
        loop.stop();
    });
    loop.after(Millis(20'000), [&] { loop.stop(); });
    loop.run();
    CHECK((errors == std::vector<std::string>(6, SD_BUS_ERROR_INVALID_ARGS)));
    CHECK_EQ(half.error, "Ren\ufffd isn't there.");
    CHECK(air.ok && air.value["text"] == "ab\ufffd cd");
    CHECK(long_one.ok && long_one.value == much);
    CHECK(last.ok && last.value["n"][1]["a"] == 2);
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
    when(
        loop, [&] { return !watches.empty(); },
        [&] {
            CHECK_EQ(gone, 0);
            client.reset();
            there.reset();
        });
    loop.every(Millis(5), [&] {
        if (gone) loop.stop();
    });
    loop.after(Millis(20'000), [&] { loop.stop(); });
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

    // A writer that crashes doesn't say that it has gone. The next one does.
    const pid_t crashes = fork();
    if (!crashes) {
        RingWriter writer(path, 16, 8);
        writer.write(1, 7e6, 1e5, false, db.data());
        _exit(0);
    }
    waitpid(crashes, nullptr, 0);
    CHECK(reader.next().has_value());
    {
        RingWriter writer(path, 16, 8);
        writer.write(2, 7e6, 1e5, false, db.data());
        const auto line = reader.next();
        CHECK(line && line->time_us == 2);
    }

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
    const auto began = std::chrono::steady_clock::now();
    const auto passed = [&] { return std::chrono::steady_clock::now() - began; };
    while (passed() < Millis(300) || (lines <= 10 && passed() < Millis(20'000)))
        if (const auto line = reader.next()) {
            ++lines;
            for (float x : line->db) torn += x != static_cast<float>(line->centre_hz);
        }
    stop = true;
    t.join();
    CHECK(lines > 10);
    CHECK_EQ(torn, 0);
}

static void behind_it() {
    const Caller web{":1.1", "ox62-web"}, display{":1.2", "ox62-display"};
    CHECK(from_web(json::object(), web) && from_web(5, web) && from_web({{"user", ""}}, web));
    CHECK(from_web({{"user", "ox62-web"}}, display));
    CHECK(!from_web(json::object(), display) && !from_web("ox62-web", display));
    CHECK(!from_web({{"user", 5}}, display));
}

static void only_some() {
    const auto may = [](const std::string& user) {
        try {
            only_from({"ox62-web"}, {":1.1", user});
            return true;
        } catch (const Refused&) {
            return false;
        }
    };
    CHECK(may("ox62-web") && may("root"));
    CHECK(!may("ox62-mcp") && !may("ox62") && !may("ox62-webs"));
    CHECK(!may(""));  // when D-Bus couldn't say who it is

    not_from_mcp({":1.1", "ox62"});
    bool refused = false;
    try {
        not_from_mcp({":1.1", "ox62-mcp"});
    } catch (const Refused&) {
        refused = true;
    }
    CHECK(refused);
}

void settings_test();

// D-Bus goes away under a program that has questions open, asks more of them in the meantime and when it
// ends. It ends by itself, with a 1 for systemd, and doesn't crash.
static void without_dbus() {
    const std::string socket = paths::run("gone/bus");
    std::filesystem::create_directories(paths::run("gone"));
    const pid_t dbus = fork();
    if (!dbus) {
        execlp("dbus-daemon", "dbus-daemon", "--session", "--nofork",
               ("--address=unix:path=" + socket).c_str(), nullptr);
        _exit(127);
    }
    for (int i = 0; i < 300 && !std::filesystem::exists(socket); ++i) usleep(10'000);
    const pid_t program = fork();
    if (!program) {
        setenv("OX62_BUS", ("unix:path=" + socket).c_str(), 1);
        int code = 0;
        {
            Loop loop;
            Bus bus(loop);
            Service here(bus, "Test");
            here.look("slow", [](const json&, const Caller&) -> json { return 1; });
            here.start();
            struct Asks {  // as a screen does when it's closed
                Client& other;
                ~Asks() { other.listen("closed"); }
            };
            Client other(bus, "Other"), test(bus, "Test");
            Asks asks{other};
            std::vector<Bus::Watch> watches;
            std::vector<std::unique_ptr<Client>> more;
            other.follow("state", [](const json&) {});
            // Each answer asks again, also the one that says that D-Bus is gone.
            std::function<void()> again = [&] {
                test.look("slow", json::object(), [&](const Answer&) { again(); });
            };
            again();
            loop.every(Millis(1), [&] {
                other.change("anything");
                here.changed("slow", 2);
                watches.push_back(bus.on_presence("org.ox62.Other", [](bool) {}));
                more.push_back(std::make_unique<Client>(bus, "Other"));
                more.back()->follow("state", [](const json&) {});
            });
            code = loop.run();
        }
        _exit(code);
    }
    usleep(200'000);
    kill(dbus, SIGKILL);
    waitpid(dbus, nullptr, 0);
    int status = 0;
    for (int i = 0; i < 500 && waitpid(program, &status, WNOHANG) == 0; ++i) usleep(10'000);
    CHECK(WIFEXITED(status));
    CHECK_EQ(WEXITSTATUS(status), 1);
}

// A service that was too busy for the first question is asked again, or whoever follows it would know nothing
// until it changes.
static void too_busy_at_first() {
    Loop loop;
    Bus bus(loop), theirs(loop);
    bus.patience_us = 200'000;
    std::atomic<bool> busy = true;
    std::thread service([&] {
        Loop its_loop;
        Bus its_bus(its_loop);
        Service s(its_bus, "Busy");
        int asked = 0;
        s.look("state", [&](const json&, const Caller&) -> json {
            if (++asked == 1) std::this_thread::sleep_for(Millis(400));
            return asked;
        });
        s.start();
        its_loop.every(Millis(20), [&] {
            if (!busy) its_loop.stop();
        });
        its_loop.run();
    });
    int heard = 0;
    {
        Client client(bus, "Busy");
        client.follow("state", [&](const json& value) { heard = value; });
        CHECK(wait_for(loop, 5000, [&] { return heard >= 2; }));  // more often when this computer is busy
        // One that is dropped while it waits to ask again.
        Client dropped(bus, "Busy");
        bus.patience_us = 1;
        dropped.follow("state", [](const json&) {});
        wait_for(loop, 300);
    }
    wait_for(loop, 1200);
    busy = false;
    service.join();
}

int main() {
    without_dbus();
    too_busy_at_first();
    settings_test();
    timers();
    calls();
    only_some();
    behind_it();
    odd_calls();
    a_caller_that_ends();
    ring();
    return checks_failed();
}
