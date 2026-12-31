#pragma once
// Whole numbers in a question.
#include <algorithm>
#include <cstdint>
#include <nlohmann/json.hpp>

namespace ox::stations {
// Kept within ten thousand times what a frequency or a time can be, so that sums with it can't overflow.
inline int64_t whole(const nlohmann::json& n) {
    constexpr int64_t most = 10'000'000'000'000;
    if (n.is_number_float())
        return static_cast<int64_t>(std::clamp(n.get<double>(), -1.0 * most, 1.0 * most));
    if (n.is_number_unsigned()) return static_cast<int64_t>(std::min<uint64_t>(n.get<uint64_t>(), most));
    return std::clamp(n.get<int64_t>(), -most, most);
}

inline int64_t whole(const nlohmann::json& args, const char* name, int64_t otherwise) {
    const auto it = args.find(name);
    return it == args.end() ? otherwise : whole(*it);
}

// How many, from none to most.
inline size_t count(const nlohmann::json& args, const char* name, size_t otherwise, size_t most) {
    const int64_t n = whole(args, name, static_cast<int64_t>(otherwise));
    return static_cast<size_t>(std::clamp<int64_t>(n, 0, static_cast<int64_t>(most)));
}
}  // namespace ox::stations
