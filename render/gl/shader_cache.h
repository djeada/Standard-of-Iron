#pragma once

#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <QStringList>

#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

#include "render/gl/shader.h"
#include "utils/resource_utils.h"

namespace Render::GL {

class ShaderCache {
public:
  auto load(const QString& name,
            const QString& vert_path,
            const QString& frag_path,
            const QString& variant_defines = QString()) -> Shader* {
    auto it = m_named.find(name);
    if (it != m_named.end()) {
      return it->second.get();
    }
    const QString resolved_vert = Utils::Resources::resolve_resource_path(vert_path);
    const QString resolved_frag = Utils::Resources::resolve_resource_path(frag_path);
    auto sh = std::make_unique<Shader>();
    sh->set_debug_name(name);
    if (!sh->load_from_files(resolved_vert, resolved_frag, variant_defines)) {
      qWarning() << "ShaderCache: Failed to load shader" << name;
      return nullptr;
    }
    Shader* raw = sh.get();
    m_named.emplace(name, std::move(sh));
    return raw;
  }

  // Its programs that nothing was drawn with yet.
  [[nodiscard]] auto cold() const -> std::vector<Shader*> {
    std::vector<Shader*> programs;
    for (const auto* const group : {&m_named, &m_by_path}) {
      for (const auto& [name, shader] : *group) {
        if (shader->is_cold()) {
          programs.push_back(shader.get());
        }
      }
    }
    return programs;
  }

  auto get(const QString& name) const -> Shader* {
    auto it = m_named.find(name);
    return (it != m_named.end()) ? it->second.get() : nullptr;
  }

  auto get_or_load(const QString& vert_path, const QString& frag_path) -> Shader* {
    const QString resolved_vert = Utils::Resources::resolve_resource_path(vert_path);
    const QString resolved_frag = Utils::Resources::resolve_resource_path(frag_path);
    auto key = resolved_vert + "|" + resolved_frag;
    auto it = m_by_path.find(key);
    if (it != m_by_path.end()) {
      return it->second.get();
    }
    auto sh = std::make_unique<Shader>();
    sh->set_debug_name(resolved_vert + QStringLiteral("|") + resolved_frag);
    if (!sh->load_from_files(resolved_vert, resolved_frag)) {
      qWarning() << "ShaderCache: Failed to load shader from paths:" << resolved_vert
                 << "," << resolved_frag;
      return nullptr;
    }
    Shader* raw = sh.get();
    m_by_path.emplace(std::move(key), std::move(sh));
    return raw;
  }

  void initialize_defaults() {
    static const QString shader_base = QStringLiteral(":/assets/shaders/");
    auto resolve = [](const QString& path) {
      return Utils::Resources::resolve_resource_path(path);
    };

    const QString basic_vert = resolve(shader_base + QStringLiteral("basic.vert"));
    const QString basic_frag = resolve(shader_base + QStringLiteral("basic.frag"));
    const QString grid_frag = resolve(shader_base + QStringLiteral("grid.frag"));
    load(QStringLiteral("basic"), basic_vert, basic_frag);
    load(QStringLiteral("grid"), basic_vert, grid_frag);

    const QString basic_inst_vert =
        resolve(shader_base + QStringLiteral("basic_instanced.vert"));
    // A prop must keep its material when its neighbours enter view and
    // batching starts. Only merged buildings use basic_instanced.frag.
    load(QStringLiteral("basic_instanced"),
         basic_inst_vert,
         basic_frag,
         QStringLiteral("#define SOI_PER_INSTANCE 1\n"));

    const QString cyl_vert =
        resolve(shader_base + QStringLiteral("cylinder_instanced.vert"));
    const QString cyl_frag =
        resolve(shader_base + QStringLiteral("cylinder_instanced.frag"));
    load(QStringLiteral("cylinder_instanced"), cyl_vert, cyl_frag);

    const QString prim_vert =
        resolve(shader_base + QStringLiteral("primitive_instanced.vert"));
    const QString prim_frag =
        resolve(shader_base + QStringLiteral("primitive_instanced.frag"));
    load(QStringLiteral("primitive_instanced"), prim_vert, prim_frag);

    const QString fog_vert =
        resolve(shader_base + QStringLiteral("fog_instanced.vert"));
    const QString fog_frag =
        resolve(shader_base + QStringLiteral("fog_instanced.frag"));
    load(QStringLiteral("fog_instanced"), fog_vert, fog_frag);
    const QString grass_vert =
        resolve(shader_base + QStringLiteral("grass_instanced.vert"));
    const QString grass_frag =
        resolve(shader_base + QStringLiteral("grass_instanced.frag"));
    load(QStringLiteral("grass_instanced"), grass_vert, grass_frag);

    const QString stone_vert =
        resolve(shader_base + QStringLiteral("stone_instanced.vert"));
    const QString stone_frag =
        resolve(shader_base + QStringLiteral("stone_instanced.frag"));
    load(QStringLiteral("stone_instanced"), stone_vert, stone_frag);

    const QString plant_vert =
        resolve(shader_base + QStringLiteral("plant_instanced.vert"));
    const QString plant_frag =
        resolve(shader_base + QStringLiteral("plant_instanced.frag"));
    load(QStringLiteral("plant_instanced"), plant_vert, plant_frag);

    const QString pine_vert =
        resolve(shader_base + QStringLiteral("pine_instanced.vert"));
    const QString pine_frag =
        resolve(shader_base + QStringLiteral("pine_instanced.frag"));
    load(QStringLiteral("pine_instanced"), pine_vert, pine_frag);
    load(QStringLiteral("cypress_instanced"),
         pine_vert,
         pine_frag,
         QStringLiteral("#define SOI_CYPRESS 1\n"));
    const QString olive_vert =
        resolve(shader_base + QStringLiteral("olive_instanced.vert"));
    const QString olive_frag =
        resolve(shader_base + QStringLiteral("olive_instanced.frag"));
    load(QStringLiteral("olive_instanced"), olive_vert, olive_frag);
    const QString palm_vert =
        resolve(shader_base + QStringLiteral("palm_instanced.vert"));
    const QString palm_frag =
        resolve(shader_base + QStringLiteral("palm_instanced.frag"));
    load(QStringLiteral("palm_instanced"), palm_vert, palm_frag);

    const QString firecamp_vert =
        resolve(shader_base + QStringLiteral("firecamp.vert"));
    const QString firecamp_frag =
        resolve(shader_base + QStringLiteral("firecamp.frag"));
    load(QStringLiteral("firecamp"), firecamp_vert, firecamp_frag);

    const QString terrain_vert =
        resolve(shader_base + QStringLiteral("terrain_chunk.vert"));
    const QString terrain_frag =
        resolve(shader_base + QStringLiteral("terrain_chunk.frag"));
    load(QStringLiteral("terrain_chunk"), terrain_vert, terrain_frag);
    load(QStringLiteral("terrain_chunk_baked"),
         terrain_vert,
         terrain_frag,
         QStringLiteral("#define SOI_TERRAIN_BAKED 1"));
    load(QStringLiteral("terrain_depth"),
         terrain_vert,
         resolve(shader_base + QStringLiteral("directional_shadow_depth.frag")));

    const QString river_vert = resolve(shader_base + QStringLiteral("river.vert"));
    const QString river_frag = resolve(shader_base + QStringLiteral("river.frag"));
    load(QStringLiteral("river"), river_vert, river_frag);

    const QString riverbank_vert =
        resolve(shader_base + QStringLiteral("riverbank.vert"));
    const QString riverbank_frag =
        resolve(shader_base + QStringLiteral("riverbank.frag"));
    load(QStringLiteral("riverbank"), riverbank_vert, riverbank_frag);

    const QString road_vert = resolve(shader_base + QStringLiteral("road.vert"));
    const QString road_frag = resolve(shader_base + QStringLiteral("road.frag"));
    load(QStringLiteral("road"), road_vert, road_frag);
    load(QStringLiteral("road_solid"),
         road_vert,
         resolve(shader_base + QStringLiteral("road_solid.frag")));

    const QString bridge_vert = resolve(shader_base + QStringLiteral("bridge.vert"));
    const QString bridge_frag = resolve(shader_base + QStringLiteral("bridge.frag"));
    load(QStringLiteral("bridge"), bridge_vert, bridge_frag);

    const QString troop_shadow_vert =
        resolve(shader_base + QStringLiteral("troop_shadow.vert"));
    const QString troop_shadow_frag =
        resolve(shader_base + QStringLiteral("troop_shadow.frag"));
    load(QStringLiteral("troop_shadow"), troop_shadow_vert, troop_shadow_frag);
    load(QStringLiteral("troop_shadow_instanced"),
         resolve(shader_base + QStringLiteral("troop_shadow_instanced.vert")),
         resolve(shader_base + QStringLiteral("troop_shadow_instanced.frag")));

    const QString banner_vert = resolve(shader_base + QStringLiteral("banner.vert"));
    const QString banner_frag = resolve(shader_base + QStringLiteral("banner.frag"));
    load(QStringLiteral("banner"), banner_vert, banner_frag);

    const QString healing_beam_vert =
        resolve(shader_base + QStringLiteral("healing_beam.vert"));
    const QString healing_beam_frag =
        resolve(shader_base + QStringLiteral("healing_beam.frag"));
    load(QStringLiteral("healing_beam"), healing_beam_vert, healing_beam_frag);

    const QString healing_aura_vert =
        resolve(shader_base + QStringLiteral("healing_aura.vert"));
    const QString healing_aura_frag =
        resolve(shader_base + QStringLiteral("healing_aura.frag"));
    load(QStringLiteral("healing_aura"), healing_aura_vert, healing_aura_frag);

    load(QStringLiteral("dark_portal"),
         resolve(shader_base + QStringLiteral("dark_portal.vert")),
         resolve(shader_base + QStringLiteral("dark_portal.frag")));

    load(QStringLiteral("combat_dust"),
         resolve(shader_base + QStringLiteral("combat_dust.vert")),
         resolve(shader_base + QStringLiteral("combat_dust.frag")));

    load(QStringLiteral("ground_marker"),
         resolve(shader_base + QStringLiteral("ground_marker.vert")),
         resolve(shader_base + QStringLiteral("ground_marker.frag")));

    const QString post_vert =
        resolve(shader_base + QStringLiteral("post_fullscreen.vert"));
    load(QStringLiteral("post_bright"),
         post_vert,
         resolve(shader_base + QStringLiteral("post_bright.frag")));
    load(QStringLiteral("post_bloom_down"),
         post_vert,
         resolve(shader_base + QStringLiteral("post_bloom_down.frag")));
    load(QStringLiteral("post_bloom_up"),
         post_vert,
         resolve(shader_base + QStringLiteral("post_bloom_up.frag")));
    load(QStringLiteral("post_distance"),
         post_vert,
         resolve(shader_base + QStringLiteral("post_distance.frag")));
    load(QStringLiteral("post_occlusion"),
         post_vert,
         resolve(shader_base + QStringLiteral("post_occlusion.frag")));
    load(QStringLiteral("post_occlusion_soften"),
         post_vert,
         resolve(shader_base + QStringLiteral("post_occlusion_soften.frag")));
    load(QStringLiteral("post_composite"),
         post_vert,
         resolve(shader_base + QStringLiteral("post_composite.frag")));
    load(QStringLiteral("post_fxaa"),
         post_vert,
         resolve(shader_base + QStringLiteral("post_fxaa.frag")));
    load(QStringLiteral("post_godrays"),
         post_vert,
         resolve(shader_base + QStringLiteral("post_godrays.frag")));
    load(QStringLiteral("sky"),
         resolve(shader_base + QStringLiteral("sky.vert")),
         resolve(shader_base + QStringLiteral("sky.frag")));

    load(QStringLiteral("sky_box"),
         resolve(shader_base + QStringLiteral("sky_box.vert")),
         resolve(shader_base + QStringLiteral("sky_box.frag")));
    load(QStringLiteral("sky_box_clouds"),
         resolve(shader_base + QStringLiteral("sky_box.vert")),
         resolve(shader_base + QStringLiteral("sky_box_clouds.frag")));

    load(QStringLiteral("mode_indicator"),
         resolve(shader_base + QStringLiteral("mode_indicator.vert")),
         resolve(shader_base + QStringLiteral("mode_indicator.frag")));
    load(QStringLiteral("mode_indicator_instanced"),
         resolve(shader_base + QStringLiteral("mode_indicator_instanced.vert")),
         resolve(shader_base + QStringLiteral("mode_indicator_instanced.frag")));

    load(QStringLiteral("tent_instanced"),
         resolve(shader_base + QStringLiteral("tent_instanced.vert")),
         resolve(shader_base + QStringLiteral("tent_instanced.frag")));
    load(QStringLiteral("supply_cart_instanced"),
         resolve(shader_base + QStringLiteral("supply_cart_instanced.vert")),
         resolve(shader_base + QStringLiteral("supply_cart_instanced.frag")));
    load(QStringLiteral("weapon_rack_instanced"),
         resolve(shader_base + QStringLiteral("weapon_rack_instanced.vert")),
         resolve(shader_base + QStringLiteral("weapon_rack_instanced.frag")));
    load(QStringLiteral("ruins_instanced"),
         resolve(shader_base + QStringLiteral("ruins_instanced.vert")),
         resolve(shader_base + QStringLiteral("ruins_instanced.frag")));
    load(QStringLiteral("dead_tree_instanced"),
         resolve(shader_base + QStringLiteral("dead_tree_instanced.vert")),
         resolve(shader_base + QStringLiteral("dead_tree_instanced.frag")));
    load(QStringLiteral("iron_ore_instanced"),
         resolve(shader_base + QStringLiteral("iron_ore_instanced.vert")),
         resolve(shader_base + QStringLiteral("iron_ore_instanced.frag")));
    load(QStringLiteral("magic_shrine_instanced"),
         resolve(shader_base + QStringLiteral("magic_shrine_instanced.vert")),
         resolve(shader_base + QStringLiteral("magic_shrine_instanced.frag")));
    load(QStringLiteral("cursed_gold_vein_instanced"),
         resolve(shader_base + QStringLiteral("cursed_gold_vein_instanced.vert")),
         resolve(shader_base + QStringLiteral("cursed_gold_vein_instanced.frag")));
    load(QStringLiteral("statue_instanced"),
         resolve(shader_base + QStringLiteral("statue_instanced.vert")),
         resolve(shader_base + QStringLiteral("statue_instanced.frag")));
  }

  void clear() {
    m_named.clear();
    m_by_path.clear();
    m_cache.clear();
  }

private:
  std::unordered_map<QString, std::unique_ptr<Shader>> m_by_path;

  std::unordered_map<QString, std::unique_ptr<Shader>> m_named;

  std::unordered_map<QString, std::unique_ptr<Shader>> m_cache;
};

} // namespace Render::GL
