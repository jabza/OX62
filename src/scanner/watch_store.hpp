#pragma once
// The watches on the card, each in a folder of its own: what was heard in one file that only grows, and the
// recordings beside it. Every line is on the card before the next begins, so a power cut costs the recording
// under way and nothing else.
#include <cstdint>
#include <functional>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace ox::scanner {
using json = nlohmann::json;

struct WatchRow {
    int64_t hz = 0;
    std::string mode, name;
};

// Somebody was on air.
struct WatchMark {
    int n = 0;  // from 1, in the order they began
    size_t row = 0;
    int64_t from = 0;  // UTC seconds
    double seconds = 0, peak_dbm = -200;
    std::string file;  // "3.wav", or empty when it wasn't recorded
    bool saved = false;
};

struct Watch {
    std::string id;
    int64_t from = 0;
    int64_t until = 0;              // 0: until somebody stops it
    int64_t ended = 0;              // 0 while it runs
    std::string state = "running";  // or "finished" or "stopped"
    std::string why;                // a sentence, when it stopped before its time
    bool by_mcp = false;
    std::vector<WatchRow> rows;
    std::vector<WatchMark> marks;

    WatchMark* mark(int n);
};

struct WatchLimits {
    int64_t one = 2'000'000'000, all = 4'000'000'000;
    int64_t keep_free = 1'000'000'000;  // on the card
    size_t watches = 10;
    size_t marks = 3000;  // in one watch: nobody would look through more
};

class WatchStore {
public:
    // free_bytes says how much room the card has. What was still running when the radio went off has ended.
    WatchStore(std::string folder, std::function<int64_t()> free_bytes, WatchLimits limits = {});

    const std::vector<Watch>& all() const { return all_; }  // newest first
    Watch* find(const std::string& id);
    Watch* running();

    // Takes the oldest away when there are too many. Throws a Refused when the card won't have it.
    void begin(Watch watch);
    void write(const WatchMark& mark);  // of the one that runs: a new one, or more of the same
    void still_here(int64_t utc);       // so that it's known when the power went
    void end(const std::string& state, const std::string& why, int64_t utc);

    // Whether the running one may record more. It makes room first, where the oldest are in the way.
    bool room_to_record();
    bool full();  // the one that runs takes no more marks, but those it has go on
    std::string file_path(const Watch& watch, const std::string& file) const;

    void saved(const std::string& id, int n);
    void remove(std::string id);  // a copy, as it can be the one of the watch that goes
    void remove(const std::string& id, int n);

private:
    bool add_line(const std::string& id, const json& line);
    std::optional<Watch> read(const std::string& id);
    int64_t bytes_of(const std::string& id) const;

    std::string folder_;
    std::function<int64_t()> free_bytes_;
    WatchLimits limits_;
    std::vector<Watch> all_;
};
}  // namespace ox::scanner
