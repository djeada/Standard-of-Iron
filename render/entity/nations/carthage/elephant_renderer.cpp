#include "render/entity/nations/carthage/elephant_renderer.h"

#include "game/core/entity.h"
#include "render/creature/elephant/elephant_anatomy_bake.h"
#include "render/creature/elephant/elephant_renderer_base.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "render/creature/pipeline/creature_prepared_state.h"
#include "render/entity/registry.h"
#include "render/frame/draw_context.h"
#include "render/frame/nation_materials.h"
#include "render/math/creature_math_utils.h"

namespace Render::GL::Carthage {
namespace {

class CarthageElephantRenderer : public ElephantRendererBase {
public:
  CarthageElephantRenderer()
      : ElephantRendererBase(make_visual_spec()) {}

private:
  static auto make_visual_spec() -> Render::Creature::Pipeline::UnitVisualSpec {
    Render::Creature::Pipeline::UnitVisualSpec spec;
    spec.kind = Render::Creature::Pipeline::CreatureKind::Elephant;
    spec.debug_name = "troops/carthage/elephant";
    return spec;
  }
};

} // namespace

auto elephant_anatomy_seed(const Engine::Core::Entity& entity) -> std::uint32_t {
  return Render::Creature::stable_entity_seed(entity.get_id());
}

void register_elephant_renderer(EntityRendererRegistry& registry) {
  registry.register_renderer(
      "troops/carthage/elephant", [](const DrawContext& p, ISubmitter& out) {
        static CarthageElephantRenderer const static_renderer;

        if (p.entity == nullptr) {
          return;
        }

        auto const seed = elephant_anatomy_seed(*p.entity);

        auto const& fabric_base = Nation::k_carthage_materials.cloth;
        auto const& metal_base = Nation::k_carthage_materials.metal;

        ElephantProfile& profile = Render::Creature::get_or_bake_elephant_anatomy(
                                       p.entity, seed, fabric_base, metal_base)
                                       .profile;

        AnimationInputs const anim =
            Render::Creature::Pipeline::resolve_elephant_animation_state(p).inputs;

        static_renderer.render(p, anim, profile, nullptr, nullptr, out);
      });
}

} // namespace Render::GL::Carthage
