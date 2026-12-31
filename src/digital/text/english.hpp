#pragma once
// How often each letter comes in English. When the noise leaves two letters possible, the usual one wins. The
// German weather reports in the tests are read as well as the rest.
#include <array>

namespace ox::digital::text {
constexpr std::array<float, 26> english = {.082f,  .015f, .028f, .043f, .127f, .022f,  .02f,  .061f, .07f,
                                           .0015f, .008f, .04f,  .024f, .067f, .075f,  .019f, .001f, .06f,
                                           .063f,  .091f, .028f, .01f,  .024f, .0015f, .02f,  .001f};

// The letter's share among the letters, small or capital. evenly: how much of it is spread over all of them,
// for callsigns and codes.
constexpr float how_usual(char letter, float evenly) {
    return (1 - evenly) * english[static_cast<size_t>((letter | 32) - 'a')] + evenly / 26;
}
constexpr bool small(int c) {
    return c >= 'a' && c <= 'z';
}
constexpr bool capital(int c) {
    return c >= 'A' && c <= 'Z';
}
constexpr bool digit(int c) {
    return c >= '0' && c <= '9';
}
}  // namespace ox::digital::text
