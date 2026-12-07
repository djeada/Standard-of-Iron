#pragma once

#include <cstdint>
#include <string_view>

#include "render/creature/render_request.h"

namespace Render::Creature {

enum class RuntimeBakeOperation : std::uint8_t {
  RiggedMeshBake,
  SnapshotMeshBake,
  SkinUboUpload,
  CreatureSubmitMiss,
  StaticArchetypeBuild
};

void set_runtime_bake_forbidden(bool forbidden) noexcept;
[[nodiscard]] auto runtime_bake_forbidden() noexcept -> bool;

class RuntimeBakeAllowScope {
public:
  RuntimeBakeAllowScope() noexcept;
  ~RuntimeBakeAllowScope();
  RuntimeBakeAllowScope(const RuntimeBakeAllowScope&) = delete;
  auto operator=(const RuntimeBakeAllowScope&) -> RuntimeBakeAllowScope& = delete;
};

// For a body that only exists once play asks for it, such as a commander
// holding a weapon taken from the field. Baking every combination while the
// level loads costs far more than the one that turns up.
void allow_bake_on_first_use(ArchetypeId archetype);

[[nodiscard]] auto bakes_on_first_use(ArchetypeId archetype) noexcept -> bool;

void report_runtime_bake_violation(RuntimeBakeOperation operation,
                                   std::string_view detail);

[[nodiscard]] auto note_runtime_bake_violation(RuntimeBakeOperation operation,
                                               std::uint64_t identity) -> bool;

void log_runtime_bake_violation(RuntimeBakeOperation operation,
                                std::string_view detail);

void report_missing_preloaded_asset(std::string_view detail);

[[nodiscard]] auto
runtime_bake_operation_name(RuntimeBakeOperation operation) -> std::string_view;

} // namespace Render::Creature
