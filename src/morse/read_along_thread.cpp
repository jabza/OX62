#include "read_along_thread.hpp"

#include <sys/resource.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>

namespace ox::morse {
ReadAlongThread::ReadAlongThread(std::unique_ptr<Reader> reader, std::function<void()> changed)
    : along_(std::move(reader)), changed_(std::move(changed)), thread_([this] { run(); }) {}

ReadAlongThread::~ReadAlongThread() {
    {
        std::lock_guard lock(mutex_);
        end_ = true;
    }
    wake_.notify_one();
    thread_.join();
}

void ReadAlongThread::tell(Command c) {
    commands_.push_back({in_.load(), std::move(c)});
}

void ReadAlongThread::tone(float hz) {
    std::lock_guard lock(mutex_);
    tell([hz](ReadAlong& r) { r.tone(hz); });
}

void ReadAlongThread::moved() {
    std::lock_guard lock(mutex_);
    tell([](ReadAlong& r) { r.moved(); });
    ++moves_;
    reading_ = {};
    keyed_ = Keyed{};
}

void ReadAlongThread::sending(bool on) {
    std::lock_guard lock(mutex_);
    tell([on](ReadAlong& r) { r.sending(on); });
}

Reading ReadAlongThread::reading() const {
    std::lock_guard lock(mutex_);
    return reading_;
}

void ReadAlongThread::hear(std::span<const float> sound) {
    const uint64_t in = in_.load(std::memory_order_relaxed);
    if (in + sound.size() - out_.load(std::memory_order_acquire) > sound_.size()) {
        lost_ = true;
        return;
    }
    for (size_t i = 0; i < sound.size(); ++i) sound_[(in + i) % sound_.size()] = sound[i];
    in_.store(in + sound.size(), std::memory_order_release);
}

void ReadAlongThread::listen(uint64_t to) {
    for (uint64_t at = out_.load(std::memory_order_relaxed); at < to;) {
        const size_t from = at % sound_.size();
        const size_t n = std::min<uint64_t>(to - at, sound_.size() - from);
        along_.hear({&sound_[from], n});
        at += n;
        out_.store(at, std::memory_order_release);
    }
}

void ReadAlongThread::run() {
    using namespace std::chrono_literals;
    using clock = std::chrono::steady_clock;
    setpriority(PRIO_PROCESS, static_cast<id_t>(gettid()), 10);
    std::vector<std::pair<uint64_t, Command>> commands;
    clock::duration rest = 0ms;
    while (true) {
        uint64_t moves;
        {
            std::unique_lock lock(mutex_);
            // The finder looks twice a second, so there is no hurry. After the network ran it rests twice as
            // long, and leaves the processor to everything that shows and moves.
            if (wake_.wait_for(lock, std::max<clock::duration>(100ms, rest), [this] { return end_; })) return;
            commands.swap(commands_);
            moves = moves_;
        }
        rest = 0ms;
        if (lost_.exchange(false)) {  // too far behind: go on from here, as after sending
            out_ = in_.load();
            along_.sending(true);
            along_.sending(false);
        }
        for (auto& [at, command] : commands) {
            listen(at);
            command(along_);
        }
        const bool spoke = !commands.empty();
        commands.clear();
        listen(in_.load(std::memory_order_acquire));
        {
            std::lock_guard lock(mutex_);
            if (moves == moves_) keyed_ = along_.keyed();
        }
        const bool worked = along_.due();
        if (worked) {
            const auto before = clock::now();
            along_.work();
            rest = 2 * (clock::now() - before);
        }
        if (!worked && !spoke) continue;
        {
            std::lock_guard lock(mutex_);
            if (moves != moves_) continue;  // it belongs to another frequency
            if (!along_.reading().live && !reading_.live) continue;
            reading_ = along_.reading();
        }
        changed_();
    }
}
}  // namespace ox::morse
