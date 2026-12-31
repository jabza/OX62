#pragma once
// The screenshots, which Logbook and the web page list through org.ox62.Display, and reading any picture from
// its file.
#include <ctime>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "common/bus.hpp"

namespace ox {
struct Pixels {
    int w = 0, h = 0;
    std::vector<uint8_t> dots;  // four bytes each, blue first
};

class Pictures {
public:
    explicit Pictures(Loop& loop) : loop_(loop) {}
    ~Pictures() {
        if (writing_.joinable()) writing_.join();
        if (reading_.joinable()) reading_.join();
    }
    // Writing takes a while, so it's done beside the loop, one after another. done gets a sentence when it
    // couldn't.
    void save(std::vector<uint8_t> picture, int64_t hz, std::function<void(const std::string& why_not)> done);
    json list() const;  // [{file, path, time, hz, kind, bytes, name, note}], newest first
    void remove(const std::string& file);
    void change(const std::string& file, const std::string& name, const std::string& note);

    struct Shot {
        std::vector<uint8_t> picture;
        int64_t hz;
        std::time_t time;
        std::function<void(const std::string& why_not)> done;
    };

    // Reads any PNG and makes it as large as w times h allows, for ink and paper only when one_bit. That
    // takes a while too. done gets nothing for a file that can't be read, and isn't called once owner is
    // gone.
    struct Wanted {
        std::string path;
        int w = 0, h = 0;
        bool one_bit = false;
        std::weak_ptr<void> owner;
        std::function<void(std::shared_ptr<const Pixels>)> done;
    };
    void read(Wanted wanted);

private:
    void write_next();
    void read_next();

    Loop& loop_;
    std::thread writing_, reading_;
    std::deque<Shot> to_write_;
    bool saving_ = false;
    std::deque<Wanted> wanted_;
    bool busy_ = false;  // with reading one
};
}  // namespace ox
