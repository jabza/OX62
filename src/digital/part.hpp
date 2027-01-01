#pragma once
// The four parts that fill this service, each in a folder of its own: turns, contacts, text and pictures. A
// part brings its modes, adds what it has to the doors in its constructor, and is told what happens. It
// works only through Digital (digital.hpp) and never through another part.
//
// Everything here is called on the loop.
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "modes.hpp"
#include "reader.hpp"
#include "sender.hpp"
#include "turn_clock.hpp"

namespace ox::digital {
class Digital;

class Part {
public:
    virtual ~Part() = default;
    virtual std::vector<Mode> modes() { return {}; }

    // A mode was opened, or another one or another kind of it, or another person's callsign was set. Its
    // reader and sender are new. Digital::open_now() says what is open.
    virtual void opened() {}
    // Its reader and sender are about to go.
    virtual void closed() {}
    // The same mode on another frequency: nobody who was read before is here. What was going out is cut, and
    // sent() doesn't come for it. Each part ends what it has armed, as nobody pressed for this frequency.
    // Between bands with LSB-D and USB-D its reader and sender are new as well.
    virtual void moved() {}
    virtual void turn(const Turn&) {}  // it begins

    // What the reader found, given to all parts.
    virtual void read(const Row&) {}
    virtual void read(const Words&) {}
    virtual void read(const Picture&) {}

    // What was given to Digital::send() begins to go out, once for each turn it takes.
    virtual void sending(const Wave&) {}
    // All of it is out. false: it was ready too late for its turn, and nothing went out.
    virtual void sent(bool) {}
    // It's over with sending until a person presses again: Stop, RX only, a bad antenna, somebody talks,
    // another mode, a page that is gone. Whatever was armed isn't any more.
    virtual void stopped() {}
    // Whether it will send by itself later: a contact under way, Call CQ, Auto, the beacon.
    virtual bool armed() const { return false; }

    // Auto, for `state`. The part that has it knows.
    virtual std::optional<bool> automatic() const { return {}; }

    // Whether somebody else is on this mark, and a free place, going by what was read. One part knows.
    virtual std::optional<bool> busy(float /*mark_hz*/) const { return {}; }
    virtual std::optional<float> quiet_spot() const { return {}; }
};

std::unique_ptr<Part> turns_part(Digital&);     // turns/: FT8, FT4, FT2, JS8 and WSPR, and the beacon
std::unique_ptr<Part> contacts_part(Digital&);  // contacts/: who is there, and the order of a contact
std::unique_ptr<Part> text_part(Digital&);      // text/: RTTY, PSK31, PSK63 and Olivia
std::unique_ptr<Part> pictures_part(Digital&);  // pictures/: SSTV, HFDL, and what others listen for
}  // namespace ox::digital
