#pragma once
// Sound files: WAV, mono, 16 bits. Any program and browser plays them, and one that was cut off in the middle
// can be made whole from its length alone.
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ox {
struct File_closer {
    void operator()(std::FILE* f) const { std::fclose(f); }
};
using File = std::unique_ptr<std::FILE, File_closer>;

// Writes a file from start to end. Throws a Refused when the card won't have it.
class WavWriter {
public:
    // The note goes in the file as its comment, with room for another one later.
    WavWriter(const std::string& path, int rate, const std::string& note);
    ~WavWriter();
    void add(std::span<const int16_t> samples);
    double seconds() const { return static_cast<double>(samples_) / rate_; }

private:
    void write_lengths();
    File file_;
    int rate_;
    long begin_ = 0;
    uint64_t samples_ = 0;
    uint64_t lengths_right_at_ = 0;
};

// Reads one of our own files, or another mono one with 16 bits.
class WavReader {
public:
    // Nothing when it isn't one.
    static std::optional<WavReader> open(const std::string& path);
    int rate() const { return rate_; }
    double seconds() const { return static_cast<double>(samples_) / rate_; }
    const std::string& note() const { return note_; }
    void go_to(double seconds);
    size_t read(std::span<float> room);  // how many it was
    std::vector<float> read_all();

private:
    friend bool make_whole(const std::string& path);
    File file_;
    int rate_ = 0;
    uint64_t samples_ = 0, at_ = 0;
    friend bool change_note(const std::string& path, const std::string& note);
    long begin_ = 0;  // where the samples are in the file
    long note_at_ = 0;
    size_t note_room_ = 0;
    std::string note_;
};

// Puts the lengths in a file right after whoever wrote it was stopped halfway. False when it isn't one of
// ours.
bool make_whole(const std::string& path);

// Another note in the place of the one that's there. The sound isn't touched, so nothing can happen to it.
// False when there's no room for it, or the card can't be written.
bool change_note(const std::string& path, const std::string& note);
}  // namespace ox
