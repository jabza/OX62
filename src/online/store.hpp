#pragma once
// What was fetched, each thing in a file of its own with the time it came. Two of them are used: one on the
// card, for what is still good tomorrow, and one in memory, for what may go when the radio is switched off
// but not when this service has to start again.
#include <nlohmann/json.hpp>
#include <optional>
#include <string>

namespace ox::online {
using json = nlohmann::json;

struct Stored {
    double time = 0;  // when it was fetched, UTC
    json value;
};

class Store {
public:
    explicit Store(std::string folder) : folder_(std::move(folder)) {}

    // A file that is broken or was never there is the same: nothing.
    std::optional<Stored> read(const std::string& name) const;
    // It takes the place of the old one only when all of it is written. false: it couldn't be.
    bool write(const std::string& name, const Stored& what) const;
    void forget(const std::string& name) const;

    const std::string& folder() const { return folder_; }

private:
    std::string path(const std::string& name) const { return folder_ + "/" + name + ".json"; }
    std::string folder_;
};
}  // namespace ox::online
