#include <QVector3D>
#include <QVector4D>

#include <cstdint>
#include <vector>

#include "game/map/scatter/ground_utils.h"
#include "game/map/terrain_service.h"
#include "render/frame/decoration_gpu.h"
#include "render/ground/scatter/scatter_generators.h"
#include "render/ground/scatter_runtime.h"

namespace Render::Ground::Scatter {

auto generate_graveyard_props(const ScatterRequest& request,
                              Game::Map::WorldProp::Type type)
    -> std::vector<Render::GL::PropInstanceGpu> {
  std::vector<Render::GL::PropInstanceGpu> instances;
  const auto& terrain_service = request.terrain;

  for (const auto& prop : request.world_props) {
    if (prop.type != type) {
      continue;
    }
    const QVector3D resolved = terrain_service.world_prop_footprint_world_position(
        prop, Game::Map::world_prop_ground_bounding_radius(prop.type, prop.scale));

    std::uint32_t state = hash_coords(static_cast<int>(prop.x * 4.0F),
                                      static_cast<int>(prop.z * 4.0F),
                                      request.biome.seed ^ 0x5E9A1C77U);
    // Damp, lichened tufa: darker than a forum statue, never quite grey.
    QVector3D const tufa(0.50F, 0.49F, 0.44F);
    QVector3D const slate(0.36F, 0.39F, 0.42F);
    float const mix = rand_01(state);
    QVector3D color = tufa * (1.0F - mix) + slate * mix;
    color *= remap(rand_01(state), 0.90F, 1.10F);

    Render::GL::PropInstanceGpu inst;
    inst.pos_scale =
        QVector4D(resolved.x(),
                  resolved.y(),
                  resolved.z(),
                  prop.scale * Game::Map::world_prop_render_scale(prop.type));
    inst.color_rot = QVector4D(color.x(), color.y(), color.z(), prop.rotation);
    instances.push_back(inst);
  }
  return instances;
}

} // namespace Render::Ground::Scatter
