#pragma once
// Finds pictures in sound and draws them while they come in. No thread and no file: sstv_reader.hpp has
// those.
//
// A picture begins with a header that says which kind it is. One whose header was missed is joined by the
// steady beat of its lines. That beat is sometimes in speech too, so such a picture only counts when enough
// of its lines fit and it is strong enough.
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>

#include "raster.hpp"
#include "sstv/sstv_next.hpp"
#include "sstv_sound.hpp"

namespace ox::digital {
struct Drawn {
    int number = 0;   // of the picture, so that one that is drawn again is known
    Raster picture;   // as far as it has come, black below
    double time = 0;  // when it began, UTC
    std::string kind;
    int percent = 0;
    double left_s = 0;
    bool ended = false, complete = false;
    bool none = false;  // it turned out not to be a picture
};

class SstvFinder {
public:
    // nothing: start_now() found none. ending: true, and all of it stops at once.
    SstvFinder(std::function<void(Drawn)> drawn, std::function<void()> nothing, std::function<bool()> ending);

    void hear(double time, std::span<const float> samples);
    // Draws from the middle of a picture. It looks at the last 15 seconds, and goes on looking for as long.
    void start_now();
    // The radio is elsewhere now: ends the one that is coming in, and forgets what was heard.
    void moved();

private:
    struct Header {
        sstv_vis vis{};
        int64_t at = 0;  // the first sample after it
    };
    struct Coming {
        const sstv_mode* mode = nullptr;
        double begins = 0;  // sample, of its first line
        double offset = 0;  // how far the radio is off in Hz, not a number when unknown
        double time = 0;
        bool header = false, asked = false;
        std::optional<Header> unsure;  // until its first lines say that the header was read right
        int64_t drawn_to = 0;
    };

    void look();
    void look_for_header();
    void take_header();
    void check_kind();
    void look_for_lines();
    void begin(Coming coming);
    void draw(bool to_an_end);

    std::function<void(Drawn)> drawn_;
    std::function<void()> nothing_;
    std::function<bool()> ending_;
    SstvSound sound_;
    double time_ = 0;  // of sample 0, UTC
    int64_t looked_ = 0;
    int64_t searched_ = 0;    // for headers
    int64_t lines_from_ = 0;  // what was before belongs to the last picture
    int64_t lines_looked_ = 0;
    int64_t wanted_until_ = 0;  // since start_now()
    std::optional<Header> header_;
    std::optional<Coming> coming_;
    double last_line_ = 0;  // the end of the last line that was really there
    int number_ = 0;
};
}  // namespace ox::digital
