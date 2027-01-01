// The door to this part. A test has one of its own, to get at the readers.
#include <memory>

#include "pictures.hpp"

namespace ox::digital {
std::unique_ptr<Part> pictures_part(Digital& digital) {
    return std::make_unique<Pictures>(digital);
}
}  // namespace ox::digital
