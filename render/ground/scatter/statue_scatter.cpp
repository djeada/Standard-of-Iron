#include <QVector3D>
#include <QVector4D>

#include <cstdint>
#include <vector>

#include "game/map/scatter/ground_utils.h"
#include "game/map/terrain_service.h"
#include "render/frame/decoration_gpu.h"
#include "render/ground/scatter/scatter_generators.h"
#include "render/ground/scatter/statue_casting.h"
#include "render/ground/scatter_runtime.h"

namespace Render::Ground::Scatter {

auto generate_statues(const ScatterRequest& request) -> std::vector<StatueInstance> {
  std::vector<StatueInstance> statues;
  for (auto const& cast :
       cast_statues(request.world_props, request.terrain, request.biome)) {
    auto const& prop = *cast.prop;
    QVector3D const resolved = request.terrain.world_prop_footprint_world_position(
        prop, Game::Map::world_prop_ground_bounding_radius(prop.type, prop.scale));

    std::uint32_t state = cast.seed;
    QVector3D const pentelic_marble(0.955F, 0.940F, 0.900F);
    QVector3D const travertine(0.905F, 0.845F, 0.735F);
    QVector3D const grey_limestone(0.790F, 0.795F, 0.780F);

    float const quarry = rand_01(state);
    QVector3D color =
        quarry < 0.30F
            ? pentelic_marble
            : (quarry < 0.74F ? pentelic_marble * 0.45F + travertine * 0.55F
                              : pentelic_marble * 0.35F + grey_limestone * 0.65F);
    float const weathering = remap(rand_01(state), 0.0F, 0.14F);
    color *= 1.0F - weathering;
    color *= remap(rand_01(state), 0.96F, 1.04F);

    float const scale = prop.scale * Game::Map::world_prop_render_scale(prop.type);
    statues.push_back({cast.figure,
                       {.pos_scale = QVector4D(resolved, scale),
                        .color_rot = QVector4D(color, cast.rotation)}});
  }
  return statues;
}

} // namespace Render::Ground::Scatter
