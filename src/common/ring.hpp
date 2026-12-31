#pragma once
// The spectrum's direct route. Radio writes each line once into shared memory, and any number of programs
// read it from there, so 28 lines a second don't have to go through D-Bus to every one of them. A reader
// can't slow the writer or change what it wrote.
#include <atomic>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ox {
struct Line {
    uint64_t number = 0;    // counts up by one; a jump means the reader missed some
    int64_t time_us = 0;    // CLOCK_REALTIME
    double centre_hz = 0;   // the frequency in the middle
    double span_hz = 0;     // from the first point to the last
    uint32_t sending = 0;   // 1 while the radio transmits
    std::vector<float> db;  // the strength of each point in dBm, lowest frequency first
};

class RingWriter {
public:
    RingWriter(const std::string& path, uint32_t points, uint32_t lines);
    ~RingWriter();
    RingWriter(const RingWriter&) = delete;
    RingWriter& operator=(const RingWriter&) = delete;
    void write(int64_t time_us, double centre_hz, double span_hz, bool sending, const float* db);

private:
    void* map_ = nullptr;
    size_t size_ = 0;
};

class RingReader {
public:
    explicit RingReader(std::string path) : path_(std::move(path)) {}
    ~RingReader() { drop(); }
    RingReader(const RingReader&) = delete;
    RingReader& operator=(const RingReader&) = delete;

    // The next line this reader hasn't had, or nothing yet. A reader that fell behind skips to the oldest
    // line still there.
    std::optional<Line> next();
    // Leaves out everything but the newest line.
    void skip_to_newest();

private:
    bool open();
    void drop();
    std::string path_;
    const void* map_ = nullptr;
    size_t size_ = 0;
    uint64_t last_ = 0;
};
}  // namespace ox
