#pragma once

#include <span>
#include <vector>

#include "render/frame/local_lighting.h"
#include "render/frame/mist_volume.h"

namespace Render::GL {

class CameraVisibility;

// Every pixel of the picture works out each bank of mist and each small light it is
// told about. So it should only be told about those that can reach something in view.

[[nodiscard]] auto
mist_in_view(const std::vector<MistVolume>& banks,
             const CameraVisibility& camera) -> std::vector<MistVolume>;

void put_out_unseen(std::span<LocalLight> lights, const CameraVisibility& camera);

} // namespace Render::GL
