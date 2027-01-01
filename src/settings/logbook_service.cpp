#include <algorithm>
#include <filesystem>

#include "common/base64.hpp"
#include "common/log.hpp"
#include "common/who.hpp"
#include "service.hpp"

namespace ox {
namespace {
// The screen and the web page: whoever sits there.
const std::vector<std::string> people = {"ox62-display", "ox62-web"};
// Morse and the digital modes write down who they've talked to, too.
const std::vector<std::string> writers = {"ox62-display", "ox62-web", "ox62-digital", "ox62-morse"};

Logbook::Same same_for(const Caller& caller) {
    const bool program = caller.user == "ox62-digital" || caller.user == "ox62-morse";
    return program ? Logbook::Same::second : Logbook::Same::minute;
}
}  // namespace

LogbookService::LogbookService(Bus& bus, Logbook& logbook, const Store& settings)
    : logbook_(logbook), settings_(settings), service_(bus, "Logbook"), stations_(bus, "Stations") {
    logbook_.after_start();
    look();
    contacts();
    heard();
    files();
    stations_.on_presence([this](bool there) {
        stations_there_ = there;
        find_countries();
    });
}

// Whoever follows one of these asks again when its own name comes by.
void LogbookService::contacts_changed() {
    for (const char* what :
         {"contacts", "contacts_map", "contact", "summary", "worked", "bands", "sites", "uploads"})
        service_.changed(what);
    find_countries();
}
void LogbookService::heard_changed() {
    for (const char* what : {"heard", "heard_map", "bands"}) service_.changed(what);
    find_countries();
}

std::vector<std::string> LogbookService::sites() const {
    std::vector<std::string> on;
    for (const auto& site : Uploads::sites())
        if (settings_.settings().value("logbook." + site + ".on", false)) on.push_back(site);
    return on;
}

void LogbookService::look() {
    const auto look = [this](const char* what, auto fn) {
        service_.look(what, [fn](const json& args, const Caller&) -> json { return fn(args); });
    };
    look("contacts", [this](const json& args) { return logbook_.contacts(args); });
    look("contacts_map", [this](const json& args) { return logbook_.contacts_map(args); });
    look("contact", [this](const json& args) { return logbook_.contact(args.at("id")); });
    look("summary", [this](const json& args) { return logbook_.summary(args); });
    look("worked", [this](const json& args) { return logbook_.worked(args); });
    look("bands", [this](const json& args) { return logbook_.bands(args.at("list")); });
    look("heard", [this](const json& args) { return logbook_.heard.list(args, my_grid()); });
    look("heard_map", [this](const json& args) { return logbook_.heard.map(args, my_grid()); });
    look("sites", [this](const json&) { return logbook_.uploads.counts(); });
    look("uploads", [this](const json& args) -> json {
        const std::vector<std::string> on = sites();
        const std::string site = args.at("site");
        const bool goes = args.value("now", false) || args.value("state", "") == "unknown" ||
                          settings_.settings().value("logbook.auto_sync", true);
        if (!goes || std::find(on.begin(), on.end(), site) == on.end()) return json::array();
        return logbook_.uploads.waiting(args);
    });
}

// What a contact doesn't say about you is as in the settings.
json LogbookService::with_mine(json contact) const {
    if (!contact.is_object()) return contact;  // which is refused further on
    const json& mine = settings_.settings();
    if (!contact.contains("station_callsign") && mine.at("me.call") != "")
        contact["station_callsign"] =
            mine.at("me.call").get<std::string>() + mine.at("me.ending").get<std::string>();
    if (!contact.contains("my_gridsquare")) contact["my_gridsquare"] = my_grid();
    return contact;
}

void LogbookService::contacts() {
    service_.change("contact_add", [this](const json& args, const Caller& caller) {
        only_from(writers, caller);
        const int64_t id = logbook_.add(with_mine(args), sites(), same_for(caller));
        added_by_[id] = caller.user;
        contacts_changed();
        return json{{"id", id}};
    });
    service_.change("contact_change", [this](const json& args, const Caller& caller) {
        // Morse goes on filling in the contact that it has begun. All the others are for people only.
        const auto its_own = added_by_.find(args.at("id"));
        if (its_own == added_by_.end() || its_own->second != caller.user) only_from(people, caller);
        logbook_.change(args, same_for(caller));
        contacts_changed();
        return json();
    });
    service_.change("contact_delete", [this](const json& args, const Caller& caller) {
        only_from(people, caller);
        logbook_.remove(args.at("id"));
        added_by_.erase(args.at("id"));  // the next contact can get the same number
        contacts_changed();
        return json();
    });
    service_.change("contacts_add", [this](const json& args, const Caller& caller) {
        only_from(people, caller);
        json lines = args.at("contacts");
        for (auto& line : lines) line = with_mine(line);
        const bool only_check = args.value("only_check", false);
        const json answer = logbook_.add_lines(lines, sites(), only_check);
        if (!only_check) contacts_changed();
        return answer;
    });
    service_.change("send_older", [this](const json& args, const Caller& caller) {
        only_from(people, caller);
        const int64_t waiting = logbook_.uploads.send_older(args.at("site"));
        contacts_changed();
        return json{{"contacts", waiting}};
    });
    service_.change("upload_done", [this](const json& args, const Caller& caller) {
        only_from({"ox62-online"}, caller);
        const json contacts = logbook_.uploads.done_all(args.at("site"), args.at("contacts"));
        contacts_changed();
        return contacts;
    });
    service_.change("confirmed", [this](const json& args, const Caller& caller) {
        only_from({"ox62-online"}, caller);
        const int found = logbook_.mark_confirmed(args.at("site"), args.at("contacts"));
        if (found) contacts_changed();
        return json(found);
    });
}

void LogbookService::heard() {
    // It's about receiving, but only what a decoder of ours read counts as heard by the radio.
    service_.listen("heard_add", [this](const json& args, const Caller& caller) {
        only_from({"ox62-digital", "ox62-morse"}, caller);
        const int kept = logbook_.heard.add(args, caller.user == "ox62-morse" ? "morse" : "digital");
        heard_changed();
        return json(kept);
    });
    service_.change("heard_write", [this](const json& args, const Caller& caller) {
        only_from(people, caller);
        const bool only_check = args.value("only_check", false);
        const json answer = logbook_.heard.write(args.at("entries"), only_check);
        if (!only_check) heard_changed();
        return answer;
    });
    service_.change("heard_change", [this](const json& args, const Caller& caller) {
        only_from(people, caller);
        logbook_.heard.change(args);
        heard_changed();
        return json();
    });
    service_.change("heard_delete", [this](const json& args, const Caller& caller) {
        only_from(people, caller);
        logbook_.heard.remove(args.at("id"));
        heard_changed();
        return json();
    });
    service_.change("heard_clear", [this](const json& args, const Caller& caller) {
        only_from({"ox62-web"}, caller);
        const bool only_count = args.value("only_count", false);
        const json answer = logbook_.heard.clear(only_count);
        if (!only_count) heard_changed();
        return answer;
    });
}

void LogbookService::files() {
    service_.change("export_adif", [this](const json& args, const Caller& caller) {
        only_from(people, caller);
        return logbook_.export_adif(args);
    });
    service_.change("import_adif", [this](const json& args, const Caller& caller) {
        only_from(people, caller);
        const bool only_count = args.value("only_count", false);
        // A log in Latin-1 wouldn't come through as text.
        const auto bytes = args.contains("base64") ? from_base64(args["base64"].get_ref<const std::string&>())
                                                   : args.at("text").get<std::string>();
        if (!bytes) throw Refused("That file didn't arrive as it should. Try again.");
        const json result = logbook_.import_part(*bytes, args.value("from", size_t{0}),
                                                 args.value("more", size_t{0}), only_count);
        if (only_count) return result;
        contacts_changed();
        heard_changed();
        return result;
    });
    service_.change("export", [this](const json&, const Caller& caller) {
        only_from({"root"}, caller);
        const std::string file = backup_file("logbook.db");
        logbook_.export_to(file);
        return json{{"file", file}};
    });
    service_.change("import", [this](const json&, const Caller& caller) {
        only_from({"root"}, caller);
        const BackupFile file("logbook.db");
        const int added = logbook_.import_from(file.path);
        contacts_changed();
        heard_changed();
        return json{{"added", added}};
    });
}

// Stations knows which country a callsign is from, and which one a station that you wrote down is in. It's
// asked afterwards, so saving never waits for it.
void LogbookService::find_countries() {
    if (!stations_there_ || asking_) return;
    const json calls = logbook_.without_country(), names = logbook_.heard.without_country().names;
    if (!calls.empty()) {
        ask_stations("country_of", {{"calls", calls}}, [this](const json& found) {
            if (!found.empty()) logbook_.set_countries(found);
            return !found.empty();
        });
    } else if (!names.empty()) {
        const std::string name = names[0];
        ask_stations("station", {{"name", name}}, [this, name](const json& found) {
            const bool same = found.is_object() && found.value("name", "") == name;
            logbook_.heard.set_country(name, false, same ? found.value("country", "") : "",
                                       same ? found : json::object());
            return true;
        });
    }
}

// `take` says whether there may be more to ask.
void LogbookService::ask_stations(const std::string& what, const json& args,
                                  std::function<bool(const json&)> take) {
    asking_ = true;
    stations_.look(what, args, [this, take = std::move(take)](const Answer& a) {
        asking_ = false;
        try {
            if (!a.ok || !take(a.value)) return;
        } catch (const std::exception& e) {
            log_error(std::string("Countries: ") + e.what());
            return;
        }
        for (const char* one :
             {"contacts", "contacts_map", "contact", "summary", "worked", "heard", "heard_map"})
            service_.changed(one);
        find_countries();
    });
}
}  // namespace ox
