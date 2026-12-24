#pragma once

#include <QVector3D>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "render/frame/role_color_palette.h"
#include "render/geom/detail_levels.h"
#include "render/geom/detail_view.h"
#include "render/geom/packed_pose.h"

namespace Render::GL {

class DrawQueue;
class InstanceBlock;
class RiggedMesh;
struct RiggedCreatureCmd;

// One texel of the creature buffer.
using CreatureTexel = std::array<float, 4>;

// Creatures that share a version of a mesh and are drawn by one call.
struct CreatureBatch {
  const RiggedMesh* mesh{nullptr};
  DetailLevel level;
  // The ready-made animation some of them play. The others bring their own pose.
  const InstanceBlock* baked_poses{nullptr};
  PoseRange baked_range;
  std::uint32_t bone_count{0};
  // Which of the list() they are, and the page that tells about them.
  std::uint32_t first{0};
  std::uint32_t count{0};
  std::uint32_t page{0};
};

// Everything the creature shaders read about one frame: who stands where, in which
// colours and pose, and who throws a shadow into which cascade. It is gathered from
// the draw queue before the first draw, so that it can be sent in a single piece. An
// upload between two draws makes the graphics card finish the first before it may
// start the second, and one per batch cost more than drawing the army did.
//
// Everybody is sent once, whatever they wear and into however many shadow maps they
// are drawn. Each of those shows them in the versions that are good enough for it: up
// close the body and the equipment, from afar a single model of both.
//
// assets/shaders/include/creature_data.glsl reads what this writes.
class CreatureFrame {
public:
  static constexpr std::size_t k_creature_texels = 8;

  // Nearly every computer takes a frame as one page. Where a shader cannot see that
  // much of a buffer, the creatures are spread over several.
  void gather(const DrawQueue& queue,
              const QVector3D& eye,
              const DetailView& detail,
              std::size_t texels_per_page);

  struct CasterReach {
    float near_distance{0.0F};
    float far_distance{0.0F};
    // How much further away a creature may stand and still throw its shadow into view.
    float slack{0.0F};
    // The closest this many throw one. Zero: all of them.
    std::size_t most{0};
    // How far off a shadow may be without anybody being able to tell.
    DetailView detail{};
  };
  // Returns how many creatures in reach were left out because there were too many. The
  // queue gather() was given has to be as it was.
  auto add_shadow_cascade(const CasterReach& reach) -> std::size_t;

  [[nodiscard]] auto page_count() const noexcept -> std::size_t {
    return m_page_starts.size();
  }
  [[nodiscard]] auto
  page(std::size_t index) const noexcept -> std::span<const CreatureTexel>;
  // For every model to draw, the texel its creature starts at within its page. Those of
  // the picture come first and those that throw shadows follow.
  [[nodiscard]] auto list() const noexcept -> std::span<const std::uint32_t> {
    return m_list;
  }
  // The draws of the picture.
  [[nodiscard]] auto batches() const noexcept -> std::span<const CreatureBatch> {
    return batches_of(0U);
  }
  [[nodiscard]] auto
  casters(std::size_t cascade) const noexcept -> std::span<const CreatureBatch> {
    return batches_of(cascade + 1U);
  }
  [[nodiscard]] auto creature_count() const noexcept -> std::size_t {
    return m_creatures.size();
  }

private:
  // The most that one creature takes: itself, its colours and a pose of its own.
  static constexpr std::size_t k_most_texels =
      k_creature_texels + RoleColorPalette::k_capacity +
      (k_max_pose_bones * k_bone_bytes / sizeof(CreatureTexel));

  struct Creature {
    const RiggedCreatureCmd* cmd{nullptr};
    // Where it starts within its page.
    std::uint32_t texel{0};
    std::uint32_t page{0};
    // How many times the size its models are made in it is drawn.
    float scale{0.0F};
    // From the camera. Endless for one that throws no shadow.
    float distance{0.0F};
  };

  // A troop shares its colours, and those of its soldiers that move alike their pose.
  // This remembers where such a thing already lies in the page.
  class SharedPlaces {
  public:
    void forget_all();
    // The texel it starts at: an earlier one, or the one offered if it is new.
    struct Place {
      std::uint32_t texel{0};
      bool is_new{false};
    };
    auto find_or_add(const void* what, std::uint32_t offered) -> Place;

  private:
    struct Entry {
      const void* what{nullptr};
      std::uint32_t texel{0};
      std::uint32_t round{0};
    };
    [[nodiscard]] auto entry_for(const void* what) -> Entry&;
    void grow();

    std::vector<Entry> m_entries;
    std::size_t m_count{0};
    std::uint32_t m_round{0};
  };

  void start_page();
  [[nodiscard]] auto current_page() const noexcept -> std::uint32_t {
    return static_cast<std::uint32_t>(m_page_starts.size() - 1U);
  }
  [[nodiscard]] auto next_texel() const noexcept -> std::uint32_t {
    return static_cast<std::uint32_t>(m_used - m_page_starts.back());
  }
  auto take_texels(std::size_t count) -> CreatureTexel*;
  auto place_creature(const RiggedCreatureCmd& cmd) -> std::uint32_t;
  auto place_pose(const RiggedCreatureCmd& cmd) -> CreatureTexel;
  auto place_colors(const RoleColorPalette& colors) -> std::uint32_t;

  // Adds the draws of one picture, or of one shadow map. `m_allowed_errors` says how
  // far off the models of each creature may be there, and leaves out those below zero.
  void add_batches();
  auto batch_for(const RiggedMesh& mesh,
                 std::size_t version,
                 const Creature& creature) -> std::uint32_t;
  [[nodiscard]] auto
  batches_of(std::size_t picture) const noexcept -> std::span<const CreatureBatch>;

  std::vector<CreatureTexel> m_texels;
  std::size_t m_used{0};
  std::size_t m_texels_per_page{0};
  std::vector<std::size_t> m_page_starts;
  std::vector<Creature> m_creatures;
  std::vector<float> m_allowed_errors;
  std::vector<float> m_near_casters;

  std::vector<std::uint32_t> m_list;
  std::vector<CreatureBatch> m_batches;
  // Where the batches of the picture end, then those of each cascade.
  std::vector<std::size_t> m_picture_ends;
  // The models of the picture that is being added, before they are put in order.
  struct Piece {
    std::uint32_t batch{0};
    std::uint32_t texel{0};
  };
  std::vector<Piece> m_pieces;
  // Finds the batches of that picture by their mesh.
  std::vector<std::uint32_t> m_batch_slots;
  SharedPlaces m_places;
};

} // namespace Render::GL
