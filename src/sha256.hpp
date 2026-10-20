#pragma once

#include <string>
#include <string_view>

namespace narrate {

// Lower-case hex SHA-256 digest of `data`.
std::string sha256Hex(std::string_view data);

}  // namespace narrate
