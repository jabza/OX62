#pragma once
// The Watch app on the radio: it borrows it for the whole night, gets it back after a fault, and has Sound
// record. What it listens to and when is in night.hpp, what is on the card in watch_store.hpp.
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "around.hpp"
#include "night.hpp"
#include "receiver.hpp"
#include "watch_store.hpp"

namespace ox::scanner {
class Watcher : public Job, public WatchHands {
public:
    Watcher(Bus& bus, Receiver& receiver, const Around& around, std::function<void()> changed);
    ~Watcher() override;

    // Answers its id. until is UTC seconds, or 0 for as long as nobody stops it.
    std::string start(std::vector<WatchRow> rows, int64_t until, bool by_mcp);
    void stop(const std::string& why);
    bool running() const { return ticking_ != 0; }
    void save(const std::string& id, int n);
    void remove(const std::string& id, int n);  // n 0: all of it

    json list();
    json look(const std::string& id);

    void has_it() override;
    void lost(const std::string& why) override;
    void reading(double dbm) override;
    void picture(const Line& line) override;
    void person_tuned(const Spot& to) override;

private:
    void tune(const WatchRow& row) override;
    void record(const std::string& file, double seconds, double before_s) override;
    void record_stop() override;
    Watch& watch(const std::string& id);
    void take();
    void tick();
    void end(const std::string& state, const std::string& why);

    Loop& loop_;
    Receiver& receiver_;
    const Around& around_;
    Client sound_, radio_;
    std::function<void()> changed_;
    WatchStore store_;
    std::optional<Night> night_;  // from the moment that it first has the radio
    Ms again_ = 0;                // when it asks for the radio once more
    bool waiting_ = false;        // for that
    int recording_ = 0;           // counts, so that an answer about an earlier one says nothing
    std::optional<double> quiet_dbm_;
    bool battery_low_ = false;
    Loop::Id ticking_ = 0;
};
}  // namespace ox::scanner
