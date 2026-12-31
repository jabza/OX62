#pragma once
// On most keyboards of Europe, keys like ^ and ` wait for the next one: ^ and e make ê, ^ and Space make ^.
#include <xkbcommon/xkbcommon.h>

#include <string>
#include <vector>

namespace ox {
class DeadKeys {
public:
    // What to type now: nothing while it waits, and both keys when they don't go together.
    std::vector<xkb_keysym_t> strike(xkb_keysym_t key);

private:
    std::string waiting_;  // "circumflex"
};
}  // namespace ox
