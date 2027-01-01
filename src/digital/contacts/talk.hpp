#pragma once
// Talking to one station in RTTY, PSK31, PSK63, Olivia, JS8 and SSTV: the messages that are ready, words of
// one's own, JS8's lists, and the page for the contact. Nothing goes out here without a press.
#include <deque>
#include <optional>
#include <string>

#include "digital/digital.hpp"
#include "js8_list.hpp"
#include "logging.hpp"
#include "pages.hpp"
#include "people.hpp"
#include "running.hpp"
#include "wording.hpp"

namespace ox::digital::contacts {
class Talk {
public:
    Talk(Digital& digital, People& people, Logging& logging);
    ~Talk();
    Talk(const Talk&) = delete;
    Talk& operator=(const Talk&) = delete;

    // As in part.hpp. All but opened() are left out while a mode of another sort is open.
    void opened();
    void closed();
    void moved();
    void read(const Row& row);
    void read(const Words& words);
    void sending(const Wave& wave);
    void sent(bool whole);
    void stopped();
    bool armed() const { return !waiting_.empty(); }

    bool is_open() const { return sort_ != Sort::none; }
    void call_cq(const json& args, const Caller& caller);
    void more_is_known();

private:
    enum class Sort { none, typed, js8, sstv };
    // What goes out, or waits until the one before is out.
    struct Going {
        std::string name;  // of a message that was ready, or empty
        std::string text;
        int64_t page = 0;  // whom it's for, or 0
        bool cq = false;
        bool again = false;  // it was too late for its turn once
    };

    void offer();
    void change();

    // Sending
    using Make = std::function<Going()>;
    void pressed(const json& args, const Caller& caller, const Make& make);
    Going ready_one(const std::string& name, const json& args);
    Going own_words(const json& args);
    void go(Going going);
    void went_out(const Going& going);
    double next_turn() const;
    Fill fill() const;
    std::string wording_of(const std::string& name) const;
    std::string grid4() const;

    // What was heard
    void heard(const std::vector<Spoken>& spoken, double time);
    void heard(const Js8Message& m);
    Place place(double time) const;
    std::string where() const;

    // What comes of it
    void after();
    void look_before();
    void save(const Caller& caller);
    json contact() const;
    json wording() const;
    json list(bool stations) const;

    Digital& digital_;
    People& people_;
    Logging& logging_;
    Client logbook_;

    Sort sort_ = Sort::none;
    std::string where_;  // the mode, the frequency and whose radio it was, to see what is new
    int64_t hz_ = 0;
    Pages pages_;
    Running running_;
    Js8List js8_;

    std::deque<Going> waiting_;
    std::optional<Going> going_;
    double began_ = 0;  // when it began to go out. 0: it hasn't
    std::string likely_ = "cq";

    std::string talking_to_, before_for_;
    json before_, kept_;
    bool remembers_ = false;
    Loop::Id closing_ = 0, telling_ = 0;
};
}  // namespace ox::digital::contacts
