#include "door.hpp"

#include "common/who.hpp"
#include "letters.hpp"
#include "words.hpp"

namespace ox {
static Key key_in(const json& args) {
    const auto key = key_named(args.at("key").get<std::string>());
    if (!key || *key == Key::talk) throw Refused(tr("The radio has no such button."));
    return *key;
}

// All but `tell`, which any service with news may ask for, is for the web page. The Logbook on the radio's
// own screen asks here too, for its pictures.
static const std::vector<std::string> page{"ox62-web"}, page_and_screen{"ox62-web", "ox62-display"};

static How how_in(const json& args) {
    return args.value("how", "press") == "hold" ? How::hold : How::press;
}

static MessageLook::Kind kind_in(const std::string& kind) {
    using enum MessageLook::Kind;
    return kind == "err" ? err : kind == "warn" ? warn : kind == "info" ? info : ok;
}

DisplayDoor::DisplayDoor(Bus& bus, Display& display) : service_(bus, "Display"), display_(display) {
    service_.look("state", [this](const json&, const Caller&) { return state(); });
    service_.look("pictures", [this](const json&, const Caller&) { return display_.pictures().list(); });
    // What a page presses here can't send, wherever it leads: see Press. The other door is for a page that
    // may.
    service_.change("press", [this](const json& args, const Caller& caller) -> json {
        only_from(page, caller);
        const Services::ForPage as(display_.services);
        display_.press(Press::from_page(key_in(args), how_in(args)));
        return nullptr;
    });
    service_.send("press", [this](const json& args, const Caller& caller) -> json {
        const std::string name = args.value("name", "");
        if (display_.services.setting("web.transmit", "off") == "off")
            throw Refused(tr("Sending from the web page is off. It's in Settings, under Web server."));
        const Services::ForPage as(display_.services);
        display_.press(Press::from_page_to_send(key_in(args), how_in(args), caller.user, name));
        return nullptr;
    });
    service_.change("turn", [this](const json& args, const Caller& caller) -> json {
        only_from(page, caller);
        const auto knob = knob_named(args.at("knob").get<std::string>());
        if (!knob) throw Refused(tr("The radio has no such knob."));
        const int clicks = std::clamp(args.at("clicks").get<int>(), -100, 100);
        const Services::ForPage as(display_.services);
        display_.turn({*knob, clicks, false, false});
        return nullptr;
    });
    service_.change("type", [this](const json& args, const Caller& caller) -> json {
        only_from(page, caller);
        std::string text = args.at("text");
        if (display_.front().typing().empty()) throw Refused(tr("There is nothing to type in."));
        if (text.size() > 200) throw Refused(tr("That text is too long."));
        const Services::ForPage as(display_.services);
        while (!text.empty())
            if (const char32_t letter = take_letter(text); letter >= ' ' && letter != 0x7F)
                display_.type(letter, false);
        return nullptr;
    });
    service_.change("tell", [this](const json& args, const Caller&) -> json {
        display_.say_anywhere(args.at("text").get<std::string>(), kind_in(args.value("kind", "ok")));
        return nullptr;
    });
    // System shows codes too.
    service_.change("code", [this](const json& args, const Caller& caller) {
        only_from(page, caller);
        return code(args);
    });
    service_.change("picture_delete", [this](const json& args, const Caller& caller) -> json {
        only_from(page_and_screen, caller);
        display_.pictures().remove(args.at("file").get<std::string>());
        service_.changed("pictures");
        return nullptr;
    });
    service_.change("picture_change", [this](const json& args, const Caller& caller) -> json {
        only_from(page_and_screen, caller);
        display_.pictures().change(args.at("file").get<std::string>(), args.at("name").get<std::string>(),
                                   args.at("note").get<std::string>());
        service_.changed("pictures");
        return nullptr;
    });
    display_.front_changed = [this] { service_.changed("state", state()); };
    display_.pictures_changed = [this] { service_.changed("pictures"); };
    service_.start();
}

json DisplayDoor::state() const {
    json out{{"screen", display_.front().kind.name}, {"app", nullptr}};
    if (const std::string app = display_.app(); !app.empty()) out["app"] = app;
    if (const std::string typing = display_.front().typing(); !typing.empty()) out["typing"] = typing;
    return out;
}

json DisplayDoor::code(const json& args) {
    const int seconds = std::clamp(args.at("seconds").get<int>(), 0, 3600);
    const std::string kind = args.value("kind", "web"), name = args.value("name", "");
    if (!seconds) {
        if (kind == code_kind_) display_.answered(Card::Rank::code);
        return nullptr;
    }
    if (display_.asks(Card::Rank::code) && kind != code_kind_)
        throw Refused(tr("Another code is on the screen."));
    if (display_.known.sending() && kind != "ssh") throw Refused(tr("The radio is sending. Try again."));
    code_kind_ = kind;
    const std::string code = args.at("code").get<std::string>();
    Card card;
    card.rank = Card::Rank::code;
    CardLook& look = card.look;
    if (kind == "ssh") {
        // System says user@address.
        const size_t at = name.find('@');
        const std::string user = at == name.npos ? "ox62" : name.substr(0, at);
        const std::string address = at == name.npos ? name : name.substr(at + 1);
        look.title = tr("SSH is on");
        look.lines = {tr("Off again when you restart.")};
        look.facts = {{tr("User"), args.value("root", false) ? tr("{1} or root", {user}) : user},
                      {tr("Password"), code},
                      {tr("Address"), tr("{1} or {2}", {display_.known.address(), address})}};
        card.safe = tr("Close");
        card.deed = tr("Turn off");
        card.danger = false;
        card.then = [this](const Press&) { display_.services.change("System", "ssh", {{"on", false}}); };
    } else {
        // Only these can be drawn large.
        if (code.empty() || code.size() > 8 || code.find_first_not_of("0123456789") != code.npos)
            throw Refused(tr("A code has only digits."));
        look.code = code;
        if (kind == "mcp") {
            look.title = tr("Let MCP in");
            look.lines = {tr("Type this on the web page to add \"{1}\".", {name}),
                          tr("It can listen and tune. It can never transmit.")};
        } else if (kind == "bluetooth") {
            look.title = tr("Pair \"{1}\"", {name});
            look.lines = {tr("Type this on it, then press Enter.")};
        } else {
            look.title = tr("Let a new device in");
            look.lines = {name.empty()
                              ? tr("Type this in the browser.")
                              : tr("Type this at {1} on \"{2}\".", {display_.known.address(), name})};
        }
    }
    card.seconds = seconds;
    display_.ask(std::move(card));
    return nullptr;
}
}  // namespace ox
