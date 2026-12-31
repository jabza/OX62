#include "wav.hpp"

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstring>

#include "common/bus.hpp"

namespace ox {
namespace {
using Word = std::array<unsigned char, 4>;
Word word(uint64_t n) {
    return {static_cast<unsigned char>(n), static_cast<unsigned char>(n >> 8),
            static_cast<unsigned char>(n >> 16), static_cast<unsigned char>(n >> 24)};
}
uint32_t number(const unsigned char* b, int bytes) {
    uint32_t n = 0;
    while (bytes--) n = n << 8 | b[bytes];
    return n;
}
uint64_t size_of(std::FILE* f) {
    struct stat s {};
    return fstat(fileno(f), &s) == 0 ? static_cast<uint64_t>(s.st_size) : 0;
}

// Where the samples' length is written: right before them.
void write_lengths_at(std::FILE* f, long begin, uint64_t samples) {
    const auto all = word(static_cast<uint64_t>(begin) + samples * 2 - 8), data = word(samples * 2);
    std::fseek(f, 4, SEEK_SET);
    std::fwrite(all.data(), 1, 4, f);
    std::fseek(f, begin - 4, SEEK_SET);
    std::fwrite(data.data(), 1, 4, f);
    std::fseek(f, 0, SEEK_END);
}

// Letters after the first 1023 bytes only fit when they were there from the start.
constexpr size_t note_room = 1024;

// Writes something into a finished file. Its time is when it was recorded, and stays that.
template <class Fn>
bool write_into(const std::string& path, Fn fn) {
    File f(std::fopen(path.c_str(), "r+be"));
    struct stat s {};
    if (!f || fstat(fileno(f.get()), &s)) return false;
    fn(f.get());
    const bool written = !std::fflush(f.get()) && !std::ferror(f.get()) && !fsync(fileno(f.get()));
    const timespec times[] = {s.st_atim, s.st_mtim};
    futimens(fileno(f.get()), times);
    return written;
}
}  // namespace

WavWriter::WavWriter(const std::string& path, int rate, const std::string& note)
    : file_(std::fopen(path.c_str(), "wxbe")), rate_(rate) {
    if (!file_) throw Refused("The card can't be written.");
    std::string comment = note;
    // It ends with a zero, and its length is even.
    comment.resize(std::max(note_room, note.size() + 2 - note.size() % 2));
    std::string head;
    const auto put = [&](const char* name) { head += name; };
    const auto put_word = [&](uint64_t n) {
        for (const auto b : word(n)) head += static_cast<char>(b);
    };
    put("RIFF"), put_word(0), put("WAVE");
    put("fmt "), put_word(16);
    put_word(1 | 1 << 16);  // plain samples, one channel
    put_word(static_cast<uint64_t>(rate)), put_word(static_cast<uint64_t>(rate) * 2);
    put_word(2 | 16 << 16);  // 2 bytes, 16 bits
    put("LIST"), put_word(12 + comment.size()), put("INFO");
    put("ICMT"), put_word(comment.size()), head += comment;
    put("data"), put_word(0);
    begin_ = static_cast<long>(head.size());
    std::fwrite(head.data(), 1, head.size(), file_.get());
    write_lengths();
    if (std::ferror(file_.get())) throw Refused("The card can't be written.");
}

WavWriter::~WavWriter() {
    write_lengths();
}

void WavWriter::add(std::span<const int16_t> samples) {
    if (samples.empty()) return;
    if (std::fwrite(samples.data(), 2, samples.size(), file_.get()) != samples.size() ||
        std::fflush(file_.get()))
        throw Refused("The card can't be written.");
    samples_ += samples.size();
    if (samples_ - lengths_right_at_ >= static_cast<uint64_t>(rate_)) write_lengths();
}

void WavWriter::write_lengths() {
    write_lengths_at(file_.get(), begin_, samples_);
    std::fflush(file_.get());
    lengths_right_at_ = samples_;
}

std::optional<WavReader> WavReader::open(const std::string& path) {
    WavReader r;
    r.file_.reset(std::fopen(path.c_str(), "rbe"));
    std::array<unsigned char, 12> b{};
    std::FILE* f = r.file_.get();
    if (!f || std::fread(b.data(), 1, 12, f) != 12) return {};
    if (std::memcmp(b.data(), "RIFF", 4) != 0 || std::memcmp(b.data() + 8, "WAVE", 4) != 0) return {};
    const uint64_t size = size_of(f);
    while (std::fread(b.data(), 1, 8, f) == 8) {
        const uint64_t at = static_cast<uint64_t>(std::ftell(f));
        const uint64_t length = number(b.data() + 4, 4);
        if (std::memcmp(b.data(), "data", 4) == 0) {
            if (!r.rate_) return {};
            r.begin_ = static_cast<long>(at);
            r.samples_ = std::min(length, size - std::min(size, at)) / 2;
            return r;
        }
        // Everything before the samples is short in a file of ours.
        if (length > 4096) return {};
        std::string inside(length, '\0');
        if (std::fread(inside.data(), 1, length, f) != length) return {};
        const auto* in = reinterpret_cast<const unsigned char*>(inside.data());
        if (std::memcmp(b.data(), "fmt ", 4) == 0) {
            if (length < 16 || number(in, 2) != 1 || number(in + 2, 2) != 1 || number(in + 14, 2) != 16)
                return {};
            const uint32_t rate = number(in + 4, 4);
            if (rate < 1000 || rate > 192000) return {};
            r.rate_ = static_cast<int>(rate);
        } else if (std::memcmp(b.data(), "LIST", 4) == 0 && inside.starts_with("INFOICMT") && length > 12) {
            r.note_ = inside.substr(12).c_str();  // up to its zero
            r.note_at_ = static_cast<long>(at) + 12;
            r.note_room_ = std::min<size_t>(number(in + 8, 4), length - 12);
        }
        if (length % 2) std::fseek(f, 1, SEEK_CUR);
    }
    return {};
}

void WavReader::go_to(double seconds) {
    at_ = static_cast<uint64_t>(std::clamp(seconds, 0.0, this->seconds()) * rate_);
    fseeko(file_.get(), static_cast<off_t>(begin_) + static_cast<off_t>(at_ * 2), SEEK_SET);
}

size_t WavReader::read(std::span<float> room) {
    std::array<int16_t, 1024> piece{};
    size_t done = 0;
    while (done < room.size() && at_ < samples_) {
        const size_t want = std::min({piece.size(), room.size() - done, static_cast<size_t>(samples_ - at_)});
        const size_t got = std::fread(piece.data(), 2, want, file_.get());
        if (!got) break;
        for (size_t i = 0; i < got; ++i) room[done + i] = static_cast<float>(piece[i]) / 32768;
        done += got;
        at_ += got;
    }
    return done;
}

std::vector<float> WavReader::read_all() {
    go_to(0);
    std::vector<float> all(static_cast<size_t>(samples_));
    all.resize(read(all));
    return all;
}

bool make_whole(const std::string& path) {
    auto r = WavReader::open(path);
    if (!r) return false;
    const uint64_t samples = (size_of(r->file_.get()) - static_cast<uint64_t>(r->begin_)) / 2;
    if (samples == r->samples_) return true;
    return write_into(path, [&](std::FILE* f) { write_lengths_at(f, r->begin_, samples); });
}

bool change_note(const std::string& path, const std::string& note) {
    const auto r = WavReader::open(path);
    if (!r || note.size() >= r->note_room_) return false;
    std::string all = note;
    all.resize(r->note_room_);
    return write_into(path, [&](std::FILE* f) {
        std::fseek(f, r->note_at_, SEEK_SET);
        std::fwrite(all.data(), 1, all.size(), f);
    });
}
}  // namespace ox
