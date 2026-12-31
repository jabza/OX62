#pragma once
// The microphone's button. Radio decides whether it may send; this only says when.
#include <optional>

#include "known.hpp"

namespace ox {
class Talk {
public:
    Talk(Services& services, const Known& known) : services_(services), known_(known) {}
    void press(const Press& press);  // down and up
    // Radio stops when this isn't renewed, so a Display that hangs doesn't go on sending.
    void renew();
    void stop();
    bool was(int64_t id) const { return id == last_; }  // the newest transmission of this microphone

private:
    void start(const Press& press);
    bool headset_there() const;
    Services& services_;
    const Known& known_;
    bool wanted_ = false, asking_ = false;
    bool headset_ = false;  // it talks through one
    std::optional<int64_t> id_, last_;
    uint32_t renewed_ = 0;
};
}  // namespace ox
