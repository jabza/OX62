#include "logins.hpp"

#include <algorithm>
#include <cctype>

#include "../hostile.hpp"
#include "site.hpp"

namespace ox::online::logbook {
namespace {
const std::vector<std::string> secret_names = {"lotw.certificate", "lotw.password", "qrz.key",
                                               "eqsl.password",    "clublog.token", "hamqth.password"};

bool same_letter(unsigned char a, unsigned char b) {
    return std::tolower(a) == std::tolower(b);
}
void take_out(std::string& text, const std::string& secret) {
    if (secret.size() < 3) return;  // or nothing would be left of any sentence
    for (size_t from = 0;;) {
        const auto at = std::search(text.begin() + static_cast<std::ptrdiff_t>(from), text.end(),
                                    secret.begin(), secret.end(), same_letter);
        if (at == text.end()) return;
        from = static_cast<size_t>(at - text.begin()) + 3;
        text.replace(at, at + static_cast<std::ptrdiff_t>(secret.size()), "...");
    }
}
}  // namespace

Logins::Logins(Online& online, std::function<void(const std::string&)> changed)
    : online_(online), settings_(online.bus(), "Settings"), changed_(std::move(changed)) {
    // Which of them are set is for everybody to see. That's only the sign to read them again.
    settings_.follow("secrets", [this](const json&) { ask(); });
    for (const char* name : {"lotw.user", "eqsl.user", "eqsl.place", "hamqth.user"})
        online_.settings().on(
            std::string("logbook.") + name,
            [this, site = std::string(name, std::string(name).find('.'))](const std::string&, const json&) {
                if (known_) changed_(site);
            });
}

void Logins::ask() {
    all_came_ = true;
    for (const std::string& name : secret_names) {
        ++asked_;
        settings_.change("secret", {{"name", "logbook." + name}}, [this, name](const Answer& a) {
            --asked_;
            all_came_ &= a.ok;  // without Settings this is asked again when it's back
            if (a.ok) take(name, a.value.is_string() ? a.value.get<std::string>() : "");
            if (asked_ == 0 && all_came_ && !std::exchange(known_, true)) changed_("");
        });
    }
}

void Logins::take(const std::string& name, const std::string& value) {
    std::string& mine = secrets_[name];
    if (mine == value) return;
    mine = value;
    if (known_) changed_(name.substr(0, name.find('.')));
}

std::string Logins::get(const std::string& name) const {
    const auto it = secrets_.find(name);
    return it != secrets_.end() ? it->second : online_.settings().get("logbook." + name, std::string());
}

// A site may say it with other capitals, or as it came in an address. It's only cut off afterwards, as half a
// password would be left otherwise, and so would the rest of one that begins with another one.
std::string Logins::hide(const std::string& text, size_t most) const {
    std::vector<std::string> forms;
    for (const auto& [name, secret] : secrets_)
        forms.insert(forms.end(), {clean(secret, 2000), url_encoded(secret)});
    std::sort(forms.begin(), forms.end(), [](const auto& a, const auto& b) { return a.size() > b.size(); });
    std::string out = clean(text, 2000);
    for (const std::string& form : forms) take_out(out, form);
    return clean(out, most);
}
}  // namespace ox::online::logbook
