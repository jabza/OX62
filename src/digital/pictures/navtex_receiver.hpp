#pragma once
// NavTex out of sound: two tones 170 Hz apart, 100 bits a second. The bits go to navtex_letters.hpp.
//
// It finds the station by itself, up to 100 Hz off and with the tones swapped too, and follows it. It lets
// clicks be, and it believes a jump in the time of the bits only when two quarters of a second agree.
//
// From the receiver in navtexd (internal/fsk, internal/ddc; danclementi, GPL-3.0-only).
#include <array>
#include <complex>
#include <cstdint>
#include <span>
#include <vector>

#include "navtex_letters.hpp"

namespace ox::digital {
using Dot = std::complex<float>;
using Dot2 = std::complex<double>;

// Moves a frequency to 0 Hz, and doesn't jump when that frequency changes.
class Mixer {
public:
    void set(double samples_a_second, double hz);
    Dot next();

private:
    Dot2 now_{1, 0}, step_{1, 0};
    unsigned n_ = 0;
};

// Lets low frequencies through, and keeps one sample of so many.
class LowPass {
public:
    LowPass(double samples_a_second, double cutoff, double transition, double down_db, size_t one_of = 1);
    void run(std::span<const Dot> in, std::vector<Dot>& out);
    int length() const { return static_cast<int>(taps_.size()); }

private:
    std::vector<float> taps_;
    std::vector<Dot> before_, work_;
    size_t skip_ = 0, one_of_;
};

class NavtexReceiver {
public:
    NavtexReceiver();
    void hear(std::span<const float> samples, std::vector<NavtexLetter>& out);
    bool locked() const { return letters_.locked(); }

private:
    struct Found {
        double hz, both;    // where the two tones are, and how strong the weaker one is
        double stands_out;  // against the usual
        double here;        // the same as both, where we are now
    };
    struct Bit {
        double at;
        bool good;
    };

    void silence_clicks(std::span<const Dot> in);
    void whole_seconds(std::span<const Dot> in);
    void search();
    Found look() const;
    void tune(double hz);
    void follow_tones();
    void demodulate(std::span<const Dot> in);
    void second_over();
    void follow_jumps(std::array<double, 4>& quarters);
    double begins(Dot2 clock) const;
    void read_bits(std::vector<NavtexLetter>& out);
    float bit_at(double from, double to);
    Dot sum(const std::vector<Dot>& v, double from, double to) const;
    void forget_old();

    // In, at 12,000 and then at 4,000 samples a second
    Mixer to_middle_, half_;
    LowPass first_;
    std::vector<Dot> raw_, recent_;
    std::vector<bool> click_;
    bool click_before_ = false;
    int64_t in_ = 0;

    // Where the station is
    bool have_ = false;
    double off_ = 0, placed_ = 0;  // Hz from the middle: now, and where it was found
    int64_t next_look_ = 0, healthy_ = 0, ignore_ = 0;
    std::vector<float> steps_hz_;  // of the last bits, against off_
    int new_steps_ = 0;

    // The tones
    Mixer own_, above_, below_, mark_, space_;
    LowPass own_filter_, above_filter_, below_filter_, mark_filter_, space_filter_;
    std::vector<Dot> own_step_, own_mark_, own_space_;  // from sample from_ on
    Dot last_;
    double own_power_ = 0, above_power_ = 0, below_power_ = 0;
    int64_t n_ = 0, from_ = 0;

    // When the bits begin
    std::array<Dot2, 4> clock_{};  // of this second's quarters
    std::array<double, 4> weight_{};
    int64_t second_ = 0;
    double late_ = 0;  // samples, of the filters
    double begin_ = 0, jumped_to_ = 0;
    bool clocked_ = false, may_have_jumped_ = false;
    int lost_ = 0, silent_ = 0;

    // The bits
    std::vector<Bit> waiting_;
    int64_t bits_ = 0;
    float usual_mark_ = 0, usual_space_ = 0;
    NavtexLock letters_;
};
}  // namespace ox::digital
