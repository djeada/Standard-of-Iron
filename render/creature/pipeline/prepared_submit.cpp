#include "render/creature/pipeline/prepared_submit.h"

#include <string_view>
#include <utility>

#include "render/creature/pipeline/shadow_batch.h"
#include "render/frame/submitter.h"

namespace Render::Creature::Pipeline {

auto submit_preparation(CreaturePreparationResult& prep,
                        Render::GL::ISubmitter& out) noexcept -> SubmitStats {
  const CreaturePipeline pipeline;
  auto const requests = prep.bodies.requests();
  const SubmitStats stats = prep.placed.each.size() == requests.size()
                                ? pipeline.submit_placed(requests, prep.placed, out)
                                : pipeline.submit_requests(requests, out);

  flush_shadow_batch(prep.shadow_batch, out);

  return stats;
}

void PreparedCreatureSubmitBatch::clear() noexcept {
  rows_.clear();
}

void PreparedCreatureSubmitBatch::reserve(std::size_t count) {
  rows_.reserve(count);
}

void PreparedCreatureSubmitBatch::add(PreparedCreatureRenderRow row) {
  rows_.push_back(std::move(row));
}

auto PreparedCreatureSubmitBatch::empty() const noexcept -> bool {
  return rows_.empty();
}

auto PreparedCreatureSubmitBatch::size() const noexcept -> std::size_t {
  return rows_.size();
}

auto PreparedCreatureSubmitBatch::rows() const noexcept
    -> std::span<const PreparedCreatureRenderRow> {
  return {rows_.data(), rows_.size()};
}

} // namespace Render::Creature::Pipeline
