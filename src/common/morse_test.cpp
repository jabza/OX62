#include "morse.hpp"

#include <map>
#include <set>

#include "check.hpp"

using namespace ox;
using std::chrono::microseconds;
using std::chrono::milliseconds;

// At 12 words a minute a dot is 100 ms, and PARIS with the space after it is 50 dots, by definition.
static void timing() {
    const auto paris = morse_steps("PARIS ", 12);
    microseconds all{};
    for (const MorseStep& s : paris) all += s.down + s.up;
    CHECK_EQ(all.count(), 5'000'000);

    const auto an = morse_steps("a n", 12);  // .-  -.
    CHECK_EQ(an.size(), 4u);
    CHECK(an[0].down == milliseconds(100) && an[0].up == milliseconds(100));
    CHECK(an[1].down == milliseconds(300) && an[1].up == milliseconds(700));
    CHECK(an[2].down == milliseconds(300) && an[2].up == milliseconds(100));
    CHECK(an[3].down == milliseconds(100) && an[3].up == milliseconds(300));
    CHECK_EQ(an[1].done, 1u);
    CHECK_EQ(an[3].done, 3u);

    const auto heavy = morse_steps("T", 12, 4.0);
    CHECK(heavy.at(0).down == milliseconds(400));
}

static void what_can_be_sent() {
    CHECK_EQ(morse_steps("", 20).size(), 0u);
    CHECK_EQ(morse_steps("   ", 20).size(), 0u);
    CHECK_EQ(morse_steps("\n\xff\xc3%", 20).size(), 0u);  // nothing Morse has, and half a letter
    CHECK_EQ(morse_steps("<SK>", 20).size(), 6u);         // one sign, not four letters
    CHECK_EQ(morse_steps("SK", 20).size(), 6u);
    CHECK(morse_steps("<sk>", 20).at(2).up < morse_steps("SK", 20).at(2).up);
    CHECK_EQ(std::string(morse_at("é")->code), "..-..");
    CHECK_EQ(std::string(morse_at("ch")->text), "C");
    CHECK(!morse_at(""));
    CHECK(!morse_at("<A"));
}

// The same code can't be read as two things.
static void one_meaning() {
    std::set<std::string> codes;
    for (const MorseSign& s : morse_signs()) CHECK(codes.insert(s.code).second);
}

int main() {
    timing();
    what_can_be_sent();
    one_meaning();
    return checks_failed();
}
