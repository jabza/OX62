#pragma once
// The Morse service: what is sent where the radio is tuned, for the main screen, Scanner and MCP; Chat, which
// also sends; and the lessons, which never do.
//
// On Look: reading, text, chat, contact, practice, scores and news. On Listen: read, chat_open and
// chat_close. On Change: practice_open, practice_close, everything about a lesson, and the contact. On Send:
// say, message and send_stop. docs/services.md describes them, under Morse.
#include <map>
#include <string>

#include "chat.hpp"
#include "practice.hpp"

namespace ox::morse {
class Morse {
public:
    explicit Morse(Bus& bus);

private:
    enum class Screen { none, chat, practice };
    void offer();
    void open(Screen which, const Caller& caller);
    void close(bool alone = false);  // alone: nobody closed it
    void lost(const std::string& why);

    Service service_;
    Settings settings_;
    Kept kept_;
    News news_;
    Borrow borrow_;
    Hearing hearing_;
    Chat chat_;
    Practice practice_;
    Client radio_;

    // One at a time, for as long as somebody who opened it is there.
    Screen screen_ = Screen::none;
    std::map<std::string, Bus::Watch> openers_;
};
}  // namespace ox::morse
