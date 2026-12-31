#pragma once
// What the tests of src/common share.
#include <chrono>
#include <functional>
#include <memory>

#include "loop.hpp"

namespace ox {
// Goes on as soon as this is so. A computer that is busy with something else can take seconds for what takes
// a radio a moment, so the limit is long; the checks say what was missing then.
inline void when(Loop& loop, std::function<bool()> so, std::function<void()> then) {
    const auto timer = std::make_shared<Loop::Id>();
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    *timer = loop.every(Millis(5), [&loop, timer, limit, so = std::move(so), then = std::move(then)] {
        if (!so() && std::chrono::steady_clock::now() < limit) return;
        loop.cancel(*timer);
        then();
    });
}
}  // namespace ox
