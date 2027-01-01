#pragma once
#include <chrono>
#include <ctime>

#include "engine.hpp"

namespace ox::scanner {
// Milliseconds that only ever go on, whatever happens to the clock.
inline Ms now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
}  // namespace ox::scanner
