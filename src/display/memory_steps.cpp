#include "memory_steps.hpp"

namespace ox {
bool MemorySteps::on(int which) const {
    return field(known_.memories.row(which), "hz", int64_t(0)) == known_.radio.get("hz", int64_t(-1));
}

int MemorySteps::there() const {
    if (on(last_)) return last_;
    for (int i = 0; i < known_.memories.rows(); ++i)
        if (on(i)) return i;
    return -1;
}

int MemorySteps::here() const {
    return wished_.now(there());
}

void MemorySteps::step(int by) {
    const int count = known_.memories.rows();
    if (!count || !by) return;
    const int from = here() >= 0 ? here() : by > 0 ? -1 : count;
    const int next = ((from + by) % count + count) % count;
    const json& one = known_.memories.row(next);
    if (!field(one, "hz").is_number()) return;
    last_ = next;
    wished_.ask(next);
    services_.listen("Radio", "tune",
                     {{"hz", field(one, "hz", int64_t(0))}, {"mode", field(one, "mode", "")}});
}
}  // namespace ox
