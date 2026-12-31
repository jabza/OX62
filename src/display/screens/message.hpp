#pragma once
// The five messages of MSG: the page behind each of them, and sending one.
#include <optional>
#include <string>

#include "../services.hpp"
#include "../their_call.hpp"

namespace ox {
class Display;

// Name, repeat and text, and recording your voice. n is 1 to 5. morse says which of its two sides; without it
// it's the one for the radio's mode.
void open_message(Display& display, int n, std::optional<bool> morse = {});
// All five, spoken and in Morse, to choose one: what holding MSG opens.
void open_messages(Display& display);

// For the button of a message: sends it, or stops it when it's being sent. message is its row of Sound's
// `messages`. A Morse text with {TO} goes to the one the button showed, and asks for the callsign first if
// it isn't certain.
void send_message(Display& display, const Press& press, const json& message, const Whom& shown);

// Whom you're talking to, for MSG and Chat, as it is now.
Whom their_call(const Display& display);
void called_anyone(const Display& display);  // your CQ went out from somewhere else
bool names_them(const json& message);
// A Morse text as it goes out: "DL0CALL DE N0CALL K". What nobody knows yet keeps its short word: TO, MY.
std::string spelled(const Display& display, std::string text);
}  // namespace ox
