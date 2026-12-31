#pragma once
#include <optional>
#include <utility>

#include "moment.hpp"

namespace ox {
// A value that was just asked for. It counts until the service says the same, or for a second: so a knob goes
// on from there without waiting, and a wish that isn't granted is forgotten.
template <class T>
class Wished {
public:
    void ask(T value) {
        value_ = std::move(value);
        since_ = now_ms();
    }
    void forget() { value_.reset(); }
    T now(const T& told) const { return value_ && now_ms() - since_ < 1000 ? *value_ : told; }
    // Before every picture, with what the service says now.
    void follow(const T& told) {
        if (value_ && (*value_ == told || now_ms() - since_ >= 1000)) value_.reset();
    }
    bool waits() const { return bool(value_); }  // so another picture is needed when the second is over

private:
    std::optional<T> value_;
    uint32_t since_ = 0;
};
}  // namespace ox
