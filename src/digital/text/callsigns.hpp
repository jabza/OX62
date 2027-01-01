#pragma once
// Finds the callsigns in running text, letter by letter as it's read.
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace ox::digital::text {
// Whether a word in capitals has the shape of a callsign.
bool is_callsign(std::string_view word);
// The callsign itself, without what a visitor or somebody on the way adds: "F/Q0ABC/P" is Q0ABC.
std::string_view home_call(std::string_view call);

// One counts after "de", or when it was read twice, and never when one of its letters is in doubt.
class Callsigns {
public:
    // Your own, which others send all the time, doesn't count.
    explicit Callsigns(std::string mine) : mine_(std::move(mine)) {}

    // The callsign that ended with the letter before this one, if it counts. In capitals.
    std::optional<std::string> put(char letter, float sure);
    // Nothing comes after it for now, so the word is over.
    std::optional<std::string> end() { return put(' ', 1); }
    void forget();

private:
    std::string mine_, word_;
    bool after_de_ = false;
    float least_ = 1;  // how sure the letter in it is that is the least sure
    std::map<std::string, int> read_;
};
}  // namespace ox::digital::text
