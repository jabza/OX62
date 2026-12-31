#pragma once
// One line per message on standard error, with systemd's priority mark in front, so the journal sorts them.
#include <string>

namespace ox {
void log_error(const std::string& text);
void log_warning(const std::string& text);
void log_info(const std::string& text);
}  // namespace ox
