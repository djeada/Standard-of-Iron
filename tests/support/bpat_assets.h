#pragma once

#include <cstdint>
#include <gtest/gtest.h>
#include <string>

#include "animation/bpat/bpat_format.h"
#include "animation/bpat/bpat_registry.h"
#include "tests/render/test_asset_paths.h"

namespace TestAssets {

inline auto find_species_dir(
    std::uint32_t marker = Render::Creature::Bpat::k_species_humanoid) -> std::string {
  auto const file = Render::Creature::Bpat::BpatRegistry::asset_name(marker);
  return file.empty() ? std::string{} : find_creature_assets_dir(file);
}

inline auto load_species(Render::Creature::Bpat::BpatRegistry& registry,
                         const std::string& root,
                         std::uint32_t id) -> ::testing::AssertionResult {
  auto const file = Render::Creature::Bpat::BpatRegistry::asset_name(id);
  if (file.empty()) {
    return ::testing::AssertionFailure() << "unknown species ID " << id;
  }
  auto const path = root + "/" + std::string(file);
  if (!registry.load_species(id, path)) {
    return ::testing::AssertionFailure() << path << ": " << registry.last_error();
  }
  return ::testing::AssertionSuccess();
}

} // namespace TestAssets
