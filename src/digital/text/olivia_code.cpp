#include "olivia_code.hpp"

#include <algorithm>

namespace ox::digital::text {
namespace {
constexpr std::array<OliviaKind, 3> kinds = {{{"8/250", 8, 250}, {"16/500", 16, 500}, {"32/1000", 32, 1000}}};

static_assert([] {
    for (int tone = 0; tone < 32; ++tone)
        if (olivia::tone_of(olivia::bits_of(tone)) != tone) return false;
    return true;
}());
}  // namespace

const OliviaKind* olivia_kind(std::string_view name) {
    const auto it =
        std::find_if(kinds.begin(), kinds.end(), [&](const OliviaKind& k) { return k.name == name; });
    return it == kinds.end() ? nullptr : &*it;
}

namespace olivia {
void which_row(Row& v) {
    for (size_t step = 1; step < block; step *= 2)
        for (size_t i = 0; i < block; i += 2 * step)
            for (size_t j = i; j < i + step; ++j) {
                const float a = v[j], b = v[j + step];
                v[j] = a + b;
                v[j + step] = b - a;
            }
}

void from_rows(Row& v) {
    for (size_t step = block / 2; step; step /= 2)
        for (size_t i = 0; i < block; i += 2 * step)
            for (size_t j = i; j < i + step; ++j) {
                const float a = v[j], b = v[j + step];
                v[j] = a - b;
                v[j + step] = a + b;
            }
}
}  // namespace olivia
}  // namespace ox::digital::text
