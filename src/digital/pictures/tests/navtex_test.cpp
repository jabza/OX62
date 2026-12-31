// Ship warnings, sent by ourselves and read again: off the frequency, upside down, weak, with a fade, and
// with a jump. Then the list of them.
#include <cstdio>
#include <string>
#include <vector>

#include "check.hpp"
#include "digital/pictures/navtex_receiver.hpp"
#include "digital/pictures/plain.hpp"
#include "digital/pictures/warnings.hpp"
#include "made_navtex.hpp"

using namespace ox;
using namespace ox::digital;

namespace {
const std::string gale =
    "GALE WARNING, SEA AREA TEST.\nWIND SOUTHWEST 8 TO 9, VEERING WEST LATER.\n"
    "POSITION 51-20.5N 002-10.0E. KEEP CLEAR (1 MILE).";
const std::string sent = "ZCZC EB23\n" + gale + "\nNNNN\n";

std::vector<Warning> heard(const Samples& s, double time = 5000) {
    std::vector<Warning> out;
    NavtexReceiver receiver;
    NavtexMessages messages([&](Warning w) { out.push_back(std::move(w)); });
    in_pieces(s, time, [&](double t, auto piece) {
        std::vector<NavtexLetter> letters;
        receiver.hear(plain(piece), letters);
        messages.waited(t);
        for (const NavtexLetter& l : letters) messages.hear(t, l);
    });
    messages.end();
    return out;
}

// With so much silence after it that the last letters are out.
Samples with_end(Samples s, float loud = 0.001f) {
    append(s, noise(14, loud));
    return s;
}

int wrong(const std::string& got, const std::string& want) {  // letters, not counting those marked as missing
    int n = std::abs(static_cast<int>(got.size()) - static_cast<int>(want.size()));
    for (size_t i = 0; i < std::min(got.size(), want.size()); ++i) n += got[i] != want[i] && got[i] != '_';
    return n;
}

void one_message() {
    for (const double off : {0.0, 45.0, -80.0})
        for (const bool swapped : {false, true}) {
            const auto got = heard(with_end(sent_navtex(sent, off, swapped)));
            if (!CHECK_EQ(got.size(), 1u)) continue;
            CHECK_EQ(got[0].text, gale);
            CHECK_EQ(got[0].letter, "E");
            CHECK_EQ(got[0].kind, 'B');
            CHECK_EQ(got[0].number, 23);
            CHECK(got[0].complete);
            CHECK(got[0].time > 5005 && got[0].time < 5025);
        }
}

void weak_ones() {
    int letters = 0, missing = 0, bad = 0;
    for (unsigned seed = 1; seed <= 3; ++seed) {
        const auto got = heard(in_noise(with_end(sent_navtex(sent)), -5, seed));
        if (!CHECK_EQ(got.size(), 1u)) continue;
        letters += static_cast<int>(gale.size());
        missing += static_cast<int>(std::count(got[0].text.begin(), got[0].text.end(), '_'));
        bad += wrong(got[0].text, gale);
    }
    std::printf("-5 dB: %d letters, %d missing, %d wrong\n", letters, missing, bad);
    CHECK(missing < letters / 10);
    CHECK(bad < letters / 25);
}

// Three seconds of the text are gone, but every other letter is right, and the hole can be seen.
void a_fade() {
    Samples s = sent_navtex(sent);
    const Samples n = noise(3, 0.1f);
    std::copy(n.begin(), n.end(), s.begin() + 16 * rate);
    const auto got = heard(with_end(s));
    if (!CHECK_EQ(got.size(), 1u)) return;
    CHECK(got[0].complete);
    CHECK(got[0].text.starts_with("GALE"));
    CHECK(got[0].text.ends_with("(1 MILE)."));
    CHECK(got[0].text.find('_') != std::string::npos);
}

// The second one begins a third of a bit later than it should, as when a station changes its machine.
void two_messages() {
    Samples s = sent_navtex(sent);
    append(s, silence(0.0033));
    append(s, sent_navtex("ZCZC EA07\nWRECK MARKED BY BUOY.\nNNNN\n", 0, false, 2));
    const auto got = heard(with_end(s));
    if (!CHECK_EQ(got.size(), 2u)) return;
    CHECK_EQ(got[0].text, gale);
    CHECK_EQ(got[1].text, "WRECK MARKED BY BUOY.");
    CHECK_EQ(got[1].number, 7);
}

void no_messages() {
    auto all = nasty(40);
    all.emplace_back("noise", noise(120, 0.2f));
    all.emplace_back("speech", babble(60));
    all.emplace_back("a carrier", tone(60, 1085));
    all.emplace_back("idle signals", sent_navtex("", 0, false, 60));
    for (const auto& [what, s] : all) {
        const auto got = heard(s);
        if (!CHECK(got.empty())) std::printf("%s was read as a message\n", what.c_str());
    }
    // A message with holes, wrong numbers and jumps in it.
    Samples s = sent_navtex(sent);
    std::mt19937 random(5);
    for (int i = 0; i < 30; ++i) {
        const size_t at = random() % (s.size() - 3000);
        for (size_t k = 0; k < random() % 3000; ++k) s[at + k] = i % 3 == 0 ? NAN : i % 3 == 1 ? 9.0f : 0.0f;
        if (i % 7 == 0)
            s.erase(s.begin() + static_cast<int64_t>(at), s.begin() + static_cast<int64_t>(at) + 61);
    }
    heard(with_end(s));
}

// ---- Putting them together

std::vector<Warning> letters(const std::string& text, std::vector<std::pair<size_t, int>> locks = {}) {
    std::vector<Warning> out;
    NavtexMessages m([&](Warning w) { out.push_back(std::move(w)); });
    int lock = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        for (const auto& [at, now] : locks)
            if (at == i) lock = now;
        m.hear(100 + 0.14 * static_cast<double>(i), {text[i], lock});
    }
    m.end();
    return out;
}

void beginnings_and_ends() {
    CHECK(letters("SOME TEXT WITHOUT A BEGINNING NNNN").empty());
    auto got = letters("ZCZ_ KD01\nSHIP IS OVERDUE\n_NNN MORE");
    if (CHECK_EQ(got.size(), 1u)) {
        CHECK_EQ(got[0].text, "SHIP IS OVERDUE");
        CHECK(got[0].complete);
    }
    // The end was missed, so the next beginning is it.
    got = letters("ZCZC KD01\nSHIP IS OVERDUE\n\n\n\nZCZC KD02\n\nALL  \n\n\n\nIS WELL");
    if (CHECK_EQ(got.size(), 2u)) {
        CHECK_EQ(got[0].text, "SHIP IS OVERDUE");
        CHECK(!got[0].complete && !got[1].complete);
        CHECK_EQ(got[1].text, "ALL\n\nIS WELL");
        CHECK_EQ(got[1].number, 2);
    }
    // What can't be read isn't guessed.
    got = letters("ZCZC K_4_\nTEXT\nNNNN");
    if (CHECK_EQ(got.size(), 1u)) {
        CHECK_EQ(got[0].letter, "K");
        CHECK_EQ(got[0].kind, '_');
        CHECK_EQ(got[0].number, -1);
        CHECK_EQ(got[0].text, "TEXT");
    }
    got = letters("ZCZC\nWITHOUT ANYTHING\nNNNN");
    if (CHECK_EQ(got.size(), 1u)) CHECK_EQ(got[0].text, "WITHOUT ANYTHING");
    // Lost and found again in the middle.
    got = letters("ZCZC KD01\nSHIP OVERDUE\nNNNN", {{15, 1}});
    if (CHECK_EQ(got.size(), 1u)) CHECK_EQ(got[0].text, "SHIP _OVERDUE");
    CHECK_EQ(letters("ZCZCZCZCZCZCNNNNNNNN").size(), 3u);
    got = letters("ZCZC KD01\n" + std::string(30'000, 'A'));
    if (CHECK_EQ(got.size(), 1u)) CHECK(got[0].text.size() <= 8000);

    std::vector<Warning> late;
    NavtexMessages m([&](Warning w) { late.push_back(std::move(w)); });
    for (const char c : std::string("ZCZC KD01\nSHIP")) m.hear(100, {c, 0});
    m.waited(150);
    CHECK(late.empty());
    m.waited(161);
    CHECK_EQ(late.size(), 1u);
}

// ---- The list

Warning warning(double time, const std::string& text, int number = 23, char kind = 'B',
                bool complete = true) {
    return {time, "E", kind, number, text, complete};
}

void the_list() {
    Warnings all;
    CHECK(all.list(0).empty());
    CHECK(all.add(warning(1000, "GA_E WAR_ING")));
    CHECK(!all.add(warning(2000, "GA_E W_R_ING")));                  // worse
    CHECK(!all.add(warning(2000, "GALE WARNING", 23, 'B', false)));  // cut short
    CHECK(all.add(warning(3000, "GALE WARNING")));
    CHECK(!all.add(warning(4000, "GALE WARNING")));  // the same again
    json list = all.list(5000);
    CHECK_EQ(list.size(), 1u);
    CHECK_EQ(list[0]["text"], "GALE WARNING");
    CHECK_EQ(list[0]["kind"], "Gale warning");
    CHECK_EQ(list[0]["missing"], 0);

    CHECK(all.add(warning(1000 + 80 * 3600, "GALE WARNING")));  // as good as a new one after 72 hours
    CHECK(all.add(warning(300'000, "NEXT", 24)));
    CHECK(all.add(warning(300'001, "URGENT ONE", 0, 'D')));
    CHECK(all.add(warning(300'002, "URGENT OTHER", 0, 'D')));
    CHECK(!all.add(warning(300'003, "URGENT ONE", 0, 'D')));
    CHECK(!all.add(warning(300'004, "NO WARNINGS", 1, 'Z')));
    CHECK(!all.add(warning(300'004, "_____A_B_", 2)));  // hardly any of it
    CHECK(!all.add(warning(300'004, "", 3)));
    list = all.list(300'010);
    CHECK_EQ(list[0]["text"], "URGENT OTHER");
    CHECK_EQ(list[0]["kind"], "Rescue");
    CHECK(list[0]["id"] > list[1]["id"]);

    CHECK(all.add({300'005, "", '_', -1, "WHO KNOWS", false}));
    list = all.list(300'010);
    CHECK(list[0]["letter"].is_null() && list[0]["number"].is_null());
    CHECK_EQ(list[0]["kind"], "Other");

    CHECK(all.list(300'010 + 3 * 24 * 3600).empty());
    for (int i = 0; i < 500; ++i)
        all.add(warning(400'000 + i, "TEXT", i % 90 + 1, static_cast<char>('A' + i % 7)));
    CHECK(all.list(400'600).size() <= 200);
}
}  // namespace

int main() {
    beginnings_and_ends();
    the_list();
    one_message();
    weak_ones();
    a_fade();
    two_messages();
    no_messages();
    return checks_failed();
}
