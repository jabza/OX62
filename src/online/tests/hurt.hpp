#pragma once
// What can be wrong with an answer, tried on one that is right: cut off anywhere, with bytes changed, nested
// without end, and with every value replaced by others. fn gets each of them, and has to live.
#include <nlohmann/json.hpp>
#include <random>
#include <string>

namespace ox::online {
template <class Fn>
void hurt(const std::string& right, Fn fn) {
    for (const std::string& s :
         {std::string(), std::string("null"), std::string("[]"), std::string("{}"), std::string("[[]]"),
          std::string("0"), std::string("\"\""), std::string("<html>Down for maintenance</html>"),
          std::string(1000, '\0'), std::string(3'000'000, '['), std::string(100'000, '{'), "[" + right + "]",
          right + right, "\xef\xbb\xbf" + right})
        fn(s);
    for (size_t n = 0; n < right.size(); n += 1 + right.size() / 400) fn(right.substr(0, n));
    std::mt19937 random(62);
    for (int i = 0; i < 400; ++i) {
        std::string s = right;
        for (int k = 0; k <= i % 4; ++k) s[random() % s.size()] = static_cast<char>(random());
        fn(s);
    }
}

// The same for JSON: one value after the other is made another one.
template <class Fn>
void hurt_values(const nlohmann::json& right, Fn fn) {
    using nlohmann::json;
    const json others[] = {nullptr,
                           true,
                           -1,
                           0,
                           1e300,
                           -1e300,
                           uint64_t{1} << 63,
                           "",
                           "\x01\xff\xfe",
                           "9",
                           std::string(100'000, 'x'),
                           json::array(),
                           json::object(),
                           json::array({json::array()})};
    const json flat = right.flatten();
    for (const auto& [where, value] : flat.items())
        for (const json& other : others) {
            json changed = right;
            changed[json::json_pointer(where)] = other;
            fn(changed.dump(-1, ' ', false, json::error_handler_t::ignore));
        }
}
}  // namespace ox::online
