#pragma once

#include <string_view>

namespace Game::Units {

// What men call him, for the moment he stands in front of you: "The Shield of
// Rome". Source text in the "Commanders" context, empty for a man without one.
[[nodiscard]] auto commander_epithet(std::string_view commander_id) -> const char*;

} // namespace Game::Units
