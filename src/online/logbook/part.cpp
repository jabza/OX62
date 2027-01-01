// Online: where the Logbook's contacts go on the internet, and who has a callsign. Its name on D-Bus is
// Online, and what it offers there is in docs/services.md.
//
// Nothing goes anywhere until a person has turned a site on and given it a login. What is sent is what the
// Logbook gives out for it, which never has the note or the comment in it.
#include <algorithm>

#include "../online.hpp"
#include "callbook.hpp"
#include "common/base64.hpp"
#include "common/log.hpp"
#include "common/who.hpp"
#include "logins.hpp"
#include "lotw/certificate.hpp"
#include "runner.hpp"

namespace ox::online {
namespace {
constexpr double look_s = 60;
constexpr size_t biggest_certificate = 64 * 1024;
}  // namespace

class LogbookPart : public Part {
public:
    explicit LogbookPart(Online& online)
        : online_(online),
          service_(online.bus(), "Online"),
          settings_(online.bus(), "Settings"),
          logins_(online, [this](const std::string& site) { login_changed(site); }),
          callbook_(online, logins_, [this] { service_.changed("callbook"); }) {
        for (const auto make :
             {logbook::lotw_site, logbook::qrz_site, logbook::eqsl_site, logbook::clublog_site})
            runners_.push_back(std::make_unique<logbook::Runner>(online_, make(online_, logins_),
                                                                 [this] { service_.changed("sites"); }));
        service_.look("sites", [this](const json&, const Caller&) { return sites(); });
        service_.look("callbook", [this](const json& a, const Caller& caller) {
            not_from_mcp(caller);  // it has no login of its own, and needs nobody's name
            return callbook_.look_up(a.at("call"));
        });
        service_.change("sync", [this](const json&, const Caller&) { return sync(); });
        service_.change("site_test", [this](const json& a, const Caller&) { return test(a.at("site")); });
        service_.change("certificate", [this](const json& a, const Caller&) { return certificate(a); });
    }
    ~LogbookPart() override { online_.loop().cancel(timer_); }

    void start() override {
        service_.start();
        timer_ = online_.loop().every(online_.clock().lasting(look_s), [this] { look(); });
        online_.settings().on("logbook.", [this](const std::string&, const json&) {
            service_.changed("sites");
            look();
        });
    }

private:
    void look() {
        if (!logins_.known()) return;
        for (const auto& r : runners_) r->look();
    }

    // site empty: all of them are known now.
    void login_changed(const std::string& site) {
        for (const auto& r : runners_)
            if (site.empty())
                r->login_known();
            else if (site == r->id())
                r->login_changed();
        if (site == "hamqth") callbook_.login_changed();
        service_.changed("sites");
        look();
    }

    json sites() const {
        json all = json::array();
        bool syncing = false;
        double synced = 0;
        for (const auto& r : runners_) {
            all.push_back(r->state());
            syncing |= r->syncing();
            synced = std::max(synced, r->synced());
        }
        return {{"synced", static_cast<int64_t>(synced)},
                {"syncing", syncing},
                {"sites", all},
                {"callbook", callbook_.message()}};
    }

    json sync() {
        const bool any =
            std::any_of(runners_.begin(), runners_.end(), [](const auto& r) { return r->is_on(); });
        if (!any) throw Refused("Turn on a site first.");
        ready();
        for (const auto& r : runners_) r->sync();
        return nullptr;
    }

    // The answer comes later, in `sites`.
    json test(const std::string& site) {
        for (const auto& r : runners_)
            if (site == r->id()) {
                ready();
                r->test();
                return {{"message", std::string("Asking ") + r->name() + "."}};
            }
        throw Refused("There's no such site.");
    }

    void ready() const {
        if (!logins_.known()) throw Refused("Try again in a moment.");
        if (!online_.clock().is_set()) throw Refused("Set the clock first, in Settings, System.");
        if (!online_.fetcher().has_network()) throw Refused("There's no internet.");
    }

    // The file is only opened here. What is kept is what it has for signing, with the other secrets.
    json certificate(const json& a) {
        const std::string& text = a.at("file").get_ref<const std::string&>();
        const auto file = text.size() <= biggest_certificate * 4 / 3 ? from_base64(text) : std::nullopt;
        if (!file) throw Refused("That isn't a certificate file. It ends in .p12.");
        const auto c = logbook::Certificate::from_p12(*file, a.value("password", ""));
        if (c.ends() < online_.clock().now())
            throw Refused("This certificate has ended. Ask LoTW for a new one.");
        settings_.change("set_secret", {{"name", "logbook.lotw.certificate"}, {"value", c.kept()}},
                         [](const Answer& a) {
                             if (!a.ok) log_warning("The certificate for LoTW couldn't be kept: " + a.error);
                         });
        return {{"call", c.call()},
                {"from", c.from()},
                {"until", c.until()},
                {"ends", static_cast<int64_t>(c.ends())}};
    }

    Online& online_;
    Service service_;
    Client settings_;
    logbook::Logins logins_;
    logbook::Callbook callbook_;
    std::vector<std::unique_ptr<logbook::Runner>> runners_;
    Loop::Id timer_ = 0;
};

std::unique_ptr<Part> logbook_part(Online& online) {
    return std::make_unique<LogbookPart>(online);
}
}  // namespace ox::online
