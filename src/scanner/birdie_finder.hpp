#pragma once
// The Birdies app's search, on the radio. It takes some minutes, and nothing else can listen meanwhile.
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "birdies.hpp"
#include "common/bus.hpp"
#include "receiver.hpp"

namespace ox::scanner {
class BirdieFinder : public Job {
public:
    BirdieFinder(Bus& bus, Receiver& receiver, std::function<void()> changed);
    ~BirdieFinder() override;

    void start(std::vector<Stretch> where);
    void stop();  // and keeps the ones from before
    bool running() const { return receiver_.has(*this); }
    json look() const;                       // null, or how far it is
    json result() const { return result_; }  // null, or how the last one ended

    void has_it() override;
    void lost(const std::string& why) override;
    void reading(double) override {}
    void picture(const Line& line) override;

private:
    void go_there();
    void finish();
    void ends(bool ok, size_t found, const std::string& words);

    Loop& loop_;
    Receiver& receiver_;
    Client stations_;
    std::function<void()> changed_;
    std::vector<Stretch> where_;
    std::optional<BirdieSearch> search_;
    Ms last_picture_ = 0;
    json result_;
    Loop::Id ticking_ = 0;
};
}  // namespace ox::scanner
