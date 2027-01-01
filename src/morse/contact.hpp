#pragma once
// Who you talk to in Chat: the page for the contact, saving it, and everybody who was heard. The rules are
// those of Digital modes and use its code, so that a contact is the same thing everywhere.
#include <chrono>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "common/settings.hpp"
#include "digital/contacts/logging.hpp"
#include "digital/contacts/pages.hpp"
#include "digital/contacts/people.hpp"
#include "digital/contacts/running.hpp"
#include "digital/turn_clock.hpp"
#include "kept.hpp"
#include "news.hpp"
#include "read_along.hpp"

namespace ox::morse {
class Contact {
public:
    // changed: there is something new in look().
    Contact(Service& service, Settings& settings, Kept& kept, News& news, std::function<void()> changed);
    ~Contact();
    Contact(const Contact&) = delete;
    Contact& operator=(const Contact&) = delete;

    void known();  // Kept is ready
    // Answers whether the dial has left them.
    bool radio_says(const json& state);
    void open();
    void close();

    // What was read, in Chat and outside of it: everybody who was heard goes to the Logbook.
    void read(const Reading& now);
    // A message of ours that is out, by Chat or by hand.
    struct Sent {
        std::string text;
        double began = 0;     // UTC
        int64_t page = 0;     // whom it was for. 0: whose page is open
        bool answer = false;  // it was MSG's Answer, which begins a contact
    };
    void sent(const Sent& s);
    // The dial goes there for us, and that isn't leaving them.
    void lining_up(int64_t to_hz) { here_hz_ = to_hz; }

    const digital::contacts::Page* page() const { return pages_.open(); }
    // It turned to somebody else by itself, and who presses now may have read the one before.
    bool just_turned() const { return std::chrono::steady_clock::now() - turned_ < std::chrono::seconds(1); }
    std::optional<std::string> why_not_save() const;
    json look() const;

private:
    using Page = digital::contacts::Page;
    using Spoken = digital::contacts::Spoken;
    void offer();
    void save();
    void heard(const std::vector<Spoken>& spoken, const std::optional<Sender>& from);
    void note(const Reading& now);
    void after();
    void look_before();
    std::string call() const;  // on the page that is open
    std::string my_call() const;
    digital::contacts::Place place() const;
    json km(const Page& p, const std::optional<digital::contacts::Known>& known) const;

    Service& service_;
    Settings& settings_;
    Kept& kept_;
    News& news_;
    std::function<void()> changed_;
    digital::Clock clock_;
    digital::contacts::Logging logging_;
    digital::contacts::People people_;
    digital::contacts::Pages pages_;
    digital::contacts::Running running_;
    Client logbook_;

    json radio_;
    bool open_ = false, known_ = false;
    int64_t here_hz_ = 0;  // where they were heard, chosen or called last
    bool called_ = false;  // our CQ is the last thing we sent, so whoever gives a callsign answers it
    uint64_t line_ = 0;    // the newest of theirs, and how much of it was looked at
    size_t letters_ = 0;
    bool whole_ = false;  // and whether it had ended, and whom it was from
    std::string who_;
    bool others_ = false;  // somebody else's callsign is in it too
    std::string noted_;    // the last one who went to the Logbook as heard
    std::string last_call_, before_for_;
    std::chrono::steady_clock::time_point turned_{};
    json before_;
    std::set<int64_t> open_entries_;  // in the Logbook, of a contact that isn't over
    Loop::Id telling_ = 0;
};

// Whether it calls anyone: "CQ CQ DE N0CALL", "TEST N0CALL".
bool is_cq(const std::string& text);
}  // namespace ox::morse
