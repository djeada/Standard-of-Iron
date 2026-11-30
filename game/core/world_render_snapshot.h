#pragma once

#include <cstdint>
#include <vector>

namespace Engine::Core {

class Entity;
class World;

constexpr std::uint64_t k_render_signature_unstable = 0ULL;

void mark_unstable_render_entities(const World& world,
                                   std::vector<std::uint8_t>& unstable);

void compute_render_signatures(const World& world,
                               std::vector<std::uint64_t>& signatures);

} // namespace Engine::Core
