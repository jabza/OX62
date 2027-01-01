#pragma once
// A signed log for LoTW, the text that is in TrustedQSL's .tq8 files. Every contact has its own signature, so
// nobody, LoTW included, can change a letter of it.
//
// What goes into it, in which order and written how, was compared with TrustedQSL's own library byte for byte
// (tests/lotw_test.cpp). https://lotw.arrl.org/lotw-help/developer-tq8
#include <string>

#include "../contact.hpp"
#include "certificate.hpp"

namespace ox::online::logbook {
// Where the contacts of one file were made. LoTW wants a file of its own for each place.
struct Station {
    std::string grid;  // as the contacts have it, or empty
    std::string cq{}, itu{}, state{}, county{};
};

// The top of a file. program: who made it, "OX62/1.0".
std::string lotw_top(const Certificate& certificate, const Station& station, const std::string& program);

// One contact, or the reason why LoTW wouldn't take it.
struct Signed {
    std::string text;
    std::string why_not;
};
Signed lotw_contact(const Certificate& certificate, const Station& station, const Contact& contact);

// Packed, as LoTW takes it.
std::string tq8(const std::string& text);
}  // namespace ox::online::logbook
