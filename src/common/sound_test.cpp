// Listener and Player, with a real PipeWire.
#include "sound.hpp"

#include <malloc.h>
#include <sched.h>

#include <atomic>
#include <optional>
#include <thread>

#include "check.hpp"
#include "log.hpp"
#include "until.hpp"

using namespace ox;

// With the memory checks on, what main() asks malloc for has to be said here.
extern "C" const char* __asan_default_options() {
    return "max_free_fill_size=65536";
}

// A stream may go at any moment, also just when PipeWire has a piece for it or says that its last sound is
// out.
static void gone_at_any_moment() {
    Loop loop;
    std::atomic<int> pieces = 0;
    for (int i = 0; i < 100; ++i) {
        std::optional<Listener> ear(std::in_place, "ox62.radio", 48000,
                                    Listener::Heard([&](std::span<const float>) { ++pieces; }));
        std::optional<Player> player(std::in_place, loop, "ox62.speaker", 48000,
                                     Player::all_of(std::vector<float>(960)));
        wait_for(loop, 30 + i * 7 % 60);
        player.reset();
        ear.reset();
    }
    CHECK(pieces > 100);
}

// The thread that fetches each next piece has 20 ms for it, also while FT8 is decoded on every core.
static void goes_before_other_work() {
    bool may = false;
    std::thread([&] {
        sched_param first{};
        first.sched_priority = 1;
        may = sched_setscheduler(0, SCHED_FIFO, &first) == 0;
    }).join();
    if (!may) return log_warning("Nothing may go first on this computer, so that wasn't tried");

    Loop loop;
    std::atomic<int> how = -1;
    Player player(loop, "ox62.speaker", 48000, [&](std::span<float>) {
        how = sched_getscheduler(0);
        return size_t{0};
    });
    CHECK(wait_for(loop, 5000, [&] { return how >= 0; }));
    CHECK_EQ(how.load(), SCHED_FIFO);
    CHECK_EQ(sched_getscheduler(0), SCHED_OTHER);  // and only that one
}

int main() {
    mallopt(M_PERTURB, 165);  // what is freed is overwritten, so whoever still looks at it crashes
    gone_at_any_moment();
    goes_before_other_work();
    return checks_failed();
}
