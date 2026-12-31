#pragma once
#include <mutex>
#include <string>

namespace ox::system {
// The USB stick, opened for as long as this lives. Slow, so not for the loop.
//
// What's on it is somebody else's: nothing on it can be run, and nobody but us sees it.
class Stick {
public:
    explicit Stick(bool to_write);
    // Everything is on it when this is done, so that it can be pulled out.
    ~Stick();
    Stick(const Stick&) = delete;
    Stick& operator=(const Stick&) = delete;

    // Empty when there is none, or none that we can read.
    const std::string& folder() const { return folder_; }
    // What is plugged in now, to notice when that changes. Quick.
    static std::string plugged_in();

private:
    std::unique_lock<std::mutex> mine_;
    std::string folder_;
    bool ours_ = false;
};
}  // namespace ox::system
