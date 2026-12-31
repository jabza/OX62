#pragma once
// wsjt-codec, the decoder of WSJT-X. It reads FT8, FT4, FT2 and WSPR and makes their sound, in a program of
// its own: what somebody sends may bring it down, and then it's started again.
//
// os/package/wsjt-codec builds it for the radio, tools/decoders/wsjt-codec.sh for a computer.
#include <chrono>
#include <functional>
#include <memory>
#include <span>
#include <string>

#include "common/bus.hpp"
#include "digital/child.hpp"

namespace ox::digital {
class Codec {
public:
    // begun: it runs, for the first time or again, and knows nothing yet. It isn't called in the
    // constructor. line gets what it says, one object at a time.
    // folder: where it keeps its own files, below /run/ox62.
    Codec(Loop& loop, const std::string& folder, std::function<void()> begun,
          std::function<void(const json&)> line);
    ~Codec();
    Codec(const Codec&) = delete;
    Codec& operator=(const Codec&) = delete;

    // While it doesn't run, both do nothing.
    void tell(const json& what);
    void sound(std::span<const float> samples);
    void again(const std::string& why);  // it hangs

    bool running() const { return child_ != nullptr; }

private:
    void start();
    void write(uint8_t type, std::span<const char> body);
    void said(std::span<const char> piece);
    void ended(const std::string& how);

    Loop& loop_;
    std::string folder_;
    std::function<void()> begun_;
    std::function<void(const json&)> line_;
    std::unique_ptr<Child> child_;
    std::string saying_;  // a line that isn't whole yet
    std::string trouble_;
    Loop::Id starting_ = 0;
};
}  // namespace ox::digital
