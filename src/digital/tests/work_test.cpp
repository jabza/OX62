// Threads and programs for the slow work: they never keep the loop waiting, and what they do ends with them.
#include <signal.h>

#include <atomic>
#include <cstdio>
#include <fstream>

#include "check.hpp"
#include "digital/child.hpp"
#include "digital/worker.hpp"
#include "until.hpp"

using namespace ox;
using namespace ox::digital;
using Steady = std::chrono::steady_clock;

namespace {
void a_thread() {
    Loop loop;
    std::vector<int> done;
    Worker worker(loop);
    const auto began = Steady::now();
    for (int i = 0; i < 5; ++i)
        worker.work([&, i] {
            std::this_thread::sleep_for(Millis(20));
            worker.tell([&, i] { done.push_back(i); });
        });
    CHECK(Steady::now() - began < Millis(15));  // work() doesn't wait
    CHECK(worker.waiting() >= 3);
    CHECK(wait_for(loop, 3000, [&] { return done.size() == 5; }));
    CHECK(done == (std::vector<int>{0, 1, 2, 3, 4}));
}

// A processor that can't keep up: a minute of sound waits at most, and what comes after the hole begins anew.
void more_sound_than_it_can_read() {
    Loop loop;
    std::atomic<bool> busy = true;
    std::atomic<int> read = 0, begun = 0;
    Worker worker(loop);
    const auto hear = [&](int pieces) {
        for (int i = 0; i < pieces; ++i) worker.hear([&] { ++read; }, [&] { worker.work([&] { ++begun; }); });
    };
    worker.work([&] {
        while (busy && !worker.ending()) std::this_thread::sleep_for(Millis(1));
    });
    hear(10'000);
    CHECK(worker.waiting() <= 3001);
    CHECK_EQ(begun.load(), 0);
    busy = false;
    CHECK(wait_for(loop, 3000, [&] { return worker.waiting() == 0 && read >= 2999; }));
    CHECK(read <= 3001);
    hear(1);
    CHECK(wait_for(loop, 3000, [&] { return begun == 1; }));
    const int before = read;
    hear(100);
    CHECK(wait_for(loop, 3000, [&] { return read >= before + 100; }));
    CHECK_EQ(begun.load(), 1);
}

// Whoever closes a mode doesn't wait for what it had still to do, and nothing of it arrives afterwards.
void a_thread_that_ends() {
    Loop loop;
    std::atomic<int> ran = 0;
    int told = 0;
    {
        Worker worker(loop);
        for (int i = 0; i < 100; ++i)
            worker.work([&] {
                ++ran;
                worker.tell([&] { ++told; });
                while (!worker.ending()) std::this_thread::sleep_for(Millis(1));
            });
        std::this_thread::sleep_for(Millis(30));
    }
    CHECK_EQ(ran.load(), 1);
    wait_for(loop, 50);
    CHECK_EQ(told, 0);
}

struct Talk {
    std::string said, ended;
    Child::Said on_said = [this](std::span<const char> s) { said.append(s.data(), s.size()); };
    Child::Ended on_ended = [this](const std::string& how) { ended = how; };
};

void a_program() {
    Loop loop;
    Talk t;
    Child child(loop, {"/bin/cat"}, {}, t.on_said, t.on_ended);
    // More than a pipe holds, so part of it has to wait, and we don't.
    const std::string much(3'000'000, 'x');
    child.write(much);
    CHECK(child.waiting() > 0);
    CHECK(wait_for(loop, 5000, [&] { return t.said.size() == much.size(); }));
    CHECK_EQ(child.waiting(), 0u);
    child.write(std::string("end"));
    child.no_more();
    CHECK(wait_for(loop, 5000, [&] { return !t.ended.empty(); }));
    CHECK_EQ(t.ended, "it ended with 0");
    CHECK(t.said.ends_with("xend"));
}

void its_environment_and_its_last_words() {
    Loop loop;
    Talk t;
    Child child(loop, {"/bin/sh", "-c", "echo $FROM_US; exit 3"}, {"FROM_US=yes"}, t.on_said, t.on_ended);
    CHECK(wait_for(loop, 5000, [&] { return !t.ended.empty(); }));
    CHECK_EQ(t.said, "yes\n");
    CHECK_EQ(t.ended, "it ended with 3");
    child.write(std::string(100'000, 'x'));  // there is nobody to read it
    child.write(std::string("x"));
}

void one_that_crashes() {
    Loop loop;
    Talk t;
    std::unique_ptr<Child> child;
    child = std::make_unique<Child>(loop, std::vector<std::string>{"/bin/sh", "-c", "kill -SEGV $$"},
                                    std::vector<std::string>{}, t.on_said, [&](const std::string& how) {
                                        t.ended = how;
                                        child.reset();  // as a reader does that starts it again
                                    });
    CHECK(wait_for(loop, 5000, [&] { return !t.ended.empty(); }));
    CHECK_EQ(t.ended, "it was stopped by signal 11");
    bool thrown = false;
    try {
        Child none(loop, {"/no/such/program"}, {}, t.on_said, t.on_ended);
    } catch (const std::exception&) {
        thrown = true;
    }
    CHECK(thrown);
}

// Destroying it kills it at once, even one that listens to nobody.
void one_that_hangs() {
    Loop loop;
    Talk t;
    auto child = std::make_unique<Child>(
        loop,
        std::vector<std::string>{"/bin/sh", "-c", "trap '' TERM; echo $$; while :; do sleep 0.05; done"},
        std::vector<std::string>{}, t.on_said, t.on_ended);
    CHECK(wait_for(loop, 5000, [&] { return t.said.ends_with("\n"); }));
    const pid_t pid = std::stoi(t.said);
    CHECK_EQ(kill(pid, 0), 0);
    const auto began = Steady::now();
    child.reset();
    CHECK(Steady::now() - began < Millis(500));
    CHECK(kill(pid, 0) != 0);
    CHECK_EQ(t.ended, "");
}
}  // namespace

int main() {
    a_thread();
    more_sound_than_it_can_read();
    a_thread_that_ends();
    a_program();
    its_environment_and_its_last_words();
    one_that_crashes();
    one_that_hangs();
    return checks_failed();
}
