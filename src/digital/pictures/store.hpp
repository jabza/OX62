#pragma once
// The folder of pictures: /data/ox62/pictures. Each is a PNG, and what is known of it is in the file itself.
//
// Its name says when it began and where the radio was: "20261231-141200-14230000.png". A weather chart's
// has "chart-" before that. A name and a note are written as Display writes them into a screenshot.
//
// All of it is called on the loop. The slow part, packing and writing, is done on a thread of its own.
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "digital/worker.hpp"
#include "raster.hpp"

namespace ox::digital {
struct About {
    std::string kind;  // "Martin 1", "Weather chart", "Your own"
    bool complete = false;
    bool yours = false;
};

struct Saved {
    std::string file;
    double time = 0;
    int64_t hz = 0;
    About about;
    std::string name, note;
    int64_t bytes = 0;
};

std::string read_whole(const std::string& path);  // throws
// Whoever reads the file meanwhile has the old one or the new one, and never half of it. Throws.
void write_whole(const std::string& path, const std::string& bytes);

class Store {
public:
    // changed is called whenever the list is another one: first when the folder has been read. Not when a
    // picture that is in it has grown.
    Store(Loop& loop, std::string folder, std::function<void()> changed);

    std::vector<Saved> pictures() const;              // newest first, without charts
    std::string path(const std::string& file) const;  // refuses a name that isn't in the list

    // A name for a picture that begins now. Until its last put(), or drop(), it is coming in.
    std::string begin(double time, int64_t hz, bool chart = false);
    // Writes it, or writes it again with more in it. why is empty, or a sentence.
    using Done = std::function<void(const std::string& why)>;
    void put(const std::string& file, Raster picture, const About& about, bool last, Done done = {});
    void drop(const std::string& file);   // it wasn't one
    void leave(const std::string& file);  // nothing more comes, and it stays as it is
    // While the last one is still being written, a picture that grows can leave out a step.
    bool busy() const { return writing_ > 0; }

    // Both refuse a picture that is coming in.
    void change(const std::string& file, const std::string& name, const std::string& note);
    void remove(const std::string& file);

    // A picture of the person's own, from the web page. Refuses what clearly isn't one; what turns out to be
    // damaged is told to done.
    void add(const std::string& path, double time, Done done);

private:
    const Saved& find(const std::string& file) const;
    void keep_few(bool charts);
    std::string whole(const std::string& file) const { return folder_ + "/" + file; }

    std::string folder_;
    std::function<void()> changed_;
    std::map<std::string, Saved> all_;
    std::set<std::string> coming_;
    std::set<std::string> dropped_;  // and may still be written
    int writing_ = 0;
    Worker worker_;
};
}  // namespace ox::digital
