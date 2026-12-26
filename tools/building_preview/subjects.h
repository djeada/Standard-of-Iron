#pragma once

#include <algorithm>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "game/visuals/building_asset_key.h"
#include "render/entity/building_archetype_catalog.h"

namespace BuildingPreview {

struct Subject {
  std::string name;
  std::string nation;
  std::string type;
  std::string renderer_key;
  const Render::GL::BuildingArchetypeCatalogEntry* source{};

  [[nodiscard]] auto kind() const -> std::string_view {
    return std::string_view(renderer_key).substr(renderer_key.rfind('/') + 1);
  }
};

// The bake catalog owns variant names, including attachments that have no
// independent entity renderer. Use the parent kind only for scale and palette.
inline auto catalog_subjects(std::string_view filter) -> std::vector<Subject> {
  std::vector<Subject> subjects;
  for (const auto& entry : Render::GL::building_archetype_catalog()) {
    if (entry.name.find(filter) == std::string::npos) {
      continue;
    }
    const auto key = entry.kinds.empty() ? std::string{} : entry.kinds.front();
    const auto nation = entry.name.substr(0, entry.name.find('_'));
    subjects.push_back({entry.name, nation, {}, key, &entry});
  }
  return subjects;
}

// Each renderer can use several baked parts. Show it once, under a short name,
// keeping matching views together for comparison across nations.
inline auto scene_subjects(std::string_view filter) -> std::vector<Subject> {
  std::vector<Subject> subjects;
  std::set<std::string> seen;
  const auto add = [&](const std::string& nation,
                       const std::string& type,
                       const std::string& key) {
    const auto name = nation + "_" + type;
    if (name.find(filter) != std::string::npos) {
      subjects.push_back({name, nation, type, key});
    }
  };
  for (const auto& entry : Render::GL::building_archetype_catalog()) {
    for (const auto& key : entry.kinds) {
      if (!seen.insert(key).second) {
        continue;
      }
      const auto slash = key.rfind('/');
      auto slug = std::string_view(key).substr(0, slash);
      slug.remove_prefix(slug.rfind('/') + 1);
      std::string_view kind = std::string_view(key).substr(slash + 1);
      if (kind == "wall_segment_straight") {
        continue; // Same renderer as wall_segment.
      }
      if (kind == "wall_segment") {
        kind = "wall";
      } else if (kind == "wall_gate" || kind == "wall_ladder" ||
                 kind.starts_with("marketplace_") || kind.starts_with("home_")) {
        kind.remove_prefix(kind.find('_') + 1);
      }
      constexpr std::string_view masonry = "_masonry";
      const bool stone = slug.ends_with(masonry);
      if (stone) {
        slug.remove_suffix(masonry.size());
      }
      add(std::string(slug), (stone ? "masonry_" : "") + std::string(kind), key);
    }
  }
  // These two markers are entirely procedural and have no baked parts.
  add("iron_sepulcher", "barracks", "troops/iron_sepulcher/barracks");
  add("cursed_gold_vein",
      "flag",
      std::string(Game::Visuals::k_cursed_gold_vein_flag_asset_key));
  std::stable_sort(subjects.begin(), subjects.end(), [](const auto& a, const auto& b) {
    return a.type < b.type;
  });
  return subjects;
}

} // namespace BuildingPreview
