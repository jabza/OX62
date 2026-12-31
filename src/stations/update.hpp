#pragma once
// Fetching a newer stations.db. It only takes the place of the old one when it is signed by OX62, whole, of a
// format this version knows, and newer.
#include <atomic>
#include <functional>
#include <stdexcept>
#include <string>
#include <thread>

#include "common/loop.hpp"

namespace ox::stations {
// Why it didn't work, as a sentence for the person.
struct UpdateFailed : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Download {
    std::string address;  // of stations.db. Its signature is next to it, with .sig behind the name
    std::string keyring;  // the certificates that are trusted
    std::string file;     // where it goes
    std::string have;     // what the lists in use were made, "2026-12-31"
};

// Whether the signature belongs to exactly this file and was made with the key of one of the certificates.
bool is_signed(const std::string& file, const std::string& signature, const std::string& keyring);

// Does all of it. true when there is a newer list in place now, false when the one in use is the newest.
// Throws UpdateFailed. progress is called with percents; it stops when it answers false.
bool update_list(const Download& what, const std::function<bool(int)>& progress);

// The same on a thread of its own, one at a time.
class Updater {
public:
    explicit Updater(Loop& loop);
    ~Updater();
    Updater(const Updater&) = delete;
    Updater& operator=(const Updater&) = delete;

    bool running() const { return running_; }
    // Both functions are called on the loop. done: whether there is a newer list, and what went wrong if
    // anything did.
    void start(const Download& what, std::function<void(int percent)> progress,
               std::function<void(bool newer, const std::string& error)> done);

private:
    Loop& loop_;
    std::thread thread_;
    bool running_ = false;
    std::atomic<bool> stop_ = false;
    std::shared_ptr<bool> alive_ =
        std::make_shared<bool>(true);  // what is still in the loop's queue asks this
};
}  // namespace ox::stations
