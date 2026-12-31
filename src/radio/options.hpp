#pragma once
// The settings, and what a borrower laid over them.
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <string>

namespace ox::radio {
using json = nlohmann::json;

struct Options {
    json values = json::object();  // the person's own
    json over = json::object();    // a borrower's, for as long as it borrows

    // A value that is missing or of another kind counts as not there.
    template <class T>
    T get(const std::string& name, T otherwise) const {
        for (const json* from : {&over, &values}) {
            const auto it = from->find(name);
            if (it == from->end()) continue;
            const bool right_kind = std::is_same_v<T, bool>   ? it->is_boolean()
                                    : std::is_arithmetic_v<T> ? it->is_number()
                                                              : it->is_string();
            if (right_kind) return it->template get<T>();
        }
        return otherwise;
    }
};
}  // namespace ox::radio
