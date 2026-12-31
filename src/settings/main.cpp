#include <sys/stat.h>

#include <fstream>
#include <vector>

#include "common/log.hpp"
#include "common/paths.hpp"
#include "service.hpp"

using namespace ox;

namespace {
json read_list() {
    std::ifstream file(paths::share("settings.json"));
    if (!file) throw std::runtime_error(paths::share("settings.json") + " is missing");
    return json::parse(file);
}
}  // namespace

int main() {
    umask(077);  // there are passwords in these files
    try {
        Loop loop;
        Bus bus(loop);
        Client display(bus, "Display");
        std::vector<std::string> troubles;
        // Said once Display is there to show it.
        display.on_presence([&](bool there) {
            if (!there) return;
            for (const auto& t : troubles) display.change("tell", {{"text", t}, {"kind", "err"}});
            troubles.clear();
        });

        const auto open = [&](const std::string& name, const Layout& layout, const std::string& subject) {
            std::string trouble;
            auto db = open_or_repair(paths::data(name), layout, subject, trouble);
            if (!trouble.empty()) troubles.push_back(trouble);
            return db;
        };

        const List list(read_list());
        Store store(list, open("settings.db", settings_layout, "Your settings were"));
        // Yesterday's copy, or none at all, doesn't know what you turned on today.
        if (!troubles.empty()) {
            store.set({{"transmit.rx_only", true}}, true);
            troubles.push_back("RX only is on, to be safe.");
        }
        SettingsService settings(bus, store);
        settings.start();

        // The radio doesn't need the Logbook to begin.
        Logbook logbook(open("logbook.db", logbook_layout, "Your Logbook was"));
        LogbookService contacts(bus, logbook, store);
        contacts.start();

        std::future<void> copying;
        const auto copy = [&] {
            copying = std::async(std::launch::async, [] {
                copy_for_tomorrow(paths::data("settings.db"));
                copy_for_tomorrow(paths::data("logbook.db"));
            });
        };
        loop.after(std::chrono::minutes(1), copy);
        loop.every(std::chrono::hours(1), copy);
        return loop.run();
    } catch (const std::exception& e) {
        log_error(e.what());
        return 1;
    }
}
