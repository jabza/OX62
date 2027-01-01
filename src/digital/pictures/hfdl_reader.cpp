#include "hfdl_reader.hpp"

#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>

#include "common/log.hpp"
#include "digital/plain.hpp"

namespace ox::digital {
namespace {
constexpr auto pause = std::chrono::seconds(1);
constexpr size_t longest_line = 32'768;
constexpr size_t too_much = 60 * rate * 2 * sizeof(float);  // a minute that it hasn't taken

std::string program() {
    const char* other = std::getenv("OX62_DUMPHFDL");  // the tests have one of their own
    return other ? other : "/usr/bin/dumphfdl";
}
}  // namespace

HfdlReader::HfdlReader(Loop& loop, std::function<int64_t()> hz, std::function<void(const std::string&)> line)
    : loop_(loop), hz_(std::move(hz)), line_(std::move(line)) {}

void HfdlReader::begin() {
    const auto now = std::chrono::steady_clock::now();
    if (now < not_before_) return;
    not_before_ = now + pause;
    char khz[32];
    std::snprintf(khz, sizeof khz, "%.3f", static_cast<double>(hz_()) / 1000);
    half_.clear();
    too_long_ = false;
    try {
        program_.emplace(
            loop_,
            std::vector<std::string>{program(), "--iq-file", "-", "--sample-format", "CF32", "--sample-rate",
                                     std::to_string(rate), "--read-buffer-size", "8192", "--fft-threads", "1",
                                     "--centerfreq", khz, "--output", "decoded:json:file:path=-", khz},
            std::vector<std::string>{}, [this](std::span<const char> bytes) { said(bytes); },
            [this](const std::string& how) {
                log_warning("dumphfdl ended: " + how);
                program_.reset();
            });
    } catch (const std::exception& e) {
        log_warning(std::string("dumphfdl can't be started: ") + e.what());
        not_before_ = now + std::chrono::minutes(1);
    }
}

void HfdlReader::hear(const Sound& piece) {
    if (program_ && program_->waiting() > too_much) {
        log_warning("dumphfdl doesn't keep up");
        program_.reset();
    }
    if (!program_) begin();
    if (!program_) return;
    // It takes pairs, as a receiver without a sideband would give them.
    std::vector<float> pairs;
    for (const float x : plain(piece.samples)) pairs.insert(pairs.end(), {x, 0.0f});
    program_->write({reinterpret_cast<const char*>(pairs.data()), pairs.size() * sizeof(float)});
}

void HfdlReader::moved() {
    program_.reset();
}

void HfdlReader::said(std::span<const char> bytes) {
    for (const char c : bytes) {
        if (c != '\n') {
            if (half_.size() < longest_line)
                half_ += c;
            else
                too_long_ = true;
            continue;
        }
        const std::string line = std::exchange(half_, {});
        if (!std::exchange(too_long_, false) && !line.empty()) line_(line);
    }
}
}  // namespace ox::digital
