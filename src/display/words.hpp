#pragma once
// Everything that ends up as words on the screen goes through here.
#include <cstdint>
#include <ctime>
#include <initializer_list>
#include <string>
#include <string_view>

namespace ox {
// Every word on the screen is written in English in the code and goes through this one function, which is
// where a second language will come in. {1} and {2} are the values, so that a language can put them in its
// own order:
//   tr("{1} of {2}", {"3", "7"})
std::string tr(std::string_view english, std::initializer_list<std::string> values = {});

std::string dial(double hz);                      // "14.074.000", the big frequency
std::string mhz(double hz, int digits = 3);       // "14.074", "3.7605": more digits only when needed
std::string span(double hz);                      // "500 Hz", "2.5 kHz"
std::string mode_words(const std::string& mode);  // "usb-d" is "USB-D"
std::string capitals(std::string text);
std::string number(double value, int digits = 0);  // "-104.7"
std::string thousands(int64_t value);              // "16,950"
// "9,550 km", "905 km" or "560 miles": no finer than a grid square is.
std::string distance(double km, bool in_miles);

// Of the time as it's given: UTC, or what local() makes of it.
std::string clock_words(std::time_t time);                   // "00:14"
std::string date_words(std::time_t time, bool year = true);  // "3 May 2019", "3 May"
std::time_t local(std::time_t utc);                          // your own time
void live_in(const std::string& zone);                       // whose that is: "Europe/London"
}  // namespace ox
