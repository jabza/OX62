#include "trial.hpp"

#include <algorithm>

#include "files.hpp"

namespace ox::system {
namespace {
constexpr const char* needed[] = {"Radio", "Settings", "Display", "Sound"};

std::string running_copy() {
    const std::string line = read_line(place("/proc/cmdline")), name = "rauc.slot=";
    const size_t at = line.find(name);
    return at == std::string::npos ? "" : line.substr(at + name.size(), 1);
}

// Empty when the file is odd, which mustn't stop System at each start.
std::string text_in(const json& object, const std::string& name) {
    const json value = object.is_object() ? object.value(name, json()) : json();
    return value.is_string() ? value.get<std::string>() : "";
}

std::string this_start() {
    return read_line(place("/proc/sys/kernel/random/boot_id"));
}
}  // namespace

Trial::Trial(Bus& bus, Kept& kept, Remote& rauc, Screen& screen, std::string version, Millis proof)
    : loop_(bus.loop()),
      kept_(kept),
      rauc_(rauc),
      screen_(screen),
      version_(std::move(version)),
      mine_(running_copy()),
      proof_(proof),
      there_(std::size(needed)) {
    if (mine_.empty()) return;
    at_start();
    for (size_t i = 0; i < std::size(needed); ++i)
        watches_.push_back(bus.on_presence(std::string("org.ox62.") + needed[i], [this, i](bool there) {
            there_[i] = there;
            someone_changed();
        }));
}

std::string Trial::version_on(const std::string& copy) const {
    return text_in(kept_.get("versions"), copy);
}

void Trial::at_start() {
    json versions = kept_.get("versions", json::object());
    versions[mine_] = version_;
    kept_.set("versions", versions);

    const json trying = kept_.get("trying");
    if (!trying.is_object() || text_in(trying, "copy") == mine_ || text_in(trying, "start") == this_start())
        return;
    // It was to start, and yet this one did. A little later, as Display has to be there to show it.
    kept_.set("trying", nullptr);
    kept_.set("failed", other());
    const std::string words =
        "OX62 " + text_in(trying, "version") + " didn't start properly, so " + version_ + " is back.";
    loop_.after(std::min(proof_, Millis(20'000)), [this, words] { screen_.tell(words, "warn"); });
}

void Trial::on_other(const std::string& version) {
    json versions = kept_.get("versions", json::object());
    versions[other()] = version;
    kept_.set("versions", versions);
}

bool Trial::other_failed() const {
    return kept_.get("failed") == json(other());
}

void Trial::other_starts_next() {
    kept_.set("failed", nullptr);
}

void Trial::installed(const std::string& version) {
    on_other(version);
    kept_.set("failed", nullptr);
    // This start is still the old one's, however often this service begins again.
    kept_.set("trying", {{"copy", other()}, {"version", version}, {"start", this_start()}});
}

void Trial::back_by_hand() {
    kept_.set("trying", nullptr);
}

void Trial::someone_changed() {
    if (done_) return;
    loop_.cancel(timer_);
    timer_ = 0;
    if (std::ranges::count(there_, true) == int(there_.size()))
        timer_ = loop_.after(proof_, [this] { proved(); });
}

void Trial::proved() {
    timer_ = 0;
    rauc_.call("/", "de.pengutronix.rauc.Installer", "Mark", "ss", {"good", "booted"},
               [this](const Reply& r) {
                   if (!r.ok) {
                       // Busy with an update. A minute later is just as good.
                       timer_ = loop_.after(proof_, [this] { proved(); });
                       return;
                   }
                   done_ = true;
                   if (text_in(kept_.get("trying"), "copy") == mine_) {
                       screen_.tell("OX62 " + version_ + " is working.", "ok");
                       kept_.set("trying", nullptr);
                   }
               });
}
}  // namespace ox::system
