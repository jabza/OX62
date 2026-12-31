#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

#include "../display.hpp"
#include "../knob_jobs.hpp"
#include "../marks.hpp"
#include "../minute.hpp"
#include "../morse_box.hpp"
#include "../signals.hpp"
#include "../signals_look.hpp"
#include "../sound_view.hpp"
#include "../strongest.hpp"
#include "../words.hpp"
#include "common/bands.hpp"
#include "main_rows.hpp"
#include "message_row.hpp"
#include "playback.hpp"
#include "screens.hpp"

namespace ox {
namespace {
constexpr int wide = 800, top = 116, bottom = 427, scale_high = 26, strip_high = 18;
constexpr int volume_y = 352, double_y = 390;

// Where everything of the picture is. In 3D it doesn't change; the design's numbers.
struct Places {
    Box spectrum, scale, strip, waterfall;
};
constexpr Places deep_places{{}, {0, 121, wide, scale_high}, {0, 152, wide, strip_high}, {0, 170, wide, 257}};

Places places_for(int percent, bool with_strip) {
    const double share = percent == 33 ? 1 / 3. : percent / 100.;  // "One third" is meant exactly
    const int high = int(std::lround((bottom - top - scale_high - strip_high) * share));
    Places at{{0, top, wide, high}, {0, top + high, wide, scale_high}, {}, {}};
    at.strip = {0, at.scale.y + scale_high, wide, strip_high};
    const int waterfall = at.strip.y + (with_strip ? strip_high : 0);
    at.waterfall = {0, waterfall, wide, bottom - waterfall};
    return at;
}

bool in_morse(const Known& known) {
    const std::string mode = known.radio.get("mode", "");
    return mode == "cw" || mode == "cw-r";
}

bool goes_in_morse(char32_t letter) {
    return letter && letter < 0x80 && (std::isalnum(int(letter)) || std::strchr("/?=.", int(letter)));
}

// Where the filter is on the screen. For voice the edges belong to the sound, and the lower sideband is
// turned round.
Tuned tuned_of(const Known& known) {
    const auto& radio = known.radio;
    const std::string mode = radio.get("mode", "");
    Tuned tuned{radio.get("hz", 0.), radio.get("low_hz", 0.), radio.get("high_hz", 0.)};
    if (mode == "lsb" || mode == "lsb-d") tuned = {tuned.hz, -tuned.high_hz, -tuned.low_hz};
    return tuned;
}

class MainScreen : public Screen {
public:
    explicit MainScreen(Display& d)
        : Screen(d, {"main"}),
          jobs_(d.services, d.known),
          playback_(d),
          messages_(d),
          scale_(root, {0, 205, wide, scale_high}, draw_scale),
          front_(root, {0, 402, wide, 18}, draw_scale),
          strip_(root, {0, 231, wide, strip_high}, draw_strip),
          marks_(d.services, d.known, root, [this] { changed(); }),
          starting_(root, {0, top, wide, 89}, draw_starting),
          sound_view_(d.services, d.known, root, [this] { heard(); }),
          words_(root),
          volume_(root, {6, volume_y, 10, 30}, draw_knob),
          double_(root, {6, double_y, 10, 30}, draw_knob),
          line_(root, minute_box, draw_minute),
          meter_(d.services, "Radio", "meter", [this] { note_strength(); }),
          reading_(d.services, "Morse", "reading", [this] { read_.note(*reading_); }) {}

    void update() override {
        const auto& services = display.services;
        playback_.follow();
        jobs_.follow();
        const bool message_row = row_ == Key::msg && !playback_.open();
        messages_.follow(message_row);
        if (message_row) messages_.shown();
        tuned_ = tuned_of(display.known);
        const SignalsLook look = signals_look(services);
        if (!(look == signals_.look())) display.repaint();
        signals_.set(look);
        choose_view(look.deep);

        StripLook strip = strip_of(view_, {0, 0, wide, 480}, display.known.region());
        if (!services.setting("display.mark_band_strip", true)) strip.parts.clear();
        strip.see_through = look.deep;
        place(look.deep ? deep_places
                        : places_for(std::clamp(services.setting("display.sp_size", 33), 20, 60),
                                     !strip.parts.empty()));
        strip_.show(std::move(strip));

        const bool answers = display.known.chip.get("answering", true);
        if (!answers && !signals_.empty()) {
            signals_.clear();
            display.repaint();
        }
        ScaleLook scale = tuned_.hz > 0 ? scale_of(view_, {0, 0, wide, 480}) : ScaleLook{};
        scale_.show(scale);
        sound_view_.show(at_.waterfall.y);
        // As Signals draws it; in 1-bit it has a dot of paper on both sides.
        const int width = look.line.on ? look.line.width : 0, beside = width && theme().one_bit ? 1 : 0,
                  first = int(std::lround(view_.x_of(tuned_.hz, {0, 0, wide, 0}))) - width / 2;
        marks_.show(view_, tuned_.hz, at_.waterfall.y, right(), {first - beside, first + width + beside});
        starting_.show(signals_.empty() && answers ? tr("Starting the radio...") : "");

        show_knob(volume_, display.volume.look(), volume_y);
        show_knob(double_, playback_.open() ? playback_.knob() : jobs_.look(), double_y);
        front_.hide(!look.deep);
        front_.show({beside_the_knob(std::move(scale.numbers)), true});
        line_.hide(!playback_.open());
        if (playback_.open()) line_.show(playback_.line());
        show_words();
    }

    Buttons buttons() override {
        if (playback_.open()) return playback_.buttons();
        switch (row_) {
            case Key::key:
                return key_row(display, jobs_);
            case Key::msg:
                return messages_.buttons();
            case Key::dfn:
                return noise_row(display, jobs_);
            case Key::dfl:
                return filter_row(display, jobs_);
            default:
                return gen_row(display);
        }
    }

    bool press(const Press& press) override {
        switch (press.key) {
            case Key::gen:
                jobs_.let_go();
                [[fallthrough]];
            case Key::key:
            case Key::msg:
            case Key::dfn:
            case Key::dfl:
                if (press.how == How::hold) return false;  // that opens its settings: radio_keys.cpp
                playback_.close();
                row_ = press.key;
                display.unsay();
                return true;
            case Key::knob:
                playback_.press();
                return true;
            default:
                return false;
        }
    }

    bool turn(const Turn& turn) override {
        if (playback_.open())
            playback_.turn(turn);
        else
            jobs_.turn(turn);
        return true;
    }

    // In the Morse part a keyboard's letter opens Chat and is the first one there. Only Send and Enter send.
    bool type(char32_t letter) override {
        const Known& known = display.known;
        const Part* part = part_at(known.radio.get("hz", int64_t(0)), known.region());
        if (!goes_in_morse(letter) || !in_morse(known) || !part || part->use != Use::cw) return false;
        if (display.at_hand_mic()) return false;  // its numbers are for bands
        if (!display.open_app("morse", "chat")) return false;
        if (display.app() == "morse") display.type(letter);
        return true;
    }

    void covered() override {
        playback_.close();
        messages_.covered();
    }
    bool moves() const override { return jobs_.moves() || playback_.moves(); }
    int message_foot() const override {
        const auto box = words_.top();
        return box ? *box - 4 : 340;  // above the words, or above the two knobs
    }
    bool reads_morse() const override {
        return in_morse(display.known) && display.services.setting("display.mark_morse", true);
    }

    std::optional<Strength> past_strength() const override {
        const double behind = playback_.behind_s();
        if (behind <= 0) return {};
        constexpr double nobody_knows = std::numeric_limits<double>::quiet_NaN();
        return strength_.ago(behind).value_or(Strength{nobody_knows, nobody_knows});
    }

    void hear(const Line& line) override {
        if (!display.known.chip.get("answering", true)) return;
        if (signals_.empty()) changed();  // "Starting the radio..." can go
        signals_.add(line);
        heard();
    }

    void paint(const Place& place) override {
        signals_.show(signals_.lines_in(playback_.behind_s()));
        if (signals_.look().deep)
            signals_.draw_deep(place, at_.waterfall, view_, tuned_);
        else
            signals_.draw_flat(place, at_.spectrum, at_.waterfall, view_, tuned_);
        sound_view_.paint(place, playback_.behind_s());
    }

private:
    static void show_knob(Drawn<KnobLook>& part, const KnobLook& look, int y) {
        part.place(knob_box(look, y));
        part.show(look);
    }
    static void draw_starting(Canvas& canvas, const std::string& text) {
        if (text.empty()) return;  // in 1-bit its ground would lie over the red line
        const int w = width_of(text, Role::text) + 16, y = canvas.box.y + canvas.box.h / 2;
        if (theme().one_bit) canvas.fill({400 - w / 2, y - 12, w, 24}, Colour::bg);
        canvas.words(text, Role::text, Colour::text_dim, 400, float(canvas.box.y + canvas.box.h / 2),
                     {Side::middle});
    }

    void heard() {
        if (&display.front() == this || display.front().kind.see_through) display.repaint();
    }

    // Where the room for words on the signals ends.
    int right() const { return sound_view_.on() ? SoundView::box.x - 6 : wide; }

    // Which part of the band is on the screen.
    void choose_view(bool deep) {
        const auto& services = display.services;
        View next{tuned_.hz, display.known.radio.get("span_hz", 96'000.)};
        if (!deep && in_morse(display.known))
            next.span_hz /= std::clamp(services.setting("display.wf_morse_zoom", 1), 1, 8);
        if (!next.sane()) next = {next.centre_hz >= 0 && next.centre_hz <= 1e11 ? next.centre_hz : 0, 96'000};
        // Standing still, until the line comes near one side.
        const bool fixed = !deep && services.setting("display.wf_view", "centred") == "fixed";
        if (fixed && next.span_hz == view_.span_hz &&
            std::abs(tuned_.hz - view_.centre_hz) <= .4 * view_.span_hz)
            next.centre_hz = view_.centre_hz;
        if (!(next == view_)) display.repaint();
        view_ = next;
    }

    // A number that would be half under the knob's line is left out.
    std::vector<ScaleLook::Number> beside_the_knob(std::vector<ScaleLook::Number> numbers) const {
        const int from = double_.box().x + double_.box().w + 6;
        std::erase_if(numbers,
                      [&](const auto& one) { return one.x - width_of(one.text, Role::scale) / 2 < from; });
        return numbers;
    }

    void place(const Places& next) {
        if (!(next.waterfall == at_.waterfall)) display.repaint();
        at_ = next;
        scale_.place(next.scale);
        strip_.place(next.strip);
        starting_.place(next.spectrum.h ? next.spectrum : Box{0, top, wide, 89});
    }

    void note_strength() {
        if (!display.known.chip.get("answering", true)) return;
        const Strength now = strength_of(meter_);
        strength_.note(now);
        ox::note_strength(display.known.radio.get("hz", 0.), now.dbm);
    }

    // The words belong to where the dial was when they began. Morse says so too, a moment later.
    void show_words() {
        const double behind = playback_.behind_s();
        const json now = behind > 0 ? read_.ago(behind).value_or(json()) : *reading_;
        const bool live = reads_morse() && reading_.known() && field(now, "live", false);
        if (!live) read_at_hz_ = -1;
        if (live && read_at_hz_ < 0) read_at_hz_ = tuned_.hz;
        const bool here = live && (behind > 0 || read_at_hz_ == tuned_.hz);
        const auto end_of = [](const Drawn<KnobLook>& part) { return part.box().x + part.box().w; };
        const int left = std::max(180, std::max(end_of(volume_), end_of(double_)) + 8);
        // Playback's line takes the lowest part of its place.
        const int over_the_line = minute_box.y - 8 - MorseBox::high;
        words_.show(here ? now : json(), left, std::min(right(), minute_box.x + minute_box.w),
                    playback_.open() ? over_the_line : std::clamp(at_.waterfall.y + 2, 318, 322));
    }

    Signals signals_;
    KnobJobs jobs_;
    Playback playback_;
    MessageRow messages_;
    Places at_;
    Drawn<ScaleLook> scale_, front_;
    Drawn<StripLook> strip_;
    Marks marks_;
    Drawn<std::string> starting_;
    SoundView sound_view_;
    MorseBox words_;
    Drawn<KnobLook> volume_, double_;
    Drawn<MinuteLook> line_;
    // Of its own, so that the last minute is also there when another screen was in front.
    Minute<Strength> strength_;
    Minute<json> read_;
    Look meter_, reading_;
    double read_at_hz_ = -1;
    Key row_ = Key::gen;
    View view_;
    Tuned tuned_;
};
}  // namespace

std::unique_ptr<Screen> make_main_screen(Display& display) {
    return std::make_unique<MainScreen>(display);
}
}  // namespace ox
