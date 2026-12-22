#pragma once

#include <cstdint>

namespace Render::GL {
struct DrawContext;
class ISubmitter;

enum class BirdHabitat {
  Market,
  Quay
};

void submit_settlement_birds(const DrawContext& ctx,
                             ISubmitter& out,
                             BirdHabitat habitat,
                             std::uint32_t seed);
} // namespace Render::GL
