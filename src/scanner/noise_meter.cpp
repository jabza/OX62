#include "noise_meter.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>

#include "common/paths.hpp"
#include "now.hpp"
#include "sound/wav.hpp"

namespace ox::scanner {
namespace {
constexpr int pictures_each = 28;  // a second of them
constexpr Ms settle_ms = 400;
constexpr Ms silence_ms = 5000;
constexpr size_t listens_to = 2;  // bands
constexpr double buzz_s = 3;
// Beside the watches, as that's the one folder where Sound writes for this service.
constexpr const char *buzz_folder = "buzz", *buzz_file = "buzz.wav";

// How much noise is usual on a band (ITU-R P.372, a residential area, in 2.4 kHz): less higher up. So the
// worst one isn't always 160 m.
double usual(int64_t hz) {
    return -67.7 - 27.7 * std::log10(static_cast<double>(hz) / 1e6);
}

json rounded(double dbm) {
    return std::round(dbm);
}
}  // namespace

NoiseMeter::NoiseMeter(Bus& bus, Receiver& receiver, Kept& kept, const Around& around,
                       std::function<void()> changed)
    : loop_(bus.loop()),
      receiver_(receiver),
      kept_(kept),
      around_(around),
      sound_(bus, "Sound"),
      changed_(std::move(changed)) {}

NoiseMeter::~NoiseMeter() {
    loop_.cancel(ticking_);
}

void NoiseMeter::start(bool by_mcp) {
    receiver_.check_free();
    by_mcp_ = by_mcp;
    why_.clear();
    places_ = noise_places(around_.region());
    seen_.clear();
    for (const NoisePlace& p : places_) seen_.push_back({.place = p, .first = {}, .second = {}});
    loudest_.clear();
    heard_.clear();
    step_ = 0;
    receiver_.take(*this, {.why = "Noise finder",
                           .silent = true,
                           .ends_on_touch = by_mcp,
                           .receive = {{"radio.zoom", noise_zoom},
                                       {"radio.pre", false},
                                       {"radio.att", false},
                                       {"radio.rf_gain", 100}}});
    changed_();
}

void NoiseMeter::has_it() {
    last_picture_ = now_ms();
    receiver_.pictures(true);
    go_there();
    ticking_ = loop_.every(Millis(100), [this] { tick(); });
}

// ---- Looking

void NoiseMeter::go_there() {
    mean_.clear();
    tuned_ = now_ms();
    receiver_.tune({places_[step_ % places_.size()].hz, "am"});
    changed_();
}

void NoiseMeter::picture(const Line& line) {
    const Ms now = last_picture_ = now_ms();
    if (step_ >= 2 * places_.size() || now - tuned_ < settle_ms) return;
    const auto wanted = static_cast<double>(places_[step_ % places_.size()].hz);
    if (!taken_at(line, wanted) || line.span_hz < 300'000) return;
    mean_.add(line);
    if (mean_.lines() < pictures_each) return;
    NoiseSeen& seen = seen_[step_ % places_.size()];
    (step_ < places_.size() ? seen.first : seen.second) = mean_.picture();
    if (++step_ < 2 * places_.size()) return go_there();

    for (const NoiseSeen& s : seen_)
        if (!s.place.band.empty()) loudest_.push_back(band_noise(s));
    std::sort(loudest_.begin(), loudest_.end(), [](const BandNoise& a, const BandNoise& b) {
        return a.dbm - usual(a.hz) > b.dbm - usual(b.hz);
    });
    loudest_.resize(std::min(loudest_.size(), listens_to));
    listen_there();
}

// ---- Listening

void NoiseMeter::listen_there() {
    if (heard_.size() >= loudest_.size()) return finish();
    tuned_ = now_ms();
    recording_.reset();
    receiver_.tune({loudest_[heard_.size()].hz, "am"});
    changed_();
}

void NoiseMeter::tick() {
    const Ms now = now_ms();
    if (now - last_picture_ >= silence_ms) return ends("Stopped: the radio chip isn't answering.");
    if (step_ < 2 * places_.size()) return;
    if (!recording_ && now - tuned_ >= settle_ms) {
        recording_ = now;
        std::error_code none;
        const std::string folder = paths::data("watch/") + buzz_folder;
        std::filesystem::create_directories(folder, none);
        std::filesystem::permissions(folder, std::filesystem::perms(0775), none);
        sound_.listen("watch_record",
                      {{"watch", buzz_folder}, {"file", buzz_file}, {"seconds", buzz_s}, {"before_s", 0}},
                      [this](const Answer& a) {
                          // Without the sound it can still say all the rest.
                          if (!a.ok && recording_) recording_ = 0;
                      });
    } else if (recording_ && now - *recording_ >= static_cast<Ms>(buzz_s * 1000) + 300) {
        const std::string folder = paths::data("watch/") + buzz_folder;
        heard_it(folder + "/" + buzz_file);
        std::error_code none;
        std::filesystem::remove_all(folder, none);
        listen_there();
    }
}

void NoiseMeter::heard_it(const std::string& file) {
    NoiseHeard h{.band = loudest_[heard_.size()].band, .buzz_hz = {}};
    // Without a recording nothing is known about it.
    if (auto wav = WavReader::open(file)) h.buzz_hz = mains_buzz(wav->read_all(), wav->rate());
    heard_.push_back(h);
}

// ---- What it was

void NoiseMeter::finish() {
    Found f;
    f.at = std::time(nullptr);
    for (const NoiseSeen& s : seen_)
        if (!s.place.band.empty()) f.bands.push_back(band_noise(s));
    f.day = !around_.at() || sun_up(*around_.at(), f.at);
    NoiseClues clues{.seen = seen_,
                     .heard = heard_,
                     .birdies = around_.birdies(),
                     .day = f.day,
                     .kept = {},
                     .region = around_.region()};
    const json kept = kept_.get("noise", json::object());
    if (kept.contains("humps"))
        clues.kept = NoiseKept{.humps = kept.value("humps", false), .day = kept.value("day", false)};
    f.kind = noise_kind(clues);
    found_ = f;
    stop();
}

void NoiseMeter::stop() {
    loop_.cancel(std::exchange(ticking_, 0));
    if (recording_ && *recording_) sound_.listen("watch_record_stop");
    recording_.reset();
    seen_.clear();
    if (running()) receiver_.give_back(false);
    changed_();
}

void NoiseMeter::ends(const std::string& why) {
    why_ = why;
    stop();
}

void NoiseMeter::lost(const std::string& why) {
    ends(why);
}

void NoiseMeter::keep() {
    if (!found_) throw Refused("Measure first.");
    json bands = json::object();
    for (const BandNoise& b : found_->bands) bands[b.band] = std::round(b.dbm);
    kept_.set("noise",
              {{"at", found_->at}, {"bands", bands}, {"humps", found_->kind.humps}, {"day", found_->day}});
    changed_();
}

std::string NoiseMeter::worst() const {
    if (!found_ || found_->bands.empty()) return "";
    return std::max_element(found_->bands.begin(), found_->bands.end(),
                            [](const BandNoise& a, const BandNoise& b) {
                                return a.dbm - usual(a.hz) < b.dbm - usual(b.hz);
                            })
        ->band;
}

json NoiseMeter::look() const {
    const json kept = kept_.get("noise", json::object());
    const json before = kept.value("bands", json::object());
    json bands = json::array();
    for (const NoisePlace& p : noise_places(around_.region())) {
        if (p.band.empty()) continue;
        json b{{"band", p.band}, {"hz", p.hz}, {"dbm", nullptr}, {"before_dbm", nullptr}};
        if (found_)
            for (const BandNoise& now : found_->bands)
                if (now.band == p.band) b["hz"] = now.hz, b["dbm"] = rounded(now.dbm);
        if (before.contains(p.band)) b["before_dbm"] = before[p.band];
        bands.push_back(std::move(b));
    }
    const NoiseKind kind = found_ ? found_->kind : NoiseKind{};
    const size_t steps = 2 * places_.size() + 3 * listens_to;  // listening takes about three times as long
    return {{"bands", bands},
            {"measured", found_ ? json(found_->at) : json()},
            {"kept", kept.value("at", json())},
            {"worst", worst()},
            {"kind", kind.kind},
            {"name", kind.name},
            {"why", kind.why},
            {"sure", kind.sure},
            {"state", running() ? "measuring" : "idle"},
            {"percent", running() ? (step_ + 3 * heard_.size()) * 100 / steps : 0},
            {"stopped", why_}};
}
}  // namespace ox::scanner
