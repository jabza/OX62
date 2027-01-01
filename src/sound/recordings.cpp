#include "recordings.hpp"

#include <sys/stat.h>

#include <algorithm>
#include <ctime>
#include <filesystem>

#include "common/bus.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"
#include "common/text.hpp"

namespace ox {
namespace fs = std::filesystem;
namespace {
// Everything up to 12 kHz, which is more than any filter lets through but FM radio's. 173 MB an hour.
constexpr int rate = Past::rate;
constexpr uintmax_t keep_free = 500'000'000;
constexpr double longest_s = 24 * 3600;  // WAV can't hold more than 4 GB
constexpr double longest_added_s = 600;

std::string folder() {
    return paths::data("recordings");
}

// "2026-12-31 0014 14205 USB", in the radio's own time.
std::string name_for(const Tuned& tuned, time_t now) {
    tm t{};
    now += tuned.offset_s;
    gmtime_r(&now, &t);
    char when[32];
    std::strftime(when, sizeof when, "%Y-%m-%d %H%M", &t);
    std::string mode = tuned.mode;
    std::transform(mode.begin(), mode.end(), mode.begin(), [](unsigned char c) { return std::toupper(c); });
    return when + (tuned.hz ? " " + std::to_string(tuned.hz / 1000) : "") + (mode.empty() ? "" : " " + mode);
}

std::string free_name(const std::string& name) {
    std::string file = name + ".wav";
    for (int n = 2; fs::exists(fs::path(folder()) / file); ++n)
        file = name + " " + std::to_string(n) + ".wav";
    return file;
}

// Names come from other programs, and must stay in the folder.
std::string path_of(const std::string& file, const std::string& where = folder()) {
    const bool plain = !file.empty() && file[0] != '.' && file.find('/') == std::string::npos &&
                       file.find('\0') == std::string::npos && file.ends_with(".wav");
    if (!plain || !fs::is_regular_file(fs::symlink_status(where + "/" + file)))
        throw Refused("There is no such recording.");
    return where + "/" + file;
}

// What stands in the file about it. `was` is what the radio called it.
std::string note_in_file(const Tuned& tuned, int64_t time, const std::string& name = "",
                         const std::string& note = "") {
    const json all{{"time", time},         {"hz", tuned.hz}, {"mode", tuned.mode},
                   {"was", tuned.station}, {"name", name},   {"note", note}};
    return all.dump(-1, ' ', false, json::error_handler_t::replace);
}

json describe(const fs::directory_entry& entry) {
    const auto wav = WavReader::open(entry.path());
    json r{{"file", entry.path().filename().string()},
           {"time", 0},
           {"hz", 0},
           {"mode", ""},
           {"was", ""},
           {"name", ""},
           {"note", ""},
           {"seconds", wav ? wav->seconds() : 0},
           {"bytes", entry.file_size()}};
    const json note = json::parse(wav ? wav->note() : "", nullptr, false);
    if (note.is_object())
        for (const auto& [key, value] : note.items())
            if (r.contains(key) && r[key].type_name() == std::string(value.type_name())) r[key] = value;
    if (r["name"] == "") r["name"] = r["was"];
    return r;
}

// A new file with what was heard from this moment until now.
struct NewFile {
    std::string name;
    int64_t since;
    std::unique_ptr<WavWriter> writer;
};
NewFile new_file(const Tuned& tuned, const Past& past, uint64_t from) {
    if (!card_has_room()) throw Refused("The card is full. Delete some recordings.");
    const int64_t since = std::time(nullptr) - static_cast<int64_t>(past.now() - from) / rate;
    const std::string name = free_name(name_for(tuned, since));
    auto writer = std::make_unique<WavWriter>(folder() + "/" + name, rate, note_in_file(tuned, since));
    writer->add(past.for_file(from, past.now()));
    return {name, since, std::move(writer)};
}

// Where one that's being added grows. Not in the list, and gone when the radio is switched off halfway.
std::string half_added() {
    return folder() + "/.adding.wav";
}

void copy_sound(WavReader& from, WavWriter& to) {
    std::vector<float> piece(8192);
    while (const size_t got = from.read(piece)) {
        std::vector<int16_t> samples(got);
        for (size_t i = 0; i < got; ++i) samples[i] = static_cast<int16_t>(piece[i] * 32768);
        to.add(samples);
    }
}
}  // namespace

bool card_has_room() {
    std::error_code e;
    const auto space = fs::space(folder(), e);
    return !e && space.available > keep_free;
}

Recordings::Recordings(Loop& loop, std::function<void()> changed,
                       std::function<void(const std::string&)> stopped)
    : loop_(loop), changed_(std::move(changed)), stopped_(std::move(stopped)) {
    fs::create_directories(folder());
    std::error_code none;
    fs::remove(half_added(), none);
    // Whatever was being recorded when Sound or the radio stopped halfway.
    for (const auto& entry : fs::directory_iterator(folder()))
        if (entry.path().extension() == ".wav" && entry.is_regular_file()) make_whole(entry.path());
    listener_ = std::make_unique<Listener>(
        "ox62.radio", rate, [this](std::span<const int16_t> s) { heard(s); }, &loop_);
}

std::string Recordings::start(const Tuned& tuned, uint64_t from, std::optional<double> seconds) {
    if (writer_) throw Refused("It's already recording.");
    NewFile f = new_file(tuned, past_, from);
    file_ = f.name;
    since_ = f.since;
    writer_ = std::move(f.writer);
    seconds_ = std::clamp(seconds.value_or(longest_s), 1.0, longest_s);
    changed_();
    return file_;
}

std::string Recordings::save(const Tuned& tuned, uint64_t from) {
    const std::string name = new_file(tuned, past_, from).name;
    changed_();
    return name;
}

void Recordings::stop() {
    if (!std::exchange(writer_, nullptr)) return;
    changed_();
}

void Recordings::heard(std::span<const int16_t> samples) {
    const std::vector<int16_t> silence(receiver_ ? 0 : samples.size());
    if (receiver_) {
        past_.add(samples);
    } else {
        past_.add_hole(samples.size());
        samples = silence;
    }
    if (also_) also_(samples);
    if (!writer_) return;
    try {
        const auto left = static_cast<size_t>((seconds_ - writer_->seconds()) * rate + 0.5);
        writer_->add(samples.first(std::min(left, samples.size())));
    } catch (const Refused&) {
        return stop_because("The card can't be written, so recording stopped.");
    }
    if (writer_->seconds() >= longest_s)
        return stop_because("A recording can't be longer than a day, so it stopped.");
    if (writer_->seconds() * rate + 0.5 >= seconds_ * rate) return stop();
    if (++pieces_ % 256 == 0 && !card_has_room())
        stop_because("The card is nearly full, so recording stopped.");
}

void Recordings::stop_because(const std::string& sentence) {
    stop();
    stopped_(sentence);
}

json Recordings::now() const {
    return writer_ ? json{{"file", file_}, {"since", since_}} : json();
}

json Recordings::list() const {
    std::vector<json> all;
    std::error_code gone;
    for (const auto& entry : fs::directory_iterator(folder(), gone))
        if (entry.path().extension() == ".wav" && entry.path().filename().string()[0] != '.' &&
            entry.is_regular_file(gone))
            all.push_back(describe(entry));
    const auto age = [](const json& r) {
        return std::pair(r["time"].get<int64_t>(), r["file"].get<std::string>());
    };
    std::sort(all.begin(), all.end(), [&](const json& a, const json& b) { return age(a) > age(b); });
    return all;
}

void Recordings::remove(const std::string& file) {
    const std::string path = path_of(file);
    if (writer_ && file == file_) stop();
    if (!fs::remove(path)) throw Refused("There is no such recording.");
    changed_();
}

void Recordings::change(const std::string& file, const json& name, const json& note) {
    const std::string path = path_of(file);
    json all = json::parse(open(file).note(), nullptr, false);
    if (!all.is_object()) all = json::object();
    all["name"] = plain_text(name, "The name", 31);
    all["note"] = plain_text(note, "The note", 63);
    if (!change_note(path, all.dump(-1, ' ', false, json::error_handler_t::replace)))
        throw Refused("Couldn't save it. The card may be full.");
    changed_();
}

void Recordings::add(const std::string& file, const Tuned& tuned, int64_t time, const json& name,
                     const json& note) {
    auto from = WavReader::open(path_of(file, paths::data("web")));
    if (!from) throw Refused("That isn't a sound file.");
    if (from->seconds() > longest_added_s + 1)
        throw Refused("A recording you add can be 10 minutes at most.");
    const std::string about =
        note_in_file(tuned, time, plain_text(name, "The name", 31), plain_text(note, "The note", 63));
    copy(std::move(*from), about, name_for(tuned, time));
}

void Recordings::keep(WavReader from, const Tuned& tuned, int64_t time) {
    copy(std::move(from), note_in_file(tuned, time), name_for(tuned, time));
}

void Recordings::copy(WavReader from, const std::string& about, const std::string& called) {
    if (adding_.valid()) throw Refused("Another one is still being added.");
    if (!card_has_room()) throw Refused("The card is full. Delete some recordings.");
    // Ten minutes are 29 MB, and the receiver's sound can't wait that long.
    adding_ = std::async(std::launch::async, [this, from = std::move(from), about, called]() mutable {
        bool whole = true;
        try {
            WavWriter to(half_added(), from.rate(), about);
            copy_sound(from, to);
        } catch (const Refused&) {
            whole = false;
        }
        loop_.post([this, called, whole] { added(called, whole); });
    });
}

void Recordings::added(const std::string& called, bool whole) {
    adding_.get();
    std::error_code e;
    if (whole) fs::rename(half_added(), folder() + "/" + free_name(called), e);
    if (whole && !e) return changed_();
    fs::remove(half_added(), e);
    stopped_("The recording couldn't be added. The card may be full.");
}

WavReader Recordings::open(const std::string& file) {
    auto wav = WavReader::open(path_of(file));
    if (!wav) throw Refused("This recording is damaged.");
    return std::move(*wav);
}
}  // namespace ox
