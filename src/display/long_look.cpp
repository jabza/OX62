#include "long_look.hpp"

#include <algorithm>
#include <utility>

namespace ox {
constexpr int part_size = 200, most_rows = 5000;

LongLook::LongLook(Services& services, const std::string& service, std::string what, json args,
                   std::string rows, std::string from, std::function<void()> changed)
    : args_(std::move(args)),
      rows_name_(std::move(rows)),
      from_name_(std::move(from)),
      changed_(std::move(changed)),
      look_(services, service, std::move(what), [this] { arrived(); }, part(0)) {}

json LongLook::part(int from) const {
    json args = args_;
    args[from_name_] = from;
    args["max"] = part_size;
    return args;
}

void LongLook::ask(int from) {
    whole_ = false;
    if (from == std::exchange(from_, from))
        look_.again();
    else
        look_.ask(part(from));
}

void LongLook::again() {
    ask(0);
}

json LongLook::take() {
    return std::exchange(rows_, json::array());
}

void LongLook::arrived() {
    if (whole_ && from_ > 0)
        return ask(0);  // the service says that something is new, and only the last part came
    const json& more = look_[rows_name_.c_str()];
    if (from_ == 0) coming_ = json::array();
    if (more.is_array()) coming_.insert(coming_.end(), more.begin(), more.end());
    const int total = look_.get("total", 0), here = int(coming_.size());
    whole_ = !more.is_array() || more.empty() || here >= std::min(total, most_rows);
    if (whole_ || !shown_) {
        rows_ = whole_ ? std::move(coming_) : coming_;
        total_ = std::max(total, here);
        shown_ = true;
        changed_();
    }
    if (!whole_) ask(here);
}
}  // namespace ox
