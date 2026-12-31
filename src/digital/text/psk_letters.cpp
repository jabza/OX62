#include "psk_letters.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "english.hpp"
#include "varicode.hpp"

namespace ox::digital::text {
namespace {
float share(int c, bool capitals) {
    if (small(c) || capital(c))
        return .7f * how_usual(static_cast<char>(c), capital(c) ? .4f : 0) *
               (capital(c) == capitals ? .94f : .06f);
    if (c == ' ') return .16f;
    if (digit(c)) return .09f / 10;
    if (c == '.' || c == ',') return .008f;
    if (c == '\n' || c == '\r') return .006f;
    if (c && std::string_view("/?-:=!'\"()+").find(static_cast<char>(c)) != std::string_view::npos)
        return .001f;
    return c >= 32 && c < 127 ? 3e-5f : 1e-6f;
}
}  // namespace

PskLetters::PskLetters() : places(1) {
    for (size_t c = 0; c < varicode.size(); ++c) {
        const std::string code = std::string(varicode[c]) + "00";
        size_t at = 0;
        for (size_t i = 0; i < code.size(); ++i) {
            const size_t bit = code[i] == '1';
            for (const bool capitals : {false, true})
                places[at].likely[capitals][bit] += share(static_cast<int>(c), capitals);
            if (i + 1 == code.size()) {
                places[at].next[0] = 0;
                places[at].letter = static_cast<int>(c);
            } else {
                if (places[at].next[bit] < 0) {
                    places[at].next[bit] = static_cast<int>(places.size());
                    places.emplace_back();
                }
                at = static_cast<size_t>(places[at].next[bit]);
            }
        }
    }
    for (PskPlace& p : places)
        for (auto& likely : p.likely) {
            const float both = likely[0] + likely[1];
            for (float& l : likely) l = std::log(std::max(1e-9f, l / both));
        }
    const auto always = [](PskPlace& p, float zero) {
        for (auto& likely : p.likely) likely = {std::log(zero), std::log(1 - zero)};
    };
    always(places[0], .15f);
    places[0].next[0] = 0;  // more 0s: nobody types
    carrier = static_cast<int>(places.size());
    PskPlace on;
    on.next = {0, carrier};
    always(on, .03f);
    places.push_back(on);
}
}  // namespace ox::digital::text
