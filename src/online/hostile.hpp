#pragma once
// For everything that comes from a site. Anyone can write a report, and a site can be broken or taken over,
// so nothing in an answer is believed: every field may be missing, of another type, endless or a lie.
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace ox::online {
using json = nlohmann::json;

// Nothing when it isn't JSON, or is nested deeper than any answer we know.
std::optional<json> read_json(std::string_view body);

// These take a field as it is, or as if it wasn't there.
std::string text_of(const json& from, const char* field, size_t most);  // cleaned, see below
std::optional<double> number_of(const json& from, const char* field);   // never infinite or "not a number"
bool is_true(const json& from, const char* field);
const json& list_of(const json& from, const char* field);  // empty when it isn't a list

// Only letters that our screens can draw (European ones, Greek and Cyrillic), one space where there were
// several, and at most so many.
std::string clean(std::string_view text, size_t most);

// Letters, digits and "/", with at least one of the first two.
bool is_callsign(const std::string& call);

// "2026-12-31T08:49:00Z", also without the Z or with fractions. Nothing for a day that doesn't exist.
std::optional<double> utc_of(const std::string& text);
}  // namespace ox::online
