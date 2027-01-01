#pragma once
// Chat: reads the band, sends what a person has pressed, and goes onto the other station's frequency before
// the first message to them. It's the only part of this service that can send.
#include <functional>
#include <optional>
#include <string>

#include "borrow.hpp"
#include "contact.hpp"
#include "digital/asker.hpp"
#include "hearing.hpp"
#include "outgoing.hpp"
#include "plain_english.hpp"

namespace ox::morse {
class Chat {
public:
    // lost: the radio was taken away.
    Chat(Service& service, Settings& settings, Hearing& hearing, Borrow& borrow, Kept& kept, News& news,
         std::function<void(const std::string& why)> lost);
    ~Chat();
    Chat(const Chat&) = delete;
    Chat& operator=(const Chat&) = delete;

    void known() { contact_.known(); }
    void open();
    void close();
    void radio_says(const json& state);
    void read();                            // Hearing has read something
    void changed();                         // or there is something else to tell
    void touched();                         // the key, while a text goes out
    void keyed(const std::string& letter);  // by hand

private:
    using Steady = std::chrono::steady_clock;
    struct Message {
        std::string text;
        int64_t page = 0;  // whom it's for
        bool answer = false;
    };
    void offer();

    // Sending
    void pressed(const json& args, const Caller& caller, const std::function<Message()>& make);
    Message own_words(const std::string& typed) const;
    Message ready_one(int n) const;
    std::optional<std::string> why_not_send() const;
    void go(Message message);
    std::optional<int> to_line_up(const Message& message);
    void line_up(int by_hz);
    void wait_for_the_chip();
    void transmit();
    void ended(bool whole, const std::string& why);
    void give_up(const std::string& why);
    void stop();
    bool lining_up() const { return waiting_ != 0; }

    void by_hand_ended();
    void translate();
    json look() const;

    Service& service_;
    Settings& settings_;
    Loop& loop_;
    Hearing& hearing_;
    Borrow& borrow_;
    News& news_;
    std::function<void(const std::string&)> lost_;
    Client radio_, sound_;
    Contact contact_;
    Outgoing outgoing_;
    digital::Asker asker_;
    PlainEnglish english_;

    json state_, ready_ = json::array();  // Radio's, and the messages of MSG
    bool open_ = false, tuned_ = false;   // by the person, since it was opened
    Steady::time_point opened_{};
    int64_t since_ = 0;  // whoever was heard from then on is in the list

    std::optional<Message> going_, next_;
    double began_ = 0;
    std::optional<int64_t> lined_up_;  // with whose page, or 0 before their callsign was read
    int64_t to_hz_ = 0;                // where the radio goes to line up, or went
    Loop::Id waiting_ = 0, asking_ = 0;
    int turn_ = 0;

    std::string by_hand_;
    double by_hand_began_ = 0, by_hand_time_ = 0;
    Loop::Id by_hand_ends_ = 0;

    std::string says_;  // their last message in plain English
    std::string said_;  // that message
    json told_;
};
}  // namespace ox::morse
