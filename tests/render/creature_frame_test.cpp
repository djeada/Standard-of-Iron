#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <utility>
#include <vector>

#include "render/backend/creature_frame.h"
#include "render/backend/kept_colors.h"
#include "render/frame/draw_commands.h"
#include "render/frame/draw_queue.h"
#include "render/frame/role_color_palette.h"
#include "render/geom/detail_levels.h"
#include "render/geom/detail_view.h"
#include "render/geom/instance_block.h"
#include "render/geom/packed_pose.h"
#include "render/geom/rigged_mesh.h"
#include "tests/render/unpacked_bone.h"

namespace {

using Render::RoleColorPalette;
using Render::GL::CreatureFrame;
using Render::GL::CreatureTexel;
using Render::GL::DetailLevels;
using Render::GL::DetailView;
using Render::GL::DrawQueue;
using Render::GL::KeptColors;
using Render::GL::RiggedCreatureCmd;
using Render::GL::RiggedMesh;

auto triangle() -> std::unique_ptr<RiggedMesh> {
  return std::make_unique<RiggedMesh>(std::vector<Render::GL::RiggedVertex>(3U),
                                      std::vector<std::uint32_t>{0U, 1U, 2U});
}

// Its second and third version are one and four centimetres off.
auto in_three_versions() -> std::unique_ptr<RiggedMesh> {
  DetailLevels levels(6U);
  levels.add_coarser({.first_index = 6U, .index_count = 3U, .error = 0.01F});
  levels.add_coarser({.first_index = 9U, .index_count = 3U, .error = 0.04F});
  return std::make_unique<RiggedMesh>(
      std::vector<Render::GL::RiggedVertex>(3U),
      std::vector<std::uint32_t>{0U, 1U, 2U, 0U, 1U, 2U, 0U, 1U, 2U, 0U, 1U, 2U},
      levels);
}

// Bones that differ from each other and from those of every other seed.
auto pose(float seed, std::size_t bones) -> std::vector<QMatrix4x4> {
  std::vector<QMatrix4x4> result(bones);
  for (std::size_t i = 0; i < bones; ++i) {
    result[i].translate(seed, static_cast<float>(i), 0.5F);
    result[i].rotate(10.0F * static_cast<float>(i + 1U), 0.0F, 1.0F, 0.0F);
  }
  return result;
}

auto creature(RiggedMesh& mesh,
              const std::vector<QMatrix4x4>& bones,
              float distance = 0.0F) -> RiggedCreatureCmd {
  RiggedCreatureCmd cmd;
  cmd.mesh = &mesh;
  cmd.bone_palette = bones.data();
  cmd.bone_count = static_cast<std::uint32_t>(bones.size());
  cmd.world.translate(distance, 0.0F, 0.0F);
  return cmd;
}

constexpr std::size_t k_plenty = 1U << 20U;

void gather(CreatureFrame& frame,
            std::vector<RiggedCreatureCmd> creatures,
            std::size_t texels_per_page = k_plenty,
            const DetailView& detail = {}) {
  // The frame reads the commands again for every shadow cascade.
  static DrawQueue queue;
  queue.clear();
  for (auto& cmd : creatures) {
    queue.submit(std::move(cmd));
  }
  queue.sort_for_batching();
  frame.gather(queue, {}, detail, texels_per_page, true);
}

// How many models the picture is drawn from.
auto models_drawn(const CreatureFrame& frame) -> std::size_t {
  std::size_t count = 0;
  for (const auto& batch : frame.batches()) {
    count += batch.count;
  }
  return count;
}

auto texel_count(const CreatureFrame& frame) -> std::size_t {
  std::size_t count = 0;
  for (std::size_t page = 0; page < frame.page_count(); ++page) {
    count += frame.page(page).size();
  }
  return count;
}

// Reads one creature the way creature_data.glsl does.
struct Reader {
  std::span<const CreatureTexel> page;
  std::size_t first{0};

  // The piece at this place of the list.
  Reader(const CreatureFrame& frame, std::size_t piece)
      : first(frame.list()[piece]) {
    for (const auto& batch : frame.batches()) {
      if (piece >= batch.first && piece < batch.first + batch.count) {
        page = frame.page(batch.page);
      }
    }
  }

  [[nodiscard]] auto trait(std::size_t texel) const -> CreatureTexel {
    return page[first + texel];
  }
  [[nodiscard]] auto world() const -> QMatrix4x4 {
    QMatrix4x4 result;
    for (int row = 0; row < 3; ++row) {
      const auto texel = trait(static_cast<std::size_t>(row));
      result.setRow(row, {texel[0], texel[1], texel[2], texel[3]});
    }
    return result;
  }
  [[nodiscard]] auto x() const -> float { return world()(0, 3); }
  [[nodiscard]] auto first_pose_texel() const -> std::size_t {
    return static_cast<std::size_t>(trait(7U)[1]);
  }
  [[nodiscard]] auto bone(std::size_t index) const -> QMatrix4x4 {
    return TestPose::unpacked(
        reinterpret_cast<const Render::GL::PoseTexel*>(page.data()) +
        first_pose_texel() + (index * Render::GL::k_bone_texels));
  }
};

auto close(const QMatrix4x4& found, const QMatrix4x4& expected) -> bool {
  float worst = 0.0F;
  for (int i = 0; i < 16; ++i) {
    worst = std::max(worst, std::abs(found.constData()[i] - expected.constData()[i]));
  }
  return worst < 5.0e-4F;
}

auto casters_of(const CreatureFrame& frame,
                std::size_t cascade) -> std::vector<CreatureTexel> {
  std::vector<CreatureTexel> result;
  for (const auto& run : frame.casters(cascade)) {
    const auto page = frame.page(run.page);
    for (const std::uint32_t creature : frame.list().subspan(run.first, run.count)) {
      // How far along the x axis it stands, and how solid it is.
      result.push_back({page[creature][3], page[creature + 3U][3], 0.0F, 0.0F});
    }
  }
  return result;
}

} // namespace

TEST(CreatureFrame, EveryCreatureKeepsItsPlacePoseAndLook) {
  const auto body = triangle();
  const auto helmet = triangle();
  const auto first = pose(1.0F, 5U);
  const auto second = pose(2.0F, 5U);

  auto one = creature(*body, first, 3.0F);
  one.color = {0.1F, 0.2F, 0.3F};
  one.alpha = 0.9F;
  one.variation_scale = {1.1F, 1.2F, 1.3F};
  one.material_id = 7;
  one.wear_params = {0.4F, 0.5F, 0.6F, 0.7F};
  one.eyelid_closure = 0.25F;
  // As much of this is seen through as of the other, or they would not go together.
  auto other = creature(*body, second, 4.0F);
  other.alpha = one.alpha;
  CreatureFrame frame;
  gather(frame, {one, creature(*helmet, first, 3.0F), other});

  ASSERT_EQ(models_drawn(frame), 3U);
  ASSERT_EQ(frame.batches().size(), 2U);
  std::size_t seen = 0;
  for (const auto& batch : frame.batches()) {
    EXPECT_EQ(batch.first, seen);
    EXPECT_EQ(batch.count, batch.mesh == body.get() ? 2U : 1U);
    EXPECT_EQ(batch.baked_poses, nullptr);
    seen += batch.count;
  }
  for (std::size_t i = 0; i < 3U; ++i) {
    const Reader piece{frame, i};
    const auto& expected = qFuzzyCompare(piece.x(), 4.0F) ? second : first;
    for (std::size_t bone = 0; bone < expected.size(); ++bone) {
      EXPECT_TRUE(close(piece.bone(bone), expected[bone]))
          << "piece " << i << " bone " << bone;
    }
  }
  const auto& body_batch =
      frame.batches()[frame.batches()[0].mesh == body.get() ? 0U : 1U];
  const Reader piece{frame, body_batch.first};
  ASSERT_FLOAT_EQ(piece.x(), 3.0F);
  EXPECT_EQ(piece.trait(3U), (CreatureTexel{0.1F, 0.2F, 0.3F, 0.9F}));
  EXPECT_EQ(piece.trait(4U), (CreatureTexel{1.1F, 1.2F, 1.3F, 7.0F}));
  EXPECT_EQ(piece.trait(5U), (CreatureTexel{0.4F, 0.5F, 0.6F, 0.7F}));
  EXPECT_FLOAT_EQ(piece.trait(6U)[3], 0.25F);
}

TEST(CreatureFrame, ASoldierIsSentOnceHoweverManyPiecesItWears) {
  const auto body = triangle();
  const auto shield = triangle();
  const auto bones = pose(1.0F, 20U);
  auto one = creature(*body, bones, 2.0F);
  one.worn = shield.get();
  const auto other_bones = pose(2.0F, 20U);
  CreatureFrame frame;
  gather(frame, {one, creature(*body, other_bones, 3.0F)});

  EXPECT_EQ(frame.creature_count(), 2U);

  ASSERT_EQ(models_drawn(frame), 3U);
  EXPECT_EQ(std::set<std::uint32_t>(frame.list().begin(), frame.list().end()).size(),
            2U);
  EXPECT_EQ(texel_count(frame), 2U * (CreatureFrame::k_creature_texels + 20U))
      << "a bone takes one texel";
  for (std::size_t i = 0; i < 3U; ++i) {
    const Reader piece{frame, i};
    EXPECT_TRUE(close(piece.bone(19U),
                      qFuzzyCompare(piece.x(), 3.0F) ? other_bones[19] : bones[19]));
  }
}

TEST(CreatureFrame, ThoseThatMoveAlikeSendTheirPoseOnce) {
  const auto body = triangle();
  const auto bones = pose(1.0F, 20U);
  CreatureFrame frame;
  gather(frame, {creature(*body, bones, 1.0F), creature(*body, bones, 2.0F)});

  EXPECT_EQ((Reader{frame, 0U}.first_pose_texel()),
            (Reader{frame, 1U}.first_pose_texel()));
  EXPECT_EQ(texel_count(frame), (2U * CreatureFrame::k_creature_texels) + 20U);
}

TEST(CreatureFrame, ATroopSendsItsColoursOnce) {
  const auto body = triangle();
  const auto bones = pose(1.0F, 2U);
  auto colors = std::make_shared<RoleColorPalette>();
  colors->count = 3U;
  colors->colors[2] = {0.7F, 0.8F, 0.9F};
  auto one = creature(*body, bones, 1.0F);
  one.role_colors = colors;
  one.role_color_count = 3U;
  auto other = creature(*body, bones, 2.0F);
  other.role_colors = colors;
  other.role_color_count = 3U;
  CreatureFrame frame;
  gather(frame, {one, other, creature(*body, bones, 3.0F)});

  EXPECT_EQ(texel_count(frame), (3U * CreatureFrame::k_creature_texels) + 2U)
      << "the colours are not part of what every frame sends";
  const Reader reader{frame, 0U};
  EXPECT_FLOAT_EQ(reader.trait(6U)[0], 3.0F);
  EXPECT_FLOAT_EQ((Reader{frame, 2U}.trait(6U)[0]), 0.0F)
      << "it brought no colours of its own";
  const float first = reader.trait(6U)[1];
  EXPECT_FLOAT_EQ((Reader{frame, 1U}.trait(6U)[1]), first);
  ASSERT_EQ(frame.colors().texels().size(), 3U);
  ASSERT_FLOAT_EQ(first, 0.0F);
  EXPECT_EQ(frame.colors().texels()[2], KeptColors::packed({0.7F, 0.8F, 0.9F}));

  const std::uint32_t round = frame.colors().round();
  gather(frame, {other});
  EXPECT_FLOAT_EQ((Reader{frame, 0U}.trait(6U)[1]), first);
  EXPECT_EQ(frame.colors().texels().size(), 3U) << "the card has them already";
  EXPECT_EQ(frame.colors().round(), round);
}

TEST(CreatureFrame, ColoursThatFindNoRoomComeWithThePage) {
  const auto body = triangle();
  const auto bones = pose(1.0F, 2U);
  // Many more than one page can show.
  constexpr std::size_t k_page = 256U;
  constexpr std::uint32_t k_colors = 5U;
  std::vector<RiggedCreatureCmd> crowd;
  for (std::size_t i = 0; i < 300U; ++i) {
    auto colors = std::make_shared<RoleColorPalette>();
    colors->count = k_colors;
    colors->colors[4] = {0.01F * static_cast<float>(i), 0.5F, 0.0F};
    auto& cmd = crowd.emplace_back(creature(*body, bones, static_cast<float>(i)));
    cmd.role_colors = std::move(colors);
    cmd.role_color_count = k_colors;
  }
  CreatureFrame frame;
  for (int round = 0; round < 2; ++round) {
    gather(frame, crowd, k_page);
    EXPECT_LE(frame.colors().texels().size(), k_page * 2U);
    std::size_t with_the_page = 0;
    for (std::size_t i = 0; i < crowd.size(); ++i) {
      const Reader reader{frame, i};
      // As creature_color() in creature_data.glsl finds it.
      const int first = static_cast<int>(reader.trait(6U)[1]);
      const int index = 4;
      const auto* const page =
          reinterpret_cast<const Render::GL::PoseTexel*>(reader.page.data());
      const auto& found =
          first >= 0 ? frame.colors().texels()[static_cast<std::size_t>(first + index)]
                     : page[index - 1 - first];
      EXPECT_EQ(found, KeptColors::packed({0.01F * reader.x(), 0.5F, 0.0F})) << i;
      with_the_page += first < 0 ? 1U : 0U;
    }
    EXPECT_GT(with_the_page, 0U);
    EXPECT_LT(with_the_page, crowd.size());
  }
}

TEST(CreatureFrame, APoseOfTheLastFrameIsNotSentAgain) {
  const auto body = triangle();
  const auto bones = pose(1.0F, 20U);
  std::array<Render::GL::PackedPose, 3> packed;
  for (std::size_t i = 0; i < packed.size(); ++i) {
    packed.at(i).pack(bones);
  }
  const auto in_pose = [&](std::size_t which, float distance) {
    auto cmd = creature(*body, bones, distance);
    cmd.packed_pose = &packed.at(which);
    cmd.packed_pose_id = which + 1U;
    return cmd;
  };
  constexpr float k_this_frame = 0.0F;
  constexpr float k_last_frame = 2.0F;
  CreatureFrame frame;
  gather(frame, {in_pose(0U, 1.0F), in_pose(1U, 2.0F)});
  const auto trait_of = [&](float distance) {
    for (std::size_t i = 0; i < models_drawn(frame); ++i) {
      if (const Reader reader{frame, i}; qFuzzyCompare(reader.x(), distance)) {
        return reader.trait(7U);
      }
    }
    return CreatureTexel{-1.0F, -1.0F, -1.0F, -1.0F};
  };
  const CreatureTexel sent = trait_of(2.0F);
  EXPECT_FLOAT_EQ(sent[0], k_this_frame);

  gather(frame, {in_pose(2U, 1.0F), in_pose(1U, 2.0F)});
  EXPECT_EQ(texel_count(frame), (2U * CreatureFrame::k_creature_texels) + 20U);
  EXPECT_FLOAT_EQ(trait_of(1.0F)[0], k_this_frame);
  EXPECT_FLOAT_EQ(trait_of(2.0F)[0], k_last_frame);
  EXPECT_FLOAT_EQ(trait_of(2.0F)[1], sent[1]) << "it lies where it was sent to";

  gather(frame, {in_pose(1U, 2.0F)});
  EXPECT_FLOAT_EQ(trait_of(2.0F)[0], k_this_frame)
      << "the page it was sent with is gone by now";

  DrawQueue queue;
  queue.submit(in_pose(1U, 2.0F));
  queue.sort_for_batching();
  frame.gather(queue, {}, {}, k_plenty, false);
  EXPECT_FLOAT_EQ(trait_of(2.0F)[0], k_this_frame) << "nobody kept the last page";
}

TEST(CreatureFrame, OnlyASinglePageIsKeptForTheNextFrame) {
  const auto body = triangle();
  const auto bones = pose(1.0F, 20U);
  std::vector<Render::GL::PackedPose> packed(20U);
  std::vector<RiggedCreatureCmd> crowd;
  for (std::size_t i = 0; i < packed.size(); ++i) {
    packed[i].pack(bones);
    auto& cmd = crowd.emplace_back(creature(*body, bones, static_cast<float>(i)));
    cmd.packed_pose = &packed[i];
    cmd.packed_pose_id = i + 1U;
  }
  CreatureFrame frame;
  gather(frame, crowd, 256U);
  ASSERT_GT(frame.page_count(), 1U);
  gather(frame, crowd, 256U);
  for (std::size_t i = 0; i < crowd.size(); ++i) {
    EXPECT_FLOAT_EQ((Reader{frame, i}.trait(7U)[0]), 0.0F);
  }
}

TEST(CreatureFrame, ReadyMadeAnimationIsPointedAtAndNotSentAgain) {
  const auto body = triangle();
  const auto bones = pose(1.0F, 20U);
  const Render::GL::InstanceBlock baked;
  auto walking = creature(*body, bones);
  walking.palette_block = &baked;
  walking.palette_frames_resident = true;
  walking.palette_offset = 20U * Render::GL::k_bone_bytes;
  walking.palette_next_offset = 40U * Render::GL::k_bone_bytes;
  walking.palette_lerp = 0.25F;
  CreatureFrame frame;
  gather(frame, {walking});

  ASSERT_EQ(frame.batches().size(), 1U);
  EXPECT_EQ(frame.batches()[0].baked_poses, &baked);
  EXPECT_EQ(texel_count(frame), CreatureFrame::k_creature_texels);
  EXPECT_EQ((Reader{frame, 0U}.trait(7U)), (CreatureTexel{1.0F, 20.0F, 40.0F, 0.25F}))
      << "the shader counts these in bones";
}

TEST(CreatureFrame, OneDrawBindsOneReadyMadeAnimation) {
  const auto body = triangle();
  const auto bones = pose(1.0F, 2U);
  const std::array<Render::GL::InstanceBlock, 2> baked;
  std::vector<RiggedCreatureCmd> crowd;
  // Two kinds of animation take turns, and every third brings a pose of its own.
  for (std::size_t i = 0; i < 12U; ++i) {
    auto& cmd = crowd.emplace_back(creature(*body, bones, static_cast<float>(i)));
    if (i % 3U != 0U) {
      cmd.palette_block = &baked.at(i % 2U);
      cmd.palette_frames_resident = true;
    }
  }
  CreatureFrame frame;
  gather(frame, std::move(crowd));

  ASSERT_EQ(frame.batches().size(), 2U);
  EXPECT_NE(frame.batches()[0].baked_poses, frame.batches()[1].baked_poses);
  std::size_t drawn = 0;
  for (std::size_t i = 0; i < 12U; ++i) {
    const auto& batch = frame.batches()[i < frame.batches()[0].count ? 0U : 1U];
    const Reader reader{frame, i};
    const auto who = static_cast<std::size_t>(reader.x());
    if (who % 3U != 0U) {
      EXPECT_EQ(batch.baked_poses, &baked.at(who % 2U)) << who;
      ++drawn;
    }
  }
  EXPECT_EQ(drawn, 8U);
}

TEST(CreatureFrame, ACreatureWithoutAPoseIsLeftOut) {
  const auto body = triangle();
  const auto bones = pose(1.0F, 2U);
  auto lost = creature(*body, bones);
  lost.bone_palette = nullptr;
  CreatureFrame frame;
  gather(frame, {lost});
  EXPECT_TRUE(frame.batches().empty());
  EXPECT_EQ(models_drawn(frame), 0U);
  EXPECT_EQ(frame.page_count(), 0U);
}

TEST(CreatureFrame, AFrameRemembersNothingOfTheOneBefore) {
  const auto body = triangle();
  auto bones = pose(1.0F, 3U);
  CreatureFrame frame;
  gather(frame, {creature(*body, bones), creature(*body, bones, 5.0F)});
  (void)frame.add_shadow_cascade({.far_distance = 100.0F});

  bones = pose(9.0F, 3U);
  gather(frame, {creature(*body, bones, 7.0F)});
  ASSERT_EQ(models_drawn(frame), 1U);
  EXPECT_TRUE(frame.casters(0U).empty());
  EXPECT_EQ(texel_count(frame), CreatureFrame::k_creature_texels + 3U);
  EXPECT_TRUE(close(Reader{frame, 0U}.bone(2U), bones[2]));

  gather(frame, {});
  EXPECT_TRUE(frame.batches().empty());
  EXPECT_TRUE(frame.list().empty());
  EXPECT_EQ(texel_count(frame), 0U);
}

TEST(CreatureFrame, AnArmyFindsItsPosesHoweverSmallAPageIs) {
  constexpr std::size_t k_soldiers = 3000U;
  const auto body = triangle();
  const auto shield = triangle();
  std::vector<std::vector<QMatrix4x4>> poses;
  std::vector<RiggedCreatureCmd> army;
  poses.reserve(k_soldiers);
  for (std::size_t i = 0; i < k_soldiers; ++i) {
    const auto& bones = poses.emplace_back(pose(0.02F * static_cast<float>(i), 2U));
    auto soldier = creature(*body, bones, static_cast<float>(i));
    soldier.worn = shield.get();
    army.push_back(soldier);
  }
  for (const std::size_t texels_per_page : {k_plenty, std::size_t{4096U}}) {
    CreatureFrame frame;
    gather(frame, army, texels_per_page);
    (void)frame.add_shadow_cascade({.far_distance = 4000.0F});

    ASSERT_EQ(models_drawn(frame), 2U * k_soldiers);
    EXPECT_EQ(frame.page_count() > 1U, texels_per_page != k_plenty);
    for (std::size_t page = 0; page < frame.page_count(); ++page) {
      EXPECT_LE(frame.page(page).size(), texels_per_page);
    }
    std::size_t drawn = 0;
    for (const auto& batch : frame.batches()) {
      EXPECT_EQ(batch.first, drawn) << "batches follow each other without a gap";
      EXPECT_GT(batch.count, 0U);
      drawn += batch.count;
    }
    EXPECT_EQ(drawn, 2U * k_soldiers);
    for (std::size_t i = 0; i < drawn; ++i) {
      const Reader piece{frame, i};
      ASSERT_NEAR(piece.bone(1U)(0, 3), 0.02F * piece.x(), 0.002F) << i;
    }
    EXPECT_EQ(casters_of(frame, 0U).size(), 2U * k_soldiers);
  }
}

TEST(CreatureFrame, ACascadeTakesTheCreaturesWithinItsReach) {
  const auto body = triangle();
  const auto horse = triangle();
  const auto bones = pose(1.0F, 2U);
  auto fading = creature(*body, bones, 12.0F);
  fading.alpha = 0.5F;
  CreatureFrame frame;
  gather(frame,
         {creature(*body, bones, 5.0F),
          creature(*body, bones, 12.0F),
          creature(*horse, bones, 14.0F),
          creature(*body, bones, 40.0F),
          fading});
  EXPECT_EQ(frame.add_shadow_cascade({.far_distance = 10.0F, .slack = 1.0F}), 0U);
  EXPECT_EQ(frame.add_shadow_cascade(
                {.near_distance = 10.0F, .far_distance = 20.0F, .slack = 1.0F}),
            0U);

  const auto distances = [&](std::size_t cascade) {
    std::set<float> result;
    for (const auto& caster : casters_of(frame, cascade)) {
      EXPECT_FLOAT_EQ(caster[1], 1.0F)
          << "a creature that is fading away throws no shadow";
      result.insert(caster[0]);
    }
    return result;
  };
  EXPECT_EQ(distances(0U), (std::set<float>{5.0F}));
  EXPECT_EQ(distances(1U), (std::set<float>{12.0F, 14.0F}));
  EXPECT_EQ(frame.casters(1U).size(), 2U) << "one draw for the men, one for the horse";
  EXPECT_TRUE(frame.casters(2U).empty()) << "nobody asked for a third cascade";
  EXPECT_EQ(models_drawn(frame), 5U)
      << "the shadows' part of the list must not count for the picture";
}

TEST(CreatureFrame, ACascadeThatIsSkippedKeepsThePlaceOfThoseAfterIt) {
  const auto body = triangle();
  const auto bones = pose(1.0F, 2U);
  CreatureFrame frame;
  gather(frame, {creature(*body, bones, 5.0F), creature(*body, bones, 25.0F)});
  (void)frame.add_shadow_cascade({.far_distance = 10.0F});
  frame.skip_shadow_cascade();
  (void)frame.add_shadow_cascade({.near_distance = 20.0F, .far_distance = 30.0F});

  EXPECT_EQ(casters_of(frame, 0U).size(), 1U);
  EXPECT_TRUE(frame.casters(1U).empty());
  ASSERT_EQ(casters_of(frame, 2U).size(), 1U);
  EXPECT_FLOAT_EQ(casters_of(frame, 2U)[0][0], 25.0F);
}

TEST(CreatureFrame, TheClosestKeepTheirShadowsWhenThereAreTooMany) {
  const auto body = triangle();
  const auto bones = pose(1.0F, 2U);
  std::vector<RiggedCreatureCmd> crowd;
  for (int i = 0; i < 50; ++i) {
    // Not in the order of their distance.
    crowd.push_back(creature(*body, bones, 1.0F + static_cast<float>((i * 7) % 50)));
  }
  CreatureFrame frame;
  gather(frame, std::move(crowd));
  EXPECT_EQ(frame.add_shadow_cascade({.far_distance = 100.0F, .most = 20U}), 30U);

  const auto casters = casters_of(frame, 0U);
  EXPECT_EQ(casters.size(), 20U);
  for (const auto& caster : casters) {
    EXPECT_LE(caster[0], 20.0F);
  }
}

TEST(CreatureFrame, TheSmallerOnTheScreenTheSimplerTheVersion) {
  const auto body = in_three_versions();
  const auto bones = pose(1.0F, 2U);
  // Half a pixel may be off. That is a centimetre at ten metres.
  const DetailView detail = DetailView::from_eye({}, 500.0F, 0.5F);
  auto giant = creature(*body, bones, 41.0F);
  giant.world.scale(2.0F);
  giant.alpha = 0.99F;
  CreatureFrame frame;
  gather(frame,
         {creature(*body, bones, 60.0F),
          creature(*body, bones, 5.0F),
          creature(*body, bones, 20.0F),
          giant,
          creature(*body, bones, 6.0F)},
         k_plenty,
         detail);

  ASSERT_EQ(models_drawn(frame), 5U);
  std::map<std::uint32_t, std::set<float>> drawn;
  std::uint32_t next = 0;
  for (const auto& batch : frame.batches()) {
    EXPECT_EQ(batch.first, next);
    next += batch.count;
    for (std::uint32_t i = batch.first; i < next; ++i) {
      drawn[batch.level.first_index].insert(Reader{frame, i}.x());
    }
  }
  EXPECT_EQ(frame.batches().size(), drawn.size()) << "one draw for each version";
  EXPECT_EQ(drawn,
            (std::map<std::uint32_t, std::set<float>>{
                {0U, {5.0F, 6.0F}}, {6U, {20.0F, 41.0F}}, {9U, {60.0F}}}))
      << "twice the size needs half the error";
}

TEST(CreatureFrame, AShadowMapGetsOneVersionForEverybody) {
  const auto body = in_three_versions();
  const auto bones = pose(1.0F, 2U);
  const Render::GL::InstanceBlock baked;
  auto walking = creature(*body, bones, 60.0F);
  walking.palette_block = &baked;
  walking.palette_frames_resident = true;
  CreatureFrame frame;
  gather(frame,
         {creature(*body, bones, 5.0F), creature(*body, bones, 20.0F), walking},
         k_plenty,
         DetailView::from_eye({}, 500.0F, 0.5F));
  ASSERT_EQ(frame.batches().size(), 3U);

  std::size_t cascade = 0;
  for (const auto& [allowed, first_index] :
       {std::pair{0.0F, 0U}, {0.02F, 6U}, {0.5F, 9U}}) {
    (void)frame.add_shadow_cascade(
        {.far_distance = 100.0F, .detail = DetailView::everywhere(allowed)});
    const auto runs = frame.casters(cascade++);
    ASSERT_EQ(runs.size(), 1U) << "one draw for all of them";
    EXPECT_EQ(runs[0].count, 3U);
    EXPECT_EQ(runs[0].level.first_index, first_index);
    EXPECT_EQ(runs[0].baked_poses, &baked)
        << "the one that plays a ready-made animation needs it";
  }
}

TEST(CreatureFrame, FromAfarASoldierIsASingleModel) {
  const auto body = in_three_versions();
  const auto armour = in_three_versions();
  // The finest version of it is two centimetres off, the other five.
  DetailLevels levels;
  levels.add_coarser({.index_count = 3U, .error = 0.02F});
  levels.add_coarser({.first_index = 3U, .index_count = 3U, .error = 0.05F});
  const RiggedMesh figure(std::vector<Render::GL::RiggedVertex>(3U),
                          std::vector<std::uint32_t>{0U, 1U, 2U, 0U, 1U, 2U},
                          levels);
  const auto bones = pose(1.0F, 2U);
  std::vector<RiggedCreatureCmd> troop;
  for (const float distance : {5.0F, 15.0F, 30.0F, 80.0F}) {
    auto& soldier = troop.emplace_back(creature(*body, bones, distance));
    soldier.worn = armour.get();
    soldier.from_afar = &figure;
  }
  auto naked = creature(*body, bones, 90.0F);
  troop.push_back(naked);
  CreatureFrame frame;
  // A centimetre at ten metres.
  gather(frame, troop, k_plenty, DetailView::from_eye({}, 500.0F, 0.5F));

  using Drawn = std::pair<const RiggedMesh*, std::uint32_t>;
  const auto drawn_at = [&](std::span<const Render::GL::CreatureBatch> batches,
                            float distance) {
    std::set<Drawn> result;
    for (const auto& batch : batches) {
      const auto page = frame.page(batch.page);
      for (const std::uint32_t who : frame.list().subspan(batch.first, batch.count)) {
        if (qFuzzyCompare(page[who][3], distance)) {
          result.emplace(batch.mesh, batch.level.first_index);
        }
      }
    }
    return result;
  };
  EXPECT_EQ(drawn_at(frame.batches(), 5.0F),
            (std::set<Drawn>{{body.get(), 0U}, {armour.get(), 0U}}));
  EXPECT_EQ(drawn_at(frame.batches(), 15.0F),
            (std::set<Drawn>{{body.get(), 6U}, {armour.get(), 6U}}));
  EXPECT_EQ(drawn_at(frame.batches(), 30.0F), (std::set<Drawn>{{&figure, 0U}}));
  EXPECT_EQ(drawn_at(frame.batches(), 80.0F), (std::set<Drawn>{{&figure, 3U}}));
  EXPECT_EQ(drawn_at(frame.batches(), 90.0F), (std::set<Drawn>{{body.get(), 9U}}))
      << "nobody made a figure of this one";

  // A shadow map shows the same crowd in versions of its own.
  (void)frame.add_shadow_cascade({.far_distance = 100.0F});
  (void)frame.add_shadow_cascade(
      {.far_distance = 100.0F, .detail = DetailView::everywhere(0.03F)});
  for (const float distance : {5.0F, 80.0F}) {
    EXPECT_EQ(drawn_at(frame.casters(0U), distance),
              (std::set<Drawn>{{body.get(), 0U}, {armour.get(), 0U}}));
    EXPECT_EQ(drawn_at(frame.casters(1U), distance), (std::set<Drawn>{{&figure, 0U}}));
  }
  EXPECT_EQ(texel_count(frame), (5U * CreatureFrame::k_creature_texels) + 2U)
      << "whatever it is drawn from, everybody is sent once";
}
