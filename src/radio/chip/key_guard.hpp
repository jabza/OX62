#pragma once
// Lets go of the Morse key when this whole program stands still. A pin stays as it is then, the chip goes on
// sending for as long as it's down, and no thread of ours is there to do anything about it. So it's a small
// program of its own that waits for news, and it also sees at once when this one dies.
#include <sys/types.h>

#include <chrono>

namespace ox::chip {
class KeyGuard {
public:
    // Without news for this long the key goes up. Whoever holds it down says so more often.
    static constexpr std::chrono::milliseconds patience{700}, news_every{200};

    // let_go lifts the key through the pins' connection, with nothing but system calls.
    using LetGo = void (*)(int pins);
    explicit KeyGuard(LetGo let_go);
    ~KeyGuard();
    KeyGuard(const KeyGuard&) = delete;
    KeyGuard& operator=(const KeyGuard&) = delete;

    // Before the key goes down, and while it stays there. False when nobody watches.
    bool down(int pins) const { return tell(pins); }
    void up() const { tell(-1); }

private:
    bool tell(int pins) const;

    int to_ = -1;
    pid_t pid_ = -1;
};
}  // namespace ox::chip
