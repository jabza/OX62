// Every user tries every door of every service, the ways around the doors too. What should come out is read
// from the tables in docs/services.md, so this fails when that page and the rules don't say the same.
#include <grp.h>
#include <pwd.h>
#include <sys/wait.h>
#include <unistd.h>

#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include "check.hpp"
#include "common/bus.hpp"

using namespace ox;

namespace {
const std::vector<std::string> interfaces = {"org.ox62.Look1", "org.ox62.Listen1", "org.ox62.Change1",
                                             "org.ox62.Send1"};
// Programs that aren't OX62's own, and that only System may talk to.
const std::vector<std::string> others = {"org.freedesktop.NetworkManager", "fi.w1.wpa_supplicant1",
                                         "org.bluez", "de.pengutronix.rauc", "org.freedesktop.systemd1"};

struct Table {
    std::map<std::string, std::vector<std::string>> names_of;  // by user
    std::set<std::string> may_send;                            // users
};

// The cells of one line of a table, without the spaces and quotes around them.
std::vector<std::string> cells(const std::string& line, char between = '|') {
    std::vector<std::string> out;
    std::istringstream in(line);
    for (std::string cell; std::getline(in, cell, between);) {
        const size_t from = cell.find_first_not_of(" `"), to = cell.find_last_not_of(" `");
        out.push_back(from == std::string::npos ? "" : cell.substr(from, to - from + 1));
    }
    return out;
}

Table read_table(const char* path) {
    std::ifstream in(path);
    Table t;
    std::string senders;
    std::map<std::string, std::string> user_of;  // by name on D-Bus
    for (std::string line; std::getline(in, line);) {
        const auto cell = cells(line);
        if (cell.size() < 5) continue;
        if (cell[1].starts_with("ox62-"))
            for (const auto& name : cells(cell[2], ',')) {
                t.names_of[cell[3]].push_back(name);
                user_of[name] = cell[3];
            }
        else if (senders.empty() && cell[1] == "Send")
            senders = cell[4];
    }
    const std::map<std::string, std::string> spoken = {{"Web server", "Web"},
                                                       {"USB cable", "Usb"},
                                                       {"Digital modes", "Digital"},
                                                       {"Antenna check", "Antenna"},
                                                       {"Display", "Display"},
                                                       {"Morse", "Morse"},
                                                       {"Sound", "Sound"}};
    for (const auto& name : cells(senders, ',')) t.may_send.insert(user_of.at(spoken.at(name)));
    return t;
}

bool may(const Table& t, const std::string& user, size_t door) {
    if (!t.names_of.contains(user)) return false;  // not one of OX62's own
    if (door <= 1) return true;
    if (door == 2) return user != "ox62-mcp";
    return t.may_send.contains(user);
}

void become(const std::string& user) {
    const passwd* p = getpwnam(user.c_str());
    if (!p || initgroups(p->pw_name, p->pw_gid) || setgid(p->pw_gid) || setuid(p->pw_uid)) _exit(9);
}

// Runs fn as another user and gives how many of its checks failed.
int as(const std::string& user, const std::function<void()>& fn) {
    const pid_t child = fork();
    if (!child) {
        check_failures = 0;
        become(user);
        fn();
        std::fflush(stderr);
        _exit(std::min(check_failures, 100));
    }
    int status = 0;
    waitpid(child, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 101;
}

void serve(const std::vector<std::string>& names, int ready) {
    Loop loop;
    Bus bus(loop);
    std::vector<std::unique_ptr<Service>> services;
    for (const auto& name : names) {
        auto& s = services.emplace_back(std::make_unique<Service>(bus, name));
        const auto yes = [](const json&, const Caller&) -> json { return true; };
        s->look("try", yes);
        s->listen("try", yes);
        s->change("try", yes);
        s->send("try", yes);
        s->listen("say", [&s = *s](const json&, const Caller&) -> json {
            s.changed("try", 1);
            return true;
        });
        s->start();
    }
    [[maybe_unused]] auto n = write(ready, "1", 1);
    loop.run();
}

pid_t start_as(const std::string& user, const std::function<void(int)>& fn) {
    int fd[2];
    if (pipe(fd)) std::abort();
    const pid_t child = fork();
    if (!child) {
        become(user);
        fn(fd[1]);
        _exit(0);
    }
    close(fd[1]);
    char c;
    if (read(fd[0], &c, 1) != 1) {
        std::fprintf(stderr, "%s can't have its own names\n", user.c_str());
        ++check_failures;
    }
    close(fd[0]);
    return child;
}

std::string owner(Bus& bus, const std::string& name) {
    sd_bus_message* r = nullptr;
    const char* unique = "";
    sd_bus_call_method(bus.raw(), "org.freedesktop.DBus", "/", "org.freedesktop.DBus", "GetNameOwner",
                       nullptr, &r, "s", name.c_str());
    if (r) sd_bus_message_read(r, "s", &unique);
    const std::string out = unique;
    sd_bus_message_unref(r);
    return out;
}

// Whether D-Bus let the call through, whatever came of it.
bool gets_through(Bus& bus, const std::string& to, const std::string& path, const char* interface,
                  const char* member) {
    sd_bus_error e = SD_BUS_ERROR_NULL;
    sd_bus_message *m = nullptr, *r = nullptr;
    sd_bus_message_new_method_call(bus.raw(), &m, to.c_str(), path.c_str(), interface, member);
    sd_bus_message_append(m, "ss", "try", "");
    const int result = sd_bus_call(bus.raw(), m, 5'000'000, &e, &r);
    const bool through = result >= 0 || !sd_bus_error_has_name(&e, SD_BUS_ERROR_ACCESS_DENIED);
    sd_bus_message_unref(m);
    sd_bus_message_unref(r);
    sd_bus_error_free(&e);
    return through;
}

void try_everything(const Table& t, const std::string& user) {
    Loop loop;
    Bus bus(loop);
    const auto say = [&](const std::string& what) { return user + " " + what; };
    for (const auto& [service_user, names] : t.names_of) {
        for (const auto& name : names) {
            const std::string known = "org.ox62." + name, path = "/org/ox62/" + name;
            for (const auto& to : {known, owner(bus, known)}) {
                for (size_t door = 0; door < 4; ++door) {
                    const bool got =
                        gets_through(bus, to, path, interfaces[door].c_str(), door ? "Do" : "Get");
                    if (got != may(t, user, door)) {
                        ++check_failures;
                        std::fprintf(stderr, "%s: %s of %s as %s\n", user.c_str(), interfaces[door].c_str(),
                                     name.c_str(), got ? "let through" : "refused");
                    }
                }
                CHECK_EQ(say(gets_through(bus, to, path, nullptr, "Do") ? "yes" : "no"), say("no"));
                CHECK_EQ(say(gets_through(bus, to, path, "org.ox62.Send2", "Do") ? "yes" : "no"), say("no"));
                CHECK_EQ(
                    say(gets_through(bus, to, path, "org.freedesktop.DBus.Properties", "Set") ? "yes" : "no"),
                    say("no"));
            }
            // The names are taken now, so a user who may have one is told "exists" and the others "denied".
            const int own = sd_bus_request_name(bus.raw(), (known + ".x").c_str(), 0);
            const int taken = sd_bus_request_name(bus.raw(), known.c_str(), 0);
            CHECK_EQ(say(std::to_string(own)), say(std::to_string(-EACCES)));
            CHECK_EQ(say(name + std::to_string(taken)),
                     say(name + std::to_string(user == service_user ? -EEXIST : -EACCES)));
        }
    }
    // PipeWire isn't one of ours and does ask BlueZ, so what those programs allow by themselves is left as it
    // is.
    if (t.names_of.contains(user))
        for (const auto& to : others)
            CHECK_EQ(say(to + (gets_through(bus, to, "/", "org.ox62.Look1", "Get") ? " yes" : " no")),
                     say(to + (user == "root" ? " yes" : " no")));
    sd_bus_error e = SD_BUS_ERROR_NULL;
    const bool listens_in =
        sd_bus_call_method(bus.raw(), "org.freedesktop.DBus", "/org/freedesktop/DBus",
                           "org.freedesktop.DBus.Monitoring", "BecomeMonitor", &e, nullptr, "asu", 0, 0) >= 0;
    CHECK_EQ(say(listens_in ? "yes" : "no"), say(user == "root" ? "yes" : "no"));
    sd_bus_error_free(&e);
}

// How often listener hears "try" from Settings while fn runs as sender. fn is given D-Bus's own name for the
// listener.
int hears(const std::string& listener, const std::string& sender,
          const std::function<void(Bus&, const char* listener)>& fn) {
    int fd[2];
    if (pipe(fd)) std::abort();
    const pid_t child = fork();
    if (!child) {
        become(listener);
        Loop loop;
        Bus bus(loop);
        int seen = 0;
        Client settings(bus, "Settings");
        settings.follow("try", [&](const json&) { ++seen; });
        const char* me = nullptr;
        sd_bus_get_unique_name(bus.raw(), &me);
        loop.after(Millis(50), [&] { [[maybe_unused]] auto n = write(fd[1], me, std::strlen(me) + 1); });
        loop.after(Millis(300), [&] { loop.stop(); });
        loop.run();
        _exit(seen);
    }
    char name[64] = "";
    [[maybe_unused]] auto n = read(fd[0], name, sizeof name);
    as(sender, [&] {
        Loop loop;
        Bus bus(loop);
        fn(bus, name);
        sd_bus_flush(bus.raw());
    });
    int status = 0;
    waitpid(child, &status, 0);
    return WEXITSTATUS(status);
}

void change_settings(Bus& bus, const char*) {
    Client(bus, "Settings").wait(Door::listen, "say");
}

void pretend_to_everyone(Bus& bus, const char*) {
    sd_bus_emit_signal(bus.raw(), "/org/ox62/Settings", "org.ox62.Look1", "Changed", "ss", "try", "1");
}

void pretend_to_one(Bus& bus, const char* listener) {
    sd_bus_emit_signal_to(bus.raw(), listener, "/org/ox62/Settings", "org.ox62.Look1", "Changed", "ss", "try",
                          "1");
}

// Whether a signal like BlueZ's gets from one user to root's programs.
bool reaches_root(const std::string& sender) {
    int fd[2];
    if (pipe(fd)) std::abort();
    const pid_t child = fork();
    if (!child) {
        Loop loop;
        Bus bus(loop);
        int seen = 0;
        sd_bus_match_signal(
            bus.raw(), nullptr, "org.bluez", nullptr, "org.freedesktop.DBus.Properties", "PropertiesChanged",
            [](sd_bus_message*, void* data, sd_bus_error*) { return ++*static_cast<int*>(data); }, &seen);
        const char* me = nullptr;
        sd_bus_get_unique_name(bus.raw(), &me);
        [[maybe_unused]] auto n = write(fd[1], me, std::strlen(me) + 1);
        loop.after(Millis(200), [&] { loop.stop(); });
        loop.run();
        _exit(seen);
    }
    char name[64] = "";
    [[maybe_unused]] auto n = read(fd[0], name, sizeof name);
    as(sender, [&] {
        Loop loop;
        Bus bus(loop);
        sd_bus_emit_signal_to(bus.raw(), name, "/", "org.freedesktop.DBus.Properties", "PropertiesChanged",
                              "");
        sd_bus_flush(bus.raw());
    });
    int status = 0;
    waitpid(child, &status, 0);
    return WEXITSTATUS(status) != 0;
}
}  // namespace

int main(int, char** argv) {
    const Table t = read_table(argv[1]);
    CHECK_EQ(t.names_of.size(), 14u);
    CHECK_EQ(t.may_send.size(), 7u);
    CHECK(!t.may_send.contains("ox62-mcp"));

    std::vector<pid_t> running;
    for (const auto& [user, names] : t.names_of)
        running.push_back(start_as(user, [&](int ready) { serve(names, ready); }));
    // One program for each, as D-Bus looks at every name the one that is asked has.
    for (const auto& name : others)
        running.push_back(start_as("root", [&](int ready) {
            Loop loop;
            Bus bus(loop);
            sd_bus_request_name(bus.raw(), name.c_str(), 0);
            [[maybe_unused]] auto n = write(ready, "1", 1);
            loop.run();
        }));

    std::vector<std::string> users = {"nobody", "pipewire"};
    for (const auto& [user, names] : t.names_of) users.push_back(user);
    for (const auto& user : users) check_failures += as(user, [&] { try_everything(t, user); });

    CHECK_EQ(hears("ox62-radio", "ox62-mcp", change_settings),
             2);  // the value it begins with, and the change
    CHECK_EQ(hears("root", "ox62-mcp", change_settings), 2);
    CHECK_EQ(hears("nobody", "ox62-mcp", change_settings), 0);
    for (const char* sender : {"ox62-mcp", "nobody"}) {
        CHECK_EQ(hears("ox62-radio", sender, pretend_to_everyone), 1);
        CHECK_EQ(hears("ox62-radio", sender, pretend_to_one), 1);
    }
    CHECK(reaches_root("root"));
    CHECK(!reaches_root("ox62-mcp"));

    for (const pid_t p : running) kill(p, SIGTERM);
    for (const pid_t p : running) waitpid(p, nullptr, 0);
    return checks_failed();
}
