#include "services.hpp"

#include "words.hpp"

namespace ox {
static const json nothing;

const json& field(const json& from, const char* key) {
    if (!from.is_object()) return nothing;
    const auto it = from.find(key);
    return it == from.end() ? nothing : *it;
}

Services::Services(Bus& b) : bus(b), settings(b) {
    settings.on("", [this](const std::string& name, const json& value) {
        const auto it = wished_.find(name);
        if (it != wished_.end() && (it->second.answered || it->second.value == value)) wished_.erase(it);
        if (settings_changed) settings_changed();
    });
}

Client& Services::client(const std::string& service) {
    auto& known = clients_[service];
    if (!known) known = std::make_unique<Client>(bus, service);
    return *known;
}

Client::OnAnswer Services::answer(Done done, bool quiet, std::function<void()> not_done) {
    ++*waiting_;
    return [this, waiting = waiting_, done = std::move(done), quiet, not_done = std::move(not_done),
            page = for_page_](const Answer& a) {
        --*waiting;
        const ForPage as(*this, page);
        if (a.ok) {
            if (done) done(a.value);
            return;
        }
        if (!quiet && refused) refused(a.error);
        if (not_done) not_done();
    };
}

void Services::listen(const std::string& service, const std::string& action, const json& args, Done done,
                      std::function<void()> not_done) {
    client(service).listen(action, args, answer(std::move(done), false, std::move(not_done)));
}

void Services::look(const std::string& service, const std::string& what, const json& args, Done done) {
    ++*waiting_;
    client(service).look(what, args, [waiting = waiting_, done = std::move(done)](const Answer& a) {
        --*waiting;
        done(a.ok ? a.value : json());
    });
}

void Services::change(const std::string& service, const std::string& action, json args, Done done) {
    if (for_page_) args["user"] = "ox62-web";
    client(service).change(action, args, answer(std::move(done)));
}

void Services::send(const Press& press, const std::string& service, const std::string& action, json args,
                    Done done, std::function<void()> not_done) {
    const Sender* sender = press.sender();
    if (!sender) {
        if (refused) refused(tr("Sending from the web page is off. It's in Settings, under Web server."));
        if (not_done) not_done();
        return;
    }
    if (!sender->user.empty()) {
        args["user"] = sender->user;
        args["name"] = sender->name;
    }
    client(service).send(action, args, answer(std::move(done), false, std::move(not_done)));
}

void Services::end(const std::string& service, const std::string& action, const json& args,
                   std::function<void()> not_done) {
    if (action != "stop" && action != "hold" && action != "morse_stop" && action != "message_stop") return;
    client(service).send(action, args, answer({}, true, std::move(not_done)));
}

void Services::set(const json& values) {
    const uint64_t number = ++wishes_;
    for (const auto& [name, value] : values.items()) wished_[name] = {value, number, false};
    if (settings_changed) settings_changed();
    ++*waiting_;
    json asked = values;
    if (for_page_) asked["user"] = "ox62-web";
    settings.set(asked, [this, waiting = waiting_, values, number](const Answer& a) {
        --*waiting;
        for (const auto& [name, value] : values.items()) {
            const auto it = wished_.find(name);
            if (it == wished_.end() || it->second.number != number) continue;
            it->second.answered = true;
            if (!a.ok || settings.get(name, json()) == value) wished_.erase(it);
        }
        if (!a.ok && refused) refused(a.error);
        if (settings_changed) settings_changed();
    });
}

void Services::set(const std::string& name, const json& value) {
    json one = json::object();
    one[name] = value;
    set(one);
}

Look::Look(Services& services, const std::string& service, std::string what, std::function<void()> changed,
           json args)
    : what_(std::move(what)), args_(std::move(args)), client_(services.bus, service) {
    client_.on_presence([this, changed](bool there) {
        if (there || !known_) return;
        known_ = false;  // the last answer stays on the screen: a restart takes less than a second
        changed();
    });
    const auto take = [this, changed](const json& value) {
        known_ = true;
        value_ = value;
        changed();
    };
    if (args_.is_null())
        client_.follow(what_, take);
    else
        client_.follow(what_, take, [this] { return args_; });
}

const json& Look::row(int i) const {
    return i >= 0 && i < rows() ? value_[size_t(i)] : nothing;
}

void Look::ask(json args) {
    if (args == args_) return;
    args_ = std::move(args);
    again();
}

void Look::again() {
    client_.ask(what_);
}
}  // namespace ox
