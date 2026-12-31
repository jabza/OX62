#pragma once
// The mode hfdl: gives the sound to dumphfdl, a program of its own, and passes on each line that it writes.
//
// One program knows one frequency, so another frequency needs another one. When it ends by itself, or
// doesn't keep up, it's begun again, but not more often than once a second.
#include <chrono>
#include <functional>
#include <optional>
#include <string>

#include "digital/child.hpp"
#include "digital/reader.hpp"

namespace ox::digital {
class HfdlReader : public Reader {
public:
    // hz: the dial. line: called with each line, on the loop.
    HfdlReader(Loop& loop, std::function<int64_t()> hz, std::function<void(const std::string&)> line);

    void hear(const Sound& piece) override;
    void moved() override;

private:
    void begin();
    void said(std::span<const char> bytes);

    Loop& loop_;
    std::function<int64_t()> hz_;
    std::function<void(const std::string&)> line_;
    std::chrono::steady_clock::time_point not_before_;
    std::string half_;       // of a line
    bool too_long_ = false;  // the rest of this line doesn't count
    std::optional<Child> program_;
};
}  // namespace ox::digital
