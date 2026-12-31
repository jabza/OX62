#pragma once
// SITOR-B, the code of NavTex: seven bits a letter, four of them 1, and every letter sent twice, 35 bits
// apart. Bits in, letters out.
//
// It never waits for clean letters. It scores all 14 ways in which the bits could be cut into letters (28
// with the tones swapped) by how well the two copies agree, and locks on the one that stands out over 45
// letters. It then reads the letters from before the lock too, adds both copies bit by bit before it
// decides, and writes "_" for a letter that it can't trust.
//
// From the receiver in navtexd (internal/softlock; danclementi, GPL-3.0-only), whose lock comes from
// navtex-rs (bgm60, GPL-3.0-or-later). The numbers in NavtexLock belong together: don't change one alone.
// Left out: the correction of words, which may invent some.
#include <array>
#include <cstdint>
#include <vector>

namespace ox::digital {
using Seven = std::array<float, 7>;  // bits, + for 1, and how sure each is

// Two copies of one letter in, the letter out: 0 when there is nothing to print, "_" when it isn't sure.
class NavtexPair {
public:
    char read(const Seven& first, const Seven& second);

private:
    char pick(const Seven& a, const Seven& b);
    char print(uint8_t code);
    bool letters_ = true;  // and not digits and signs
    int unsure_ = 0, odd_ = 0;
};

struct NavtexLetter {
    char letter;
    int lock;  // goes up with every new lock, so a new station isn't taken for the one before
};

class NavtexLock {
public:
    void hear(float bit, std::vector<NavtexLetter>& out);
    bool locked() const { return locked_; }

private:
    static constexpr int ways = 28;    // 0 to 13 as it is, 14 to 27 with the tones swapped
    static constexpr int window = 45;  // letters
    using Row = std::array<float, ways>;
    struct Waiting {
        int64_t end, bit;
        char letter;
    };

    Seven seven(int64_t at, int way) const;
    Row last(int letters) const;
    void step(int64_t letter, std::vector<NavtexLetter>& out);
    void try_to_lock(int64_t letter);
    void align(int way, int64_t from);
    void read_on();
    bool idle_out_of_step(uint8_t first, uint8_t second, int64_t at);
    void wait(int64_t end, char letter, int64_t bit);
    void let_out(int64_t letter, std::vector<NavtexLetter>& out);
    void follow(int64_t letter);

    std::vector<float> bits_;
    int64_t base_ = 0, count_ = 0, next_ = 0;  // the first bit that is kept, all bits, the next letter
    std::vector<Row> rows_;                    // how well each way agreed, for the last letters

    bool locked_ = false;
    int way_ = 0;
    std::array<int, 2> beside_{};  // the ways one bit to either side
    int low_ = 0, own_low_ = 0, challenge_ = 0, since_ = 0, locks_ = 0;
    int64_t last_end_ = 0, start_ = 0, group_ = 0, done_ = 0;
    NavtexPair pair_;
    std::vector<Waiting> queue_;

    char same_ = 0;
    int run_ = 0, idle_ = 0;
    std::vector<int64_t> idle_bits_;
};
}  // namespace ox::digital
