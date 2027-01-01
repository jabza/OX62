#include "watch_recorder.hpp"

#include <algorithm>
#include <filesystem>

#include "common/bus.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"

namespace ox {
namespace fs = std::filesystem;
namespace {
constexpr int rate = Past::rate;
constexpr double longest_s = 600;

bool plain(const std::string& name) {
    return !name.empty() && name[0] != '.' &&
           name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.") == name.npos;
}

// Both names come from another program, and must stay in the folder. Scanner makes the watch's own, so that
// it can throw it away again.
std::string path_of(const std::string& watch, const std::string& file) {
    const std::string folder = paths::data("watch/" + watch);
    if (!plain(watch) || !plain(file) || !file.ends_with(".wav") ||
        !fs::is_directory(fs::symlink_status(folder)))
        throw Refused("There is no such recording.");
    return folder + "/" + file;
}
}  // namespace

WatchRecorder::WatchRecorder(const Past& past) : past_(past) {
    // The one that was being recorded when Sound or the radio stopped halfway.
    std::error_code none;
    for (const auto& watch : fs::directory_iterator(paths::data("watch"), none))
        for (const auto& entry : fs::directory_iterator(watch.path(), none))
            if (entry.path().extension() == ".wav" && entry.is_regular_file(none)) make_whole(entry.path());
}

void WatchRecorder::start(const std::string& watch, const std::string& file, double seconds,
                          double before_s) {
    stop();
    const std::string path = path_of(watch, file);
    if (fs::exists(fs::symlink_status(path))) throw Refused("That recording is there already.");
    seconds_ = std::clamp(seconds, 1., longest_s);
    writer_ = std::make_unique<WavWriter>(path, rate, "");
    if (before_s > 0) heard(past_.for_file(past_.ago(before_s), past_.now()));
}

void WatchRecorder::heard(std::span<const int16_t> samples) {
    if (!writer_) return;
    try {
        const auto left = static_cast<size_t>(std::max(0., seconds_ - writer_->seconds()) * rate + 0.5);
        writer_->add(samples.first(std::min(left, samples.size())));
        if (left <= samples.size()) stop();
    } catch (const Refused& e) {
        // Scanner goes on writing down who it heard, and nobody is there to read a message.
        log_warning(std::string("a recording of Watch stopped: ") + e.what());
        stop();
    }
}

WavReader WatchRecorder::open(const std::string& watch, const std::string& file) {
    const std::string path = path_of(watch, file);
    if (!fs::is_regular_file(fs::symlink_status(path))) throw Refused("There is no such recording.");
    auto wav = WavReader::open(path);
    if (!wav) throw Refused("This recording is damaged.");
    return std::move(*wav);
}
}  // namespace ox
