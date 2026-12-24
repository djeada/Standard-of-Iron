#pragma once

#include "render/cache/mesh_pack.h"

namespace Game::Session {
class SessionContext;
}

// Puts together every body and every set of equipment that the troops of any nation
// have, together with the coarser versions they are drawn in when they are small on the
// screen, and a single model of both for when they are smaller still. Needs the
// animations and bodies that were baked before.
auto write_creature_meshes(Game::Session::SessionContext& session,
                           const Render::MeshPack::Target& bodies,
                           const Render::MeshPack::Target& equipment,
                           const Render::MeshPack::Target& far_figures) -> bool;
