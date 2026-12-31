#pragma once
// What is different from one mode of running text to the next: how it's read and sent, and where it's used.
#include <functional>
#include <string>
#include <vector>

#include "digital/modes.hpp"
#include "text_reader.hpp"
#include "text_sender.hpp"

namespace ox::digital::text {
struct TextMode {
    std::string name, label;
    std::vector<Kind> kinds;
    std::function<std::vector<Place>(const std::string& kind, int region)> places;
    std::function<TextKind(const std::string& kind)> reads;
    std::function<Typed(const std::string& kind, const std::string& text)> sends;
};
const std::vector<TextMode>& text_modes();
}  // namespace ox::digital::text
