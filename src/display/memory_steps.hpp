#pragma once
// Going from one memory to the next, as the double knob and the hand microphone do.
#include "known.hpp"
#include "wished.hpp"

namespace ox {
class MemorySteps {
public:
    MemorySteps(Services& services, const Known& known) : services_(services), known_(known) {}
    int here() const;   // the one the radio is on, or -1
    void step(int by);  // round at both ends; from none it's the first or the last
    void follow() { wished_.follow(there()); }
    bool moves() const { return wished_.waits(); }

private:
    int there() const;  // as Radio says
    bool on(int which) const;

    Services& services_;
    const Known& known_;
    Wished<int> wished_;
    int last_ = -1;  // where it went: two memories can have the same frequency
};
}  // namespace ox
