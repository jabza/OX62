#include "heard.hpp"

#include <algorithm>

namespace ox::scanner {
Heard::Row* Heard::find(int64_t hz) {
    const auto r = std::find_if(rows_.begin(), rows_.end(), [hz](const Row& x) { return x.hz == hz; });
    return r == rows_.end() ? nullptr : &*r;
}

Heard::Row& Heard::begin(int64_t hz, const std::string& mode, const std::string& name, double dbm,
                         int64_t utc) {
    Row row;
    if (const Row* old = find(hz)) row = *old;
    std::erase_if(rows_, [hz](const Row& r) { return r.hz == hz; });
    row.hz = hz;
    row.mode = mode;
    if (!name.empty()) row.name = name;
    row.last = utc;
    row.peak_dbm = std::max(row.peak_dbm, dbm);
    ++row.times;
    // The oldest goes first, but never one that is ignored: that would be scanned again.
    if (rows_.size() >= most)
        for (auto r = rows_.rbegin(); r != rows_.rend(); ++r)
            if (!ignored(r->hz)) {
                rows_.erase(std::next(r).base());
                break;
            }
    rows_.insert(rows_.begin(), row);
    return rows_.front();
}

void Heard::ignore(int64_t hz, bool on) {
    if (on)
        ignored_.insert(hz);
    else
        ignored_.erase(hz);
}
}  // namespace ox::scanner
