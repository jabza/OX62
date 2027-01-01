#pragma once
// ReadAlong in a thread of its own, at a low priority: the network takes a tenth of a second and more, and
// nobody who calls this waits for it.
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>

#include "read_along.hpp"

namespace ox::morse {
class ReadAlongThread {
public:
    // changed is called in that thread each time reading() has something new.
    ReadAlongThread(std::unique_ptr<Reader> reader, std::function<void()> changed);
    ~ReadAlongThread();
    ReadAlongThread(const ReadAlongThread&) = delete;
    ReadAlongThread& operator=(const ReadAlongThread&) = delete;

    void tone(float hz);
    void moved();  // reading() is empty from here on
    void sending(bool on);
    // From one thread, the one that brings the sound. Takes no lock.
    void hear(std::span<const float> sound);

    Reading reading() const;
    Keyed keyed() const { return keyed_; }  // takes no lock either

private:
    using Command = std::function<void(ReadAlong&)>;
    void tell(Command c);
    void run();
    void listen(uint64_t to);

    ReadAlong along_;  // only that thread touches it
    std::function<void()> changed_;

    std::vector<float> sound_ = std::vector<float>(size_t{16} * rate);
    std::atomic<uint64_t> in_ = 0, out_ = 0;  // samples that went into sound_, and that came out again
    std::atomic<bool> lost_ = false;
    std::atomic<Keyed> keyed_ = Keyed{};

    mutable std::mutex mutex_;  // for all below
    std::condition_variable wake_;
    std::vector<std::pair<uint64_t, Command>> commands_;  // with the place in the sound they belong to
    Reading reading_;
    uint64_t moves_ = 0;
    bool end_ = false;

    std::thread thread_;
};
}  // namespace ox::morse
