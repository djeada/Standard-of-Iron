#include "render/backend/creature_frame.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>
#include <variant>

#include "render/frame/draw_cmd_traits.h"
#include "render/frame/draw_commands.h"
#include "render/frame/draw_queue.h"
#include "render/geom/rigged_mesh.h"

namespace Render::GL {

namespace {

constexpr float k_throws_no_shadow = std::numeric_limits<float>::infinity();

// Which buffer a pose lies in.
constexpr float k_pose_in_frame = 0.0F;
constexpr float k_pose_baked = 1.0F;

constexpr std::size_t k_poses_per_texel = sizeof(CreatureTexel) / sizeof(PoseTexel);
// Role colors take texels like those of a pose, each as a share of this. It stands in
// creature_data.glsl as well.
constexpr float k_brightest_color = 4.0F;

// The place of a batch where there is none, and the error allowed for a creature that
// is not drawn.
constexpr auto k_no_batch = std::numeric_limits<std::uint32_t>::max();
constexpr float k_left_out = -1.0F;

auto can_be_drawn(const RiggedCreatureCmd& cmd) -> bool {
  return cmd.mesh != nullptr && cmd.mesh->index_count() != 0U && cmd.bone_count != 0U &&
         (cmd.palette_frames_resident || cmd.bone_palette != nullptr);
}

// How far a model of it extends from where it stands.
auto reach_of(const RiggedCreatureCmd& cmd) -> float {
  return std::max(cmd.mesh->reach(), cmd.worn != nullptr ? cmd.worn->reach() : 0.0F);
}

// The longest its axes get, for one that is wider than it is tall.
auto scale_of(const QMatrix4x4& world) -> float {
  return std::sqrt(std::max({world.column(0).toVector3D().lengthSquared(),
                             world.column(1).toVector3D().lengthSquared(),
                             world.column(2).toVector3D().lengthSquared()}));
}

auto throws_shadow(const RiggedCreatureCmd& cmd) -> bool {
  return cmd.bone_palette != nullptr && cmd.alpha >= k_opaque_threshold;
}

// Spreads what lies next to each other in memory over a table of any size.
auto scattered(std::uint64_t value) -> std::size_t {
  constexpr std::uint64_t k_golden_ratio = 0x9E3779B97F4A7C15U;
  return static_cast<std::size_t>((value * k_golden_ratio) >> 32U);
}

auto scattered(const void* what) -> std::size_t {
  return scattered(std::uint64_t{reinterpret_cast<std::uintptr_t>(what)});
}

} // namespace

void CreatureFrame::SharedPlaces::forget_all() {
  ++m_round;
  m_count = 0;
  if (m_round == 0U) {
    m_entries.assign(m_entries.size(), Entry{});
    m_round = 1U;
  }
}

auto CreatureFrame::SharedPlaces::entry_for(const void* what) -> Entry& {
  const std::size_t mask = m_entries.size() - 1U;
  for (std::size_t at = scattered(what);; ++at) {
    Entry& entry = m_entries[at & mask];
    if (entry.round != m_round || entry.what == what) {
      return entry;
    }
  }
}

void CreatureFrame::SharedPlaces::grow() {
  constexpr std::size_t k_smallest = 1024U;
  std::vector<Entry> old(std::max(k_smallest, m_entries.size() * 2U));
  old.swap(m_entries);
  for (const Entry& entry : old) {
    if (entry.round == m_round) {
      entry_for(entry.what) = entry;
    }
  }
}

auto CreatureFrame::SharedPlaces::find_or_add(const void* what,
                                              std::uint32_t offered) -> Place {
  if (m_count * 2U >= m_entries.size()) {
    grow();
  }
  Entry& entry = entry_for(what);
  if (entry.round == m_round) {
    return {.texel = entry.texel, .is_new = false};
  }
  entry = Entry{.what = what, .texel = offered, .round = m_round};
  ++m_count;
  return {.texel = offered, .is_new = true};
}

void CreatureFrame::start_page() {
  m_page_starts.push_back(m_used);
  m_places.forget_all();
}

auto CreatureFrame::page(std::size_t index) const noexcept
    -> std::span<const CreatureTexel> {
  const std::size_t first = m_page_starts[index];
  const std::size_t end =
      index + 1U < m_page_starts.size() ? m_page_starts[index + 1U] : m_used;
  return {m_texels.data() + first, end - first};
}

auto CreatureFrame::take_texels(std::size_t count) -> CreatureTexel* {
  const std::size_t first = m_used;
  m_used += count;
  if (m_used > m_texels.size()) {
    // Never shrunk, so that a new frame need not clear what it is about to write.
    m_texels.resize(std::max(m_used, m_texels.size() * 2U));
  }
  return m_texels.data() + first;
}

auto CreatureFrame::place_pose(const RiggedCreatureCmd& cmd) -> CreatureTexel {
  if (cmd.palette_frames_resident) {
    return {k_pose_baked,
            static_cast<float>(cmd.palette_offset / k_bone_bytes),
            static_cast<float>(cmd.palette_next_offset / k_bone_bytes),
            cmd.palette_lerp};
  }
  // The largest numbers of the pose lie before it.
  const std::size_t rows = cmd.bone_count * k_bone_texels;
  const std::size_t size = 1U + (rows + k_poses_per_texel - 1U) / k_poses_per_texel;
  const auto place = m_places.find_or_add(cmd.bone_palette, next_texel());
  const std::size_t at = m_page_starts.back() + place.texel;
  if (place.is_new) {
    CreatureTexel* const out = take_texels(size);
    auto* const texels = reinterpret_cast<PoseTexel*>(out + 1);
    PoseRange range;
    if (cmd.packed_pose != nullptr) {
      range = cmd.packed_pose->range;
      std::memcpy(texels, cmd.packed_pose->texels.data(), rows * sizeof(PoseTexel));
    } else {
      const std::span bones(cmd.bone_palette, cmd.bone_count);
      range = pose_range(bones);
      pack_pose(bones, range, texels);
    }
    out[0] = {range.axes, range.moves, 0.0F, 0.0F};
  }
  const CreatureTexel& range = m_texels[at];
  return {k_pose_in_frame,
          static_cast<float>((place.texel + 1U) * k_poses_per_texel),
          range[0],
          range[1]};
}

auto CreatureFrame::place_colors(const RoleColorPalette& colors) -> std::uint32_t {
  const auto view = colors.view();
  const auto place = m_places.find_or_add(&colors, next_texel());
  if (place.is_new) {
    const std::size_t size = (view.size() + k_poses_per_texel - 1U) / k_poses_per_texel;
    auto* out = reinterpret_cast<PoseTexel*>(take_texels(size));
    const auto share = [](float value) {
      return static_cast<std::uint16_t>(
          std::clamp(value / k_brightest_color, 0.0F, 1.0F) * 65535.0F + 0.5F);
    };
    for (const QVector3D& color : view) {
      *out++ = {share(color.x()), share(color.y()), share(color.z()), 0U};
    }
  }
  return place.texel * static_cast<std::uint32_t>(k_poses_per_texel);
}

auto CreatureFrame::place_creature(const RiggedCreatureCmd& cmd) -> std::uint32_t {
  if (m_page_starts.empty() || next_texel() + k_most_texels > m_texels_per_page) {
    start_page();
  }
  const std::uint32_t creature = next_texel();
  const std::size_t at = m_used;
  (void)take_texels(k_creature_texels);

  std::uint32_t role_count = 0U;
  std::uint32_t first_color = 0U;
  if (cmd.role_colors != nullptr && cmd.role_color_count != 0U) {
    role_count = std::min<std::uint32_t>(cmd.role_color_count, cmd.role_colors->count);
    first_color = place_colors(*cmd.role_colors);
  }
  const CreatureTexel pose = place_pose(cmd);

  const float* const world = cmd.world.constData();
  CreatureTexel* const out = m_texels.data() + at;
  out[0] = {world[0], world[4], world[8], world[12]};
  out[1] = {world[1], world[5], world[9], world[13]};
  out[2] = {world[2], world[6], world[10], world[14]};
  out[3] = {cmd.color.x(), cmd.color.y(), cmd.color.z(), cmd.alpha};
  out[4] = {cmd.variation_scale.x(),
            cmd.variation_scale.y(),
            cmd.variation_scale.z(),
            static_cast<float>(cmd.material_id)};
  out[5] = {cmd.wear_params.x(),
            cmd.wear_params.y(),
            cmd.wear_params.z(),
            cmd.wear_params.w()};
  out[6] = {static_cast<float>(role_count) + cmd.character_motion.bow_depth(),
            static_cast<float>(first_color),
            cmd.character_motion.packed(),
            cmd.eyelid_closure};
  out[7] = pose;
  return creature;
}

auto CreatureFrame::batches_of(std::size_t picture) const noexcept
    -> std::span<const CreatureBatch> {
  if (picture >= m_picture_ends.size()) {
    return {};
  }
  const std::size_t first = picture == 0U ? 0U : m_picture_ends[picture - 1U];
  return std::span(m_batches).subspan(first, m_picture_ends[picture] - first);
}

// The batch one call can draw this in along with the others there. The poses that some
// of them bring along do not matter, but only one ready-made animation can be bound.
auto CreatureFrame::batch_for(const RiggedMesh& mesh,
                              std::size_t version,
                              const Creature& creature) -> std::uint32_t {
  const RiggedCreatureCmd& cmd = *creature.cmd;
  const DetailLevel& level = mesh.levels()[version];
  const InstanceBlock* const baked =
      cmd.palette_frames_resident ? cmd.palette_block : nullptr;
  const std::size_t mask = m_batch_slots.size() - 1U;
  for (std::size_t at = scattered(&mesh) + version;; ++at) {
    std::uint32_t& slot = m_batch_slots[at & mask];
    if (slot == k_no_batch) {
      slot = static_cast<std::uint32_t>(m_batches.size());
      m_batches.push_back({.mesh = &mesh,
                           .level = level,
                           .bone_count = cmd.bone_count,
                           .page = creature.page});
    }
    CreatureBatch& batch = m_batches[slot];
    if (batch.mesh != &mesh || batch.level.first_index != level.first_index ||
        batch.bone_count != cmd.bone_count || batch.page != creature.page ||
        (baked != nullptr && batch.baked_poses != nullptr &&
         batch.baked_poses != baked)) {
      continue;
    }
    if (baked != nullptr) {
      batch.baked_poses = baked;
      batch.baked_range = cmd.palette_range;
    }
    return slot;
  }
}

void CreatureFrame::add_batches() {
  constexpr std::size_t k_most_models = 2U;
  const std::size_t first_batch = m_batches.size();
  m_batch_slots.assign(std::bit_ceil(2U * k_most_models * m_creatures.size() + 1U),
                       k_no_batch);
  m_pieces.clear();
  for (std::size_t i = 0; i < m_creatures.size(); ++i) {
    const float allowed_error = m_allowed_errors[i];
    if (allowed_error < 0.0F) {
      continue;
    }
    const Creature& creature = m_creatures[i];
    const auto add = [&](const RiggedMesh* mesh) {
      if (mesh != nullptr && mesh->index_count() != 0U) {
        const std::uint32_t batch =
            batch_for(*mesh, mesh->levels().within(allowed_error), creature);
        ++m_batches[batch].count;
        m_pieces.push_back({.batch = batch, .texel = creature.texel});
      }
    };
    const RiggedMesh* const from_afar = creature.cmd->from_afar;
    if (from_afar != nullptr && from_afar->levels()[0].error <= allowed_error) {
      add(from_afar);
    } else {
      add(creature.cmd->mesh);
      add(creature.cmd->worn);
    }
  }

  // Those of a batch have to lie next to each other.
  auto end = static_cast<std::uint32_t>(m_list.size());
  for (std::size_t i = first_batch; i < m_batches.size(); ++i) {
    m_batches[i].first = end;
    end += std::exchange(m_batches[i].count, 0U);
  }
  m_list.resize(end);
  for (const Piece& piece : m_pieces) {
    CreatureBatch& batch = m_batches[piece.batch];
    m_list[batch.first + batch.count++] = piece.texel;
  }
  m_picture_ends.push_back(m_batches.size());
}

void CreatureFrame::gather(const DrawQueue& queue,
                           const QVector3D& eye,
                           const DetailView& detail,
                           std::size_t texels_per_page) {
  m_creatures.clear();
  m_allowed_errors.clear();
  m_batches.clear();
  m_picture_ends.clear();
  m_list.clear();
  m_page_starts.clear();
  m_used = 0;
  m_texels_per_page = std::max(texels_per_page, k_most_texels);

  for (const PreparedBatch& prepared : queue.prepared_batches()) {
    if (prepared.type != DrawCmdType::RiggedCreature) {
      continue;
    }
    for (std::size_t i = prepared.start; i < prepared.end(); ++i) {
      const auto& cmd = std::get<RiggedCreatureCmdIndex>(queue.get_sorted(i));
      if (!can_be_drawn(cmd)) {
        continue;
      }
      const QVector3D place = cmd.world.column(3).toVector3D();
      const float scale = scale_of(cmd.world);
      m_allowed_errors.push_back(
          detail.allowed_error(place, reach_of(cmd) * scale, scale));
      const std::uint32_t texel = place_creature(cmd);
      m_creatures.push_back({.cmd = &cmd,
                             .texel = texel,
                             .page = current_page(),
                             .scale = scale,
                             .distance = throws_shadow(cmd) ? (place - eye).length()
                                                            : k_throws_no_shadow});
    }
  }
  add_batches();
}

auto CreatureFrame::add_shadow_cascade(const CasterReach& reach) -> std::size_t {
  const float nearest = reach.near_distance - reach.slack;
  const float furthest = reach.far_distance + reach.slack;
  const auto in_reach = [&](const Creature& creature) {
    return creature.distance >= nearest && creature.distance <= furthest;
  };

  float cutoff = k_throws_no_shadow;
  std::size_t left_out = 0;
  if (reach.most != 0U) {
    m_near_casters.clear();
    for (const Creature& creature : m_creatures) {
      if (in_reach(creature)) {
        m_near_casters.push_back(creature.distance);
      }
    }
    if (m_near_casters.size() > reach.most) {
      const auto last =
          m_near_casters.begin() + static_cast<std::ptrdiff_t>(reach.most);
      std::nth_element(m_near_casters.begin(), last, m_near_casters.end());
      cutoff = *last;
      left_out = m_near_casters.size() - reach.most;
    }
  }

  for (std::size_t i = 0; i < m_creatures.size(); ++i) {
    const Creature& creature = m_creatures[i];
    m_allowed_errors[i] = in_reach(creature) && creature.distance < cutoff
                              ? reach.detail.allowed_error(creature.scale)
                              : k_left_out;
  }
  add_batches();
  return left_out;
}

} // namespace Render::GL
