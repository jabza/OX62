#pragma once
// The words of a text that look like a callsign, and which of them is sending.
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ox::morse {
// A text as it was read, and of each character the log of how likely it's right, 0 at best. A callsign is only
// taken from it when all its characters together are at least sure_enough, or when it was read twice the same.
struct Heard {
    std::string_view text;
    std::span<const float> likely = {};  // empty: as if it were sure of everything
};
constexpr float sure_enough = -1;

struct Call {
    size_t start, length;
    // The reader was sure of it, and it stands after DE. ReadAlong adds those it read more than once.
    bool certain = false;
};
std::vector<Call> calls_in(const Heard& heard);

struct Sender {
    std::string call;
    bool certain = false;  // read twice the same, and nothing that is still coming can change it
    enum class How {
        cq,     // "CQ CQ DE DL0CALL": to anyone
        de,     // "N0CALL DE DL0CALL"
        alone,  // "DL0CALL DL0CALL" and nothing else: as people answer a CQ
    } how = How::de;
    size_t line = 0;  // where it was said last
};
// The one who sent last, of all that is still on the screen. Whom they call is never taken for them, and a
// callsign the reader isn't sure of counts as not read. ended: nobody is sending any more, so the last line is
// whole.
std::optional<Sender> sender_in(std::span<const Heard> lines, bool ended = true);
}  // namespace ox::morse
