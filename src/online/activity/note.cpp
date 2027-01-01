// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   src/cluster/spots.c: names no author

// The words for a mode, and the order they count in, are cluster_guess_mode()'s.
#include "note.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <vector>

#include "common/bands.hpp"
#include "common/references.hpp"

namespace ox::online::activity {
namespace {
using Words = std::vector<std::string>;

// In capitals, cut at everything that isn't a letter, a digit or one of these.
Words words_of(const std::string& text, const std::string& also = "") {
    Words all(1);
    for (const char c : text) {
        const auto letter = static_cast<unsigned char>(c);
        if (std::isalnum(letter) || also.find(c) != std::string::npos)
            all.back() += static_cast<char>(std::toupper(letter));
        else if (!all.back().empty())
            all.emplace_back();
    }
    return all;
}

template <size_t N>
bool has(const Words& words, const std::array<const char*, N>& any) {
    return std::find_first_of(words.begin(), words.end(), any.begin(), any.end()) != words.end();
}

bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

bool ends_in_digits(const std::string& word, size_t many) {
    return word.size() > many && std::all_of(word.end() - static_cast<long>(many), word.end(), is_digit);
}

// kind_of_place() is made for a field where a reference is typed. In running text more looks like one: a
// callsign with a slash like a hill, or a number of some other award like a park.
bool fits_in_a_note(const std::string& kind, const std::string& word) {
    const size_t slash = word.find('/'), dash = word.find('-');
    if (kind.empty() || kind == "island" || !ends_in_digits(word, 3)) return false;
    if (kind == "hill") return slash >= 1 && slash <= 3 && dash == slash + 3 && word.size() == dash + 4;
    return kind != "park" || dash <= 2;
}

std::string sideband(int64_t hz) {
    const bool on_60m = hz >= 5'250'000 && hz <= 5'450'000;
    return hz < 10'000'000 && !on_60m ? "lsb" : "usb";
}

std::string mode_in(const Words& words, int64_t hz) {
    constexpr std::array digital{"FT8",    "FT4",       "FT2",  "RTTY", "PSK",  "PSK31",
                                 "PSK63",  "JS8",       "DIGI", "DATA", "WSPR", "SSTV",
                                 "OLIVIA", "CONTESTIA", "JT65", "JTTY", "MFSK"};
    if (has(words, std::array{"CW"})) return "cw";
    if (has(words, digital)) return "digital";
    if (has(words, std::array{"LSB"})) return "lsb";
    if (has(words, std::array{"USB"})) return "usb";
    if (has(words, std::array{"SSB", "PHONE", "VOICE"})) return sideband(hz);
    if (has(words, std::array{"AM"})) return "am";
    if (has(words, std::array{"FM"})) return "fm";
    return "";
}
}  // namespace

Reference reference_in(const std::string& note) {
    for (const std::string& word : words_of(note, "/-")) {
        if (word.size() < 6 || word.size() > 16) continue;
        const std::string kind = kind_of_place(word);
        if (fits_in_a_note(kind, word)) return {kind, word};
    }
    return {};
}

bool says_over(const std::string& note) {
    return has(words_of(note), std::array{"QRT"});
}

std::string mode_of(const std::string& said, const std::string& note, int64_t hz, int region) {
    for (const std::string& text : {said, note})
        if (const std::string mode = mode_in(words_of(text), hz); !mode.empty()) return mode;
    const Part* part = part_at(hz, region);
    if (part && (part->use == Use::cw || part->use == Use::beacon)) return "cw";
    if (part && part->use == Use::digital) return "digital";
    if ((hz >= 29'510'000 && hz <= 29'700'000) || hz >= 144'500'000) return "fm";
    return sideband(hz);
}
}  // namespace ox::online::activity
