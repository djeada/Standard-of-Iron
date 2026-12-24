#include "render/entity/nations/carthage/elephant_renderer.h"

#include "game/core/entity.h"
#include "render/creature/elephant/elephant_anatomy_bake.h"
#include "render/creature/elephant/elephant_renderer_base.h"
#include "render/creature/elephant/prepare.h"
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

auto war_elephant() -> const CarthageElephantRenderer& {
  static CarthageElephantRenderer const elephant;
  return elephant;
}

auto profile_of(Engine::Core::Entity& elephant) -> ElephantProfile& {
  return Render::Creature::get_or_bake_elephant_anatomy(
             &elephant,
             elephant_anatomy_seed(elephant),
             Nation::k_carthage_materials.cloth,
             Nation::k_carthage_materials.metal)
      .profile;
}

auto inputs_of(const DrawContext& ctx) -> AnimationInputs {
  return Render::Creature::Pipeline::resolve_elephant_animation_state(ctx).inputs;
}

} // namespace

auto elephant_anatomy_seed(const Engine::Core::Entity& entity) -> std::uint32_t {
  return Render::Creature::stable_entity_seed(entity.get_id());
}

auto howdah_floor(const DrawContext& ctx) -> QMatrix4x4 {
  Render::Elephant::ElephantPreparation unused;
  QMatrix4x4 howdah;
  Render::Elephant::prepare_elephant_render(war_elephant(),
                                            ctx,
                                            inputs_of(ctx),
                                            profile_of(*ctx.entity),
                                            nullptr,
                                            nullptr,
                                            Render::Creature::CreatureLOD::Full,
                                            unused,
                                            &howdah);
  return Render::Elephant::howdah_floor(howdah);
}

void register_elephant_renderer(EntityRendererRegistry& registry) {
  registry.register_renderer(
      "troops/carthage/elephant", [](const DrawContext& ctx, ISubmitter& out) {
        if (ctx.entity != nullptr) {
          war_elephant().render(
              ctx, inputs_of(ctx), profile_of(*ctx.entity), nullptr, nullptr, out);
        }
      });
}

} // namespace Render::GL::Carthage
