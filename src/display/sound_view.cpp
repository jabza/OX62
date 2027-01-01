#include "sound_view.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <numbers>

#include "words.hpp"

namespace ox {
constexpr size_t window = 1024, points = window / 2;
constexpr int lines_a_second = 28;  // as the spectrum of the radio has
constexpr int ends = 382;           // above Playback's line and the words of Morse
constexpr int numbers_high = 14;

namespace {
void transform(std::vector<std::complex<float>>& all) {
    for (size_t i = 1, j = 0; i < all.size(); ++i) {
        size_t bit = all.size() / 2;
        for (; j & bit; bit /= 2) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(all[i], all[j]);
    }
    for (size_t half = 1; half < all.size(); half *= 2) {
        const auto step = std::polar(1.f, -std::numbers::pi_v<float> / float(half));
        std::complex<float> turn = 1;
        for (size_t k = 0; k < half; ++k, turn *= step)
            for (size_t i = k; i < all.size(); i += 2 * half) {
                const auto other = all[i + half] * turn;
                all[i + half] = all[i] - other;
                all[i] += other;
            }
    }
}

std::vector<float> spectrum_of(std::span<const float> sound) {
    std::vector<std::complex<float>> all(window);
    for (size_t i = 0; i < window; ++i) {
        const float hann = .5f - .5f * std::cos(2 * std::numbers::pi_v<float> * float(i) / float(window));
        all[i] = std::isfinite(sound[i]) ? sound[i] * hann : 0;
    }
    transform(all);
    std::vector<float> db(points);
    // The smallest that 16 bits can say, so that silence isn't minus infinity.
    for (size_t i = 0; i < points; ++i) db[i] = 10 * std::log10(std::norm(all[i]) / float(window) + 1e-10f);
    return db;
}

void draw_frame(Canvas& c, const SoundFrameLook& look) {
    if (!look.highest_hz) return;
    const float middle = float(c.box.y + c.box.h) - float(numbers_high) / 2 - 1;
    c.fill({c.box.x, c.box.y + c.box.h - numbers_high - 1, c.box.w, numbers_high + 1}, Colour::panel);
    const int step = look.highest_hz > 3000 ? 2000 : look.highest_hz > 1500 ? 1000 : 500;
    for (int hz = step; hz < look.highest_hz; hz += step)
        c.words(number(hz / 1000., hz % 1000 ? 1 : 0), Role::scale, Colour::text_dim,
                float(c.box.x) + float(c.box.w) * float(hz) / float(look.highest_hz), middle, {Side::middle});
    c.words(tr("kHz"), Role::scale, Colour::text_dim, float(c.box.x + c.box.w - 4), middle, {Side::right});
    c.frame(c.box, Colour::control_border);
}
}  // namespace

SoundView::SoundView(Services& services, const Known& known, lv_obj_t* parent, std::function<void()> news)
    : services_(services), known_(known), news_(std::move(news)), frame_(parent, box, draw_frame) {}

// What the filter lets through, as it sounds.
SoundView::Through SoundView::through() const {
    const auto& radio = known_.radio;
    const std::string mode = radio.get("mode", "");
    const double low = radio.get("low_hz", 0.), high = radio.get("high_hz", 3000.), half = (high - low) / 2;
    const double tone = services_.setting("morse.tone_hz", 600.);
    if (mode.starts_with("usb") || mode.starts_with("lsb")) return {low, high};
    if (mode.starts_with("cw")) return {tone - half, tone + half};
    return {0, half};
}

int SoundView::highest_hz() const {
    return int(std::clamp(std::ceil(through().high / 500) * 500, 1000., rate / 2.));
}

void SoundView::show(int waterfall_top) {
    on_ = services_.setting("display.sound_view", false);
    if (!on_) {
        listener_.reset();
        signals_.reset();
        return frame_.show({});
    }
    if (!signals_) signals_ = std::make_unique<Signals>();
    if (!listener_)
        listener_ = std::make_unique<Listener>(
            "ox62.radio", rate, [this](std::span<const float> sound) { hear(sound); }, &services_.bus.loop());

    SignalsLook look;
    look.line.on = false;
    look.line.shade = 0;
    look.grid = SignalsLook::Grid::off;
    look.peaks = false;
    look.smoothing = std::clamp(services_.setting("display.sound_view_smoothing", 4), 0, 10);
    look.level_db = look.brighter_db =
        float(std::clamp(services_.setting("display.sound_view_level_db", 0), -20, 20));
    signals_->set(look);
    shows_ = services_.setting("display.sound_view_shows", "both");
    frame_.place({box.x, waterfall_top + 6, box.w, std::max(ends - waterfall_top - 6, numbers_high * 2)});
    frame_.show({highest_hz()});
}

// Only what the filter lets through. Beside it there's silence, and measured from that even the noise would
// be as bright as can be.
void SoundView::add(int64_t time_us, const std::vector<float>& db) {
    constexpr double point_hz = double(rate) / window;
    const auto [low, high] = through();
    const int first = std::clamp(int(low / point_hz), 0, int(points) - 3);
    const int last = std::clamp(int(std::ceil(high / point_hz)), first + 3, int(points));
    signals_->add({++lines_,
                   time_us,
                   (first + last) / 2. * point_hz,
                   (last - first) * point_hz,
                   0,
                   {db.begin() + first, db.begin() + last}});
}

void SoundView::hear(std::span<const float> sound) {
    constexpr size_t step = rate / lines_a_second;  // two lines share more than half of their sound
    sound_.insert(sound_.end(), sound.begin(), sound.end());
    size_t from = 0;
    for (; sound_.size() - from >= window; from += step) {
        using namespace std::chrono;
        const auto now = duration_cast<microseconds>(system_clock::now().time_since_epoch()).count();
        if (signals_) add(now, spectrum_of(std::span(sound_).subspan(from, window)));
        news_();
    }
    sound_.erase(sound_.begin(), sound_.begin() + long(from));
}

void SoundView::paint(const Place& place, double behind_s) {
    if (!signals_) return;
    const View view{frame_.shown().highest_hz / 2., double(frame_.shown().highest_hz)};
    Box spectrum = frame_.box(), waterfall = spectrum;
    spectrum.h = shows_ == "spectrum"    ? spectrum.h - numbers_high - 1
                 : shows_ == "waterfall" ? 0
                                         : spectrum.h / 3;
    waterfall.y += spectrum.h;
    waterfall.h = frame_.box().h - numbers_high - 1 - spectrum.h;
    signals_->show(signals_->lines_in(behind_s));
    signals_->draw_flat(place, spectrum, waterfall, view, {});
}
}  // namespace ox
