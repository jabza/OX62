// What src/common/sound.hpp promises, against a real PipeWire with a pretend sound card.
#include <malloc.h>

#include <atomic>
#include <thread>

#include "check.hpp"
#include "ears.hpp"
#include "wait.hpp"

using namespace ox;

// Everything played to ox62.send reaches the wire, as loud as it was, before done is called.
static void played_whole(int rate) {
    Loop loop;
    Ears wire(loop, "ox62.card"), speaker(loop, "ox62.speaker");
    const double seconds = 0.7;
    size_t at_done = 0;
    Player player(loop, "ox62.send", rate, Player::all_of(tone(1000, seconds, rate)),
                  [&] { at_done = wire.count(); });
    CHECK(wait_for(loop, 5000, [&] { return at_done; }));
    wait_for(loop, 200);
    const auto heard = wire.heard();
    const Loud loud = loud_part(heard);
    CHECK(std::abs(static_cast<double>(loud.length()) - seconds * ears_rate) < 0.002 * ears_rate);
    CHECK(loud.to <= at_done);
    CHECK(at_done - loud.to < ears_rate / 4);
    // The middle, because the rate change rounds off the ends. It has no gaps, or the level would be lower.
    const float level = level_of(std::span(heard).subspan(loud.from + 2400, 24000), 1000);
    CHECK(level > 0.49f && level < 0.51f);
    CHECK(loud_part(speaker.heard()).length() == 0);
}

// The speaker is on its own: without the Sound service nothing leads from it to the wire.
static void speaker_leads_nowhere() {
    Loop loop;
    Ears wire(loop, "ox62.card"), air(loop, "ox62.send"), speaker(loop, "ox62.speaker");
    bool done = false;
    Player player(loop, "ox62.speaker", 48000, Player::all_of(tone(1000, 0.3, 48000)), [&] { done = true; });
    CHECK(wait_for(loop, 5000, [&] { return done; }));
    CHECK(loud_part(speaker.heard()).length() > 14000);
    CHECK_EQ(loud_part(wire.heard()).length(), 0u);
    CHECK_EQ(loud_part(air.heard()).length(), 0u);
}

static void stops_at_once() {
    Loop loop;
    Ears wire(loop, "ox62.card");
    bool done = false;
    auto player = std::make_unique<Player>(loop, "ox62.send", 48000, Player::all_of(tone(1000, 5, 48000)),
                                           [&] { done = true; });
    CHECK(wait_for(loop, 3000, [&] { return loud_part(wire.heard()).length() > 9600; }));
    player.reset();
    const size_t at_stop = wire.count();
    wait_for(loop, 300);
    CHECK(loud_part(wire.heard()).to < at_stop + ears_rate / 10);
    CHECK(!done);
}

// Both kinds of samples, on both threads, and nothing lost when the one on the loop is slow now and then.
static void hears_everything() {
    Loop loop;
    const auto mine = std::this_thread::get_id();
    std::vector<float> on_loop;
    std::vector<int16_t> elsewhere;
    std::mutex mutex;
    bool right_threads = true;
    int pieces = 0;
    Listener a(
        "ox62.radio", 12000,
        [&](std::span<const float> s) {
            if (++pieces % 20 == 0) std::this_thread::sleep_for(Millis(100));
            right_threads &= std::this_thread::get_id() == mine;
            on_loop.insert(on_loop.end(), s.begin(), s.end());
        },
        &loop);
    Listener b("ox62.radio", 24000, [&](std::span<const int16_t> s) {
        std::lock_guard lock(mutex);
        right_threads &= std::this_thread::get_id() != mine;
        elsewhere.insert(elsewhere.end(), s.begin(), s.end());
    });
    const auto count = [&] {
        std::lock_guard lock(mutex);
        return std::min(on_loop.size(), elsewhere.size());
    };
    CHECK(wait_for(loop, 3000, [&] { return count() > 1000; }));
    bool done = false;
    Player receiver(loop, "pretend.receiver", 48000, Player::all_of(tone(700, 2, 48000)),
                    [&] { done = true; });
    CHECK(wait_for(loop, 5000, [&] { return done; }));
    wait_for(loop, 200);
    std::lock_guard lock(mutex);
    CHECK(right_threads);
    std::vector<float> b_float(elsewhere.begin(), elsewhere.end());
    for (float& x : b_float) x /= 32768;
    const Loud la = loud_part(on_loop), lb = loud_part(b_float);
    CHECK(std::abs(static_cast<int>(la.length()) - 24000) < 60);
    CHECK(std::abs(static_cast<int>(lb.length()) - 48000) < 120);
    const float in_a = level_of(std::span(on_loop).subspan(la.from + 600, 21600), 700, 12000);
    const float in_b = level_of(std::span(b_float).subspan(lb.from + 1200, 43200), 700, 24000);
    CHECK(in_a > 0.48f && in_a < 0.52f);
    CHECK(in_b > 0.48f && in_b < 0.52f);
}

// PipeWire is killed and started again. Whoever listened hears again, and what was playing goes on.
static void comes_back() {
    Loop loop;
    std::atomic<int> pieces = 0;
    std::atomic<float> loudest = 0;
    bool done = false;
    double at = 0;
    Listener listener("ox62.radio", 48000, [&](std::span<const float>) { ++pieces; });
    Listener radio("ox62.radio", 48000, [&](std::span<const float> s) {
        for (float x : s) loudest = std::max(loudest.load(), x);
    });
    Player player(loop, "pretend.receiver", 48000, [&](std::span<float> room) {
        for (float& x : room) x = static_cast<float>(0.3 * std::sin(at += 0.05));
        return done ? 0 : room.size();
    });
    CHECK(wait_for(loop, 3000, [&] { return pieces > 5 && loudest > 0.25f; }));
    private_pipewire("--stop");
    wait_for(loop, 700);
    pieces = 0;
    loudest = 0;
    wait_for(loop, 200);
    CHECK_EQ(pieces, 0);
    private_pipewire("--start");
    CHECK(wait_for(loop, 8000, [&] { return pieces > 5 && loudest > 0.25f; }));
}

// The end of a sound that PipeWire can't play any more still comes, or the radio would go on sending.
static void ends_without_pipewire() {
    Loop loop;
    bool done = false;
    Player player(loop, "ox62.send", 48000, Player::all_of(tone(1000, 0.5, 48000)), [&] { done = true; });
    wait_for(loop, 250);
    private_pipewire("--stop");
    wait_for(loop, 300);
    CHECK(!done);
    private_pipewire("--start");
    CHECK(wait_for(loop, 8000, [&] { return done; }));
}

// Sounds that are let go of just as they end, while PipeWire's own thread has other work. Then its word that
// all was played is still on the way, and may not look for a stream that is gone.
static void let_go_at_the_end() {
    Loop loop;
    std::atomic<int> pieces = 0;
    Listener slow("ox62.radio", 48000, [&](std::span<const float>) {
        ++pieces;
        std::this_thread::sleep_for(Millis(12));
    });
    CHECK(wait_for(loop, 3000, [&] { return pieces > 5; }));
    for (int i = 0; i < 40; ++i) {
        std::vector<std::unique_ptr<Player>> many;
        for (int k = 0; k < 12; ++k)
            many.push_back(std::make_unique<Player>(loop, "ox62.speaker", 48000,
                                                    Player::all_of(tone(500, 0.02, 48000)), [] {}));
        wait_for(loop, 40 + i * 7 % 40);
        many.clear();
    }
    // And it still works.
    bool done = false;
    Player last(loop, "ox62.speaker", 48000, Player::all_of(tone(500, 0.05, 48000)), [&] { done = true; });
    CHECK(wait_for(loop, 5000, [&] { return done; }));
}

int main() {
    // What is free has nonsense in it, so that whoever still uses it can't go on by luck.
    mallopt(M_PERTURB, 0xa5);
    let_go_at_the_end();
    played_whole(48000);
    played_whole(12000);
    speaker_leads_nowhere();
    stops_at_once();
    hears_everything();
    comes_back();
    ends_without_pipewire();
    return checks_failed();
}
