#include "asker.hpp"

#include "common/who.hpp"

namespace ox::antenna {
Asker::Asker(Service& service, std::function<void(const std::string&)> gone)
    : service_(service), gone_(std::move(gone)) {}

// Only somebody on a web page has a name, so one that comes without `user` is a page's all the same.
bool Asker::from_page(const std::string& user, const std::string& name) {
    return user == "ox62-web" || !name.empty();
}

bool Asker::in_control(const std::string& user, const std::string& name) const {
    if (!from_page(user, name)) return true;
    return control_.is_object() && control_.value("who", "") == "web" && control_.value("name", "") == name;
}

void Asker::is(const json& args, const Caller& caller) {
    // D-Bus lets no other program in here. This is for the day somebody gets that file wrong.
    only_from({"ox62-display", "ox62-web"}, caller);
    const std::string for_whom = args.value("user", "");
    not_from_mcp({caller.name, for_whom});
    // A web page that says it's somebody else is still a web page.
    const std::string user = for_whom.empty() || caller.user == "ox62-web" ? caller.user : for_whom;
    const std::string name = args.value("name", "");
    if (!in_control(user, name)) throw Refused("Take control of the radio first.");
    user_ = user;
    name_ = name;
    watch_ = service_.when_gone(caller, [this] {
        nobody();
        gone_("The screen that started it is gone, so the radio stopped.");
    });
}

void Asker::nobody() {
    watch_.reset();
    user_.clear();
    name_.clear();
}

void Asker::radio_says(const json& state) {
    control_ = state.is_object() ? state.value("control", json()) : json();
    if (!anybody() || in_control(user_, name_)) return;
    nobody();
    gone_("The web page isn't in control any more, so the radio stopped.");
}
}  // namespace ox::antenna
