#pragma once
// The little that System has to remember between starts and that isn't a setting, in one small file.
#include "common/bus.hpp"

namespace ox::system {
class Kept {
public:
    Kept();
    // What isn't of the same kind as `otherwise` doesn't count: an odd file mustn't stop System at each
    // start.
    json get(const std::string& name, const json& otherwise = nullptr) const;
    // Written at once, and only when it's different. Null takes it out.
    void set(const std::string& name, const json& value);

private:
    std::string path_;
    json all_;
};
}  // namespace ox::system
