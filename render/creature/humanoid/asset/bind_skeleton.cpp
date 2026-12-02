#include "render/creature/humanoid/asset/bind_skeleton.h"

#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/skeleton.h"

namespace Render::Humanoid {

namespace {
namespace Creature = Render::Creature;
}

auto bind_socket_transform(HumanoidSocket socket) noexcept -> QMatrix4x4 {
  return Creature::socket_transform(humanoid_topology(),
                                    humanoid_bind_palette(),
                                    static_cast<Creature::SocketIndex>(socket));
}

} // namespace Render::Humanoid
