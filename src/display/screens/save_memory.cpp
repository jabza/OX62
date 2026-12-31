#include "save_memory.hpp"

#include "../letters.hpp"
#include "../words.hpp"

namespace ox {
constexpr int longest_name = 31;  // Settings takes no longer one

void save_memory(Display& display, int64_t hz, const std::string& mode, const std::string& name) {
    json memory{{"hz", hz}, {"mode", mode}};
    // Without a name Settings calls it "14.285 USB".
    if (!name.empty()) memory["name"] = name.substr(0, place_of_letter(name, longest_name));
    display.services.listen("Settings", "memory_add", memory,
                            [&display](const json&) { display.say(tr("Saved to Memories.")); });
}

void save_memory(Display& display) {
    const auto& radio = display.known.radio;
    if (!radio["hz"].is_number()) return;
    save_memory(display, radio.get("hz", int64_t(0)), radio.get("mode", ""), display.known.name_here());
}
}  // namespace ox
