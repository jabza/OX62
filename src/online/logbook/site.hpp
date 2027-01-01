#pragma once
// One of the sites that keep logbooks: how it's talked to, and nothing else. What goes there and when is the
// same for all four, and is in runner.hpp.
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../online.hpp"
#include "contact.hpp"
#include "logins.hpp"

namespace ox::online::logbook {
// What became of a whole request.
enum class Went {
    done,       // it answered as it should
    refused,    // the login isn't right, so there is no use in asking anything again
    nothing,    // nothing has arrived there: another time
    not_known,  // it may have arrived, and no answer came back
};

struct Result {
    enum State {
        sent,
        refused,
        waiting,  // not with this login
        again,    // at once, as the site didn't say which of several it meant
    } state = sent;
    std::string why{};  // a sentence, when it's refused or waiting
};

struct Sent {
    Went went = Went::done;
    std::string message{};          // when it isn't done: for the person
    std::vector<Result> results{};  // when it is: one for each contact
};

struct Tested {
    bool works = false;
    std::string message{};  // "The certificate is good until 1 June 2029.", or why it doesn't work
};

// One contact after the other, as there can be many thousands.
using NextConfirmed = std::function<std::optional<Confirmed>()>;
struct Fetched {
    Went went = Went::done;
    std::string message{};
    NextConfirmed next{};
    std::string since{};  // for the next time, in the site's own way
};

enum class There { yes, no, not_known, no_login, no_answer };

class Site {
public:
    Site(Online& online, const Logins& logins) : online_(online), logins_(logins) {}
    virtual ~Site() = default;

    virtual const char* id() const = 0;    // as in the settings
    virtual const char* name() const = 0;  // as it calls itself

    // What a person still has to add, a sentence, or empty.
    virtual std::string missing_to_send() const = 0;
    virtual std::string missing_to_fetch() const { return missing_to_send(); }

    virtual bool one_login() const { return true; }  // for both

    virtual size_t at_once() const = 0;  // contacts in one request
    // Those that may not go together differ in this.
    virtual std::string group(const Contact&) const { return ""; }
    // Why this contact can't go there with the login there is, or empty.
    virtual std::string not_ours(const Contact&) const { return ""; }

    virtual void send(const std::vector<Contact>& contacts, std::function<void(const Sent&)> fn) = 0;
    // Without changing anything there.
    virtual void test(std::function<void(const Tested&)> fn) = 0;
    // since: what `Fetched` said the last time, or empty for all there is.
    virtual void fetch(const std::string& since, std::function<void(const Fetched&)> fn) = 0;
    // Whether it has this contact, for one that was sent and never answered.
    virtual void look_for(const Contact&, std::function<void(There)> fn) { fn(There::not_known); }

    virtual void login_changed() {}

protected:
    // When no answer came that can be used: whether something may have arrived.
    static Went without_answer(const Reply& r) {
        const bool turned_away =
            (r.status >= 400 && r.status < 500) || r.status == 301 || r.status == 307 || r.status == 308;
        return r.went && !turned_away ? Went::not_known : Went::nothing;
    }

    Online& online_;
    const Logins& logins_;
};

std::unique_ptr<Site> lotw_site(Online&, const Logins&);
std::unique_ptr<Site> qrz_site(Online&, const Logins&);
std::unique_ptr<Site> eqsl_site(Online&, const Logins&);
std::unique_ptr<Site> clublog_site(Online&, const Logins&);

// ---- What they put into a question

std::string url_encoded(const std::string& text);
// name=value&name=value
std::string form(const Fields& fields);
struct Upload {
    std::string type, body;
};
// A form with one file in it, as a browser sends it.
Upload upload(const Fields& fields, const std::string& field, const std::string& file_name,
              const std::string& file);
// A page without its tags and comments, one space where there were several.
std::string words_of(const std::string& html);
}  // namespace ox::online::logbook
