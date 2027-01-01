#include "service.hpp"

#include "common/who.hpp"

namespace ox::morse {
Morse::Morse(Bus& bus)
    : service_(bus, "Morse"),
      settings_(bus),
      kept_(bus,
            [this] {
                practice_.known();
                chat_.known();
            }),
      news_(service_),
      borrow_(bus),
      hearing_(service_, settings_,
               {[this] { chat_.read(); }, [this] { chat_.changed(); },
                [this](const std::string& letter) { chat_.keyed(letter); }, [this] { chat_.touched(); }}),
      chat_(service_, settings_, hearing_, borrow_, kept_, news_,
            [this](const std::string& why) { lost(why); }),
      practice_(service_, settings_, hearing_, borrow_, kept_, news_,
                [this](const std::string& why) { lost(why); }),
      radio_(bus, "Radio") {
    offer();
    const auto radio_says = [this](const json& state) {
        borrow_.radio_says(state);
        hearing_.radio_says(state);
        chat_.radio_says(state);
        practice_.radio_says(state);
    };
    radio_.follow("state", radio_says);
    radio_.on_presence([radio_says](bool there) {
        if (!there) radio_says(nullptr);
    });
    service_.start();
}

void Morse::offer() {
    const auto add = [this](Door door, const char* action, std::function<void(const Caller&)> what) {
        const auto handler = [what](const json&, const Caller& c) -> json {
            not_from_mcp(c);
            what(c);
            return nullptr;
        };
        door == Door::listen ? service_.listen(action, handler) : service_.change(action, handler);
    };
    add(Door::listen, "chat_open", [this](const Caller& c) { open(Screen::chat, c); });
    add(Door::listen, "chat_close", [this](const Caller&) {
        if (screen_ == Screen::chat) close();
    });
    add(Door::change, "practice_open", [this](const Caller& c) { open(Screen::practice, c); });
    add(Door::change, "practice_close", [this](const Caller&) {
        if (screen_ == Screen::practice) close();
    });
}

void Morse::open(Screen which, const Caller& caller) {
    if (screen_ != which) {
        close();
        screen_ = which;
        which == Screen::chat ? chat_.open() : practice_.open();
    }
    openers_[caller.name] = service_.when_gone(caller, [this, name = caller.name] {
        openers_.erase(name);
        if (openers_.empty()) close(true);
    });
}

void Morse::close(bool alone) {
    openers_.clear();
    screen_ = Screen::none;
    chat_.close();
    practice_.close(alone);
}

// Not from within Borrow, which is still busy with it.
void Morse::lost(const std::string& why) {
    service_.loop().post([this, why, was = screen_] {
        if (screen_ != was) return;
        close();
        news_.tell(why, "warn");
    });
}
}  // namespace ox::morse
