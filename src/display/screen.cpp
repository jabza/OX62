#include "screen.hpp"

#include "display.hpp"

namespace ox {
struct Screen::Borrowed {
    Client radio;
    json args;
    bool there = false;

    Borrowed(Bus& bus, json a) : radio(bus, "Radio"), args(std::move(a)) {
        radio.on_presence([this](bool now) {
            if (now) radio.listen("borrow", args);
            there = now;
        });
    }
    ~Borrowed() {
        if (there) radio.listen("give_back");
    }
};

Box Screen::own_box(Around around) {
    const int top = around == Around::all ? 116 : around == Around::panels ? 66 : 0;
    return {0, top, 800, 427 - top};
}

Screen::Screen(Display& d, Kind k) : kind(std::move(k)), root(d.new_level()), display(d) {}

Screen::~Screen() {
    lv_obj_delete(root);
}

void Screen::close() {
    open_.reset();
    lv_obj_set_hidden(root, true);
}

void Screen::changed() {
    display.changed();
}

Screen::Done Screen::while_open(Done done) {
    if (!done) return done;
    return [open = std::weak_ptr<char>(open_), done = std::move(done)](const json& answer) {
        if (!open.expired()) done(answer);
    };
}

void Screen::listen(const std::string& service, const std::string& action, const json& args, Done done) {
    display.services.listen(service, action, args, while_open(std::move(done)));
}
void Screen::change(const std::string& service, const std::string& action, const json& args, Done done) {
    display.services.change(service, action, args, while_open(std::move(done)));
}
void Screen::send(const Press& press, const std::string& service, const std::string& action, json args,
                  Done done) {
    display.services.send(press, service, action, std::move(args), while_open(std::move(done)));
}

void Screen::borrow(const json& args) {
    borrowed_ = std::make_unique<Borrowed>(display.services.bus, args);
}
}  // namespace ox
