#include "ring.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <new>
#include <system_error>

namespace ox {
namespace {
constexpr uint32_t magic = 0x4f583631;  // changes with the layout

struct Head {
    uint32_t magic, points, lines, line_size;
    std::atomic<uint64_t> newest;  // the number of the newest complete line, 0 before the first
    std::atomic<uint32_t> closed;  // 1 once the writer has gone: open the file again
};
struct Slot {
    std::atomic<uint64_t> number;  // 0 while it is being written
    int64_t time_us;
    double centre_hz, span_hz;
    uint32_t sending, spare;
    float db[];
};
static_assert(std::atomic<uint64_t>::is_always_lock_free);

size_t slot_size(uint32_t points) {
    return (sizeof(Slot) + points * sizeof(float) + 7) & ~size_t{7};
}
Slot* slot(void* map, const Head& h, uint64_t number) {
    return reinterpret_cast<Slot*>(static_cast<char*>(map) + sizeof(Head) + (number % h.lines) * h.line_size);
}

// A writer that crashed left its file open, and its readers would wait for the next line in it for ever.
void close_old(const std::string& path) {
    const int fd = ::open(path.c_str(), O_RDWR | O_CLOEXEC);
    if (fd < 0) return;
    struct stat st {};
    if (::fstat(fd, &st) == 0 && static_cast<size_t>(st.st_size) > sizeof(Head)) {
        void* map = ::mmap(nullptr, sizeof(Head), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (map != MAP_FAILED) {
            auto* h = static_cast<Head*>(map);
            if (h->magic == magic) h->closed.store(1);
            ::munmap(map, sizeof(Head));
        }
    }
    ::close(fd);
}
}  // namespace

RingWriter::RingWriter(const std::string& path, uint32_t points, uint32_t lines) {
    size_ = sizeof(Head) + lines * slot_size(points);
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    // Under another name first, so a reader never opens half a file.
    const std::string fresh = path + ".new";
    ::unlink(fresh.c_str());
    const int fd = ::open(fresh.c_str(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    if (fd < 0 || ::ftruncate(fd, static_cast<off_t>(size_)) < 0) {
        const int e = errno;
        if (fd >= 0) ::close(fd);
        throw std::system_error(e, std::generic_category(), fresh);
    }
    map_ = ::mmap(nullptr, size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    const int e = errno;
    ::close(fd);
    if (map_ == MAP_FAILED) throw std::system_error(e, std::generic_category(), "mmap");
    close_old(path);
    auto* h = new (map_) Head{magic, points, lines, static_cast<uint32_t>(slot_size(points)), {}, {}};
    h->newest.store(0);
    std::filesystem::rename(fresh, path);
}

RingWriter::~RingWriter() {
    static_cast<Head*>(map_)->closed.store(1);
    ::munmap(map_, size_);
}

void RingWriter::write(int64_t time_us, double centre_hz, double span_hz, bool sending, const float* db) {
    auto* h = static_cast<Head*>(map_);
    const uint64_t number = h->newest.load(std::memory_order_relaxed) + 1;
    Slot* s = slot(map_, *h, number);
    s->number.store(0, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    s->time_us = time_us;
    s->centre_hz = centre_hz;
    s->span_hz = span_hz;
    s->sending = sending;
    std::memcpy(s->db, db, h->points * sizeof(float));
    s->number.store(number, std::memory_order_release);
    h->newest.store(number, std::memory_order_release);
}

bool RingReader::open() {
    const int fd = ::open(path_.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st {};
    if (::fstat(fd, &st) == 0 && static_cast<size_t>(st.st_size) > sizeof(Head)) {
        void* map = ::mmap(nullptr, static_cast<size_t>(st.st_size), PROT_READ, MAP_SHARED, fd, 0);
        if (map != MAP_FAILED) {
            const auto* h = static_cast<const Head*>(map);
            if (h->magic == magic && !h->closed.load() &&
                sizeof(Head) + size_t{h->lines} * h->line_size <= static_cast<size_t>(st.st_size)) {
                map_ = map;
                size_ = static_cast<size_t>(st.st_size);
                last_ = 0;
            } else {
                ::munmap(map, static_cast<size_t>(st.st_size));
            }
        }
    }
    ::close(fd);
    return map_ != nullptr;
}

void RingReader::drop() {
    if (map_) ::munmap(const_cast<void*>(map_), size_);
    map_ = nullptr;
}

void RingReader::skip_to_newest() {
    if (!map_ && !open()) return;
    const uint64_t newest = static_cast<const Head*>(map_)->newest.load(std::memory_order_acquire);
    if (newest) last_ = std::max(last_, newest - 1);
}

std::optional<Line> RingReader::next() {
    if (map_ && static_cast<const Head*>(map_)->closed.load()) drop();
    if (!map_ && !open()) return {};
    const auto& h = *static_cast<const Head*>(map_);
    for (;;) {
        const uint64_t newest = h.newest.load(std::memory_order_acquire);
        if (newest <= last_) return {};
        // The slot after the newest is the one being written, so the oldest that is safe is lines - 1 back.
        const uint64_t oldest = newest > h.lines - 2 ? newest - (h.lines - 2) : 1;
        const uint64_t want = std::max(last_ + 1, oldest);
        const Slot* s = slot(const_cast<void*>(map_), h, want);
        Line line;
        if (s->number.load(std::memory_order_acquire) == want) {
            line.number = want;
            line.time_us = s->time_us;
            line.centre_hz = s->centre_hz;
            line.span_hz = s->span_hz;
            line.sending = s->sending;
            line.db.assign(s->db, s->db + h.points);
            std::atomic_thread_fence(std::memory_order_acquire);
            if (s->number.load(std::memory_order_relaxed) == want) {
                last_ = want;
                return line;
            }
        }
        last_ = want;  // overwritten while we read it: go on with the next
    }
}
}  // namespace ox
