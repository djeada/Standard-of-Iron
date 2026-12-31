#include "render/entity/colosseum_crowd.h"

#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <ranges>
#include <span>
#include <utility>

#include "animation/clip_manifest.h"
#include "animation/showcase_pose_manifest.h"
#include "game/core/entity.h"
#include "game/units/building_body.h"
#include "render/creature/pipeline/creature_pipeline.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/civilian_actor.h"
#include "render/entity/home_activity.h"
#include "render/frame/draw_context.h"
#include "render/frame/submission_visibility.h"
#include "render/frame/submitter.h"

namespace Render::GL {
namespace {

using Colosseum::Place;
using Colosseum::row_front;
using Colosseum::row_top;
using Move = Animation::HumanoidShowcaseMove;

constexpr float k_degrees = 180.0F / std::numbers::pi_v<float>;
constexpr float k_elbow_room = 0.345F;
constexpr int k_benches = 15;

auto roll(std::uint32_t seed, std::uint32_t salt) -> float {
  return static_cast<float>(ambient_hash(seed + salt * 0x9e3779b9U) & 0xFFFFU) /
         65536.0F;
}

auto fract(float t) -> float {
  return t - std::floor(t);
}

auto smooth(float t) -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t * t * (3.0F - (2.0F * t));
}

// Shoulder to shoulder along one tier, from the first man to the last.
struct Run {
  int row;
  float height;
  float depth;
  float from;
  float to;
  float crowding;
};

void fill(const Run& run, std::vector<Place>& out) {
  constexpr float k_jitter = 0.05F;
  const int gaps = static_cast<int>((run.to - run.from) / k_elbow_room);
  const float pitch = gaps > 0 ? (run.to - run.from) / static_cast<float>(gaps) : 0.0F;
  for (int i = 0; i <= gaps; ++i) {
    const auto seed = ambient_hash(static_cast<std::uint32_t>(out.size() * 131U) +
                                   static_cast<std::uint32_t>(run.row * 977 + i));
    if (roll(seed, 2) < run.crowding) {
      out.push_back({.feet = {run.from + pitch * static_cast<float>(i) +
                                  k_jitter * (roll(seed, 1) - 0.5F),
                              run.height,
                              run.depth + k_jitter * (roll(seed, 3) - 0.5F)},
                     .row = run.row});
    }
  }
}

// What people put on for a day at the games. The senate has the lowest benches.
auto dress(int row, std::uint32_t seed) -> std::optional<FeastDress> {
  constexpr QVector3D k_white{0.93F, 0.90F, 0.82F};
  constexpr QVector3D k_purple{0.31F, 0.035F, 0.17F};
  constexpr std::array<QVector3D, 6> k_tunics{{{0.80F, 0.22F, 0.13F},
                                               {0.93F, 0.66F, 0.19F},
                                               {0.90F, 0.87F, 0.78F},
                                               {0.25F, 0.42F, 0.55F},
                                               {0.52F, 0.58F, 0.27F},
                                               {0.86F, 0.44F, 0.17F}}};
  constexpr std::array<QVector3D, 5> k_mantles{{{0.275F, 0.017F, 0.048F},
                                                {0.10F, 0.20F, 0.36F},
                                                {0.62F, 0.36F, 0.07F},
                                                {0.16F, 0.27F, 0.16F},
                                                {0.31F, 0.035F, 0.17F}}};
  if (row < 2) {
    return FeastDress{.tunic = k_white, .mantle = k_purple};
  }
  if (roll(seed, 11) < 0.40F) {
    return std::nullopt;
  }
  return FeastDress{.tunic = k_tunics[ambient_hash(seed ^ 0x51U) % k_tunics.size()],
                    .mantle = k_mantles[ambient_hash(seed ^ 0xA7U) % k_mantles.size()]};
}

} // namespace

namespace Colosseum {

auto places(const ColosseumBay& bay) -> std::vector<Place> {
  std::vector<Place> out;
  for (int row = 0; row < k_benches; ++row) {
    const float first = aisle_half_width(row) + 0.17F;
    const float last = bench_half_width(row, bay.turn) - 0.25F;
    for (const auto& [from, to] : {std::pair{-last, -first}, {first, last}}) {
      fill({.row = row,
            .height = row_top(row),
            .depth = row_front(row) + k_foothold,
            .from = from,
            .to = to,
            .crowding = 0.96F},
           out);
    }
    // Latecomers sit on the stairs, with their feet a step further down.
    if (has_stair(row) && has_stair(row - 1)) {
      const float side = (row % 2 == 0 ? 1.0F : -1.0F) * 0.17F;
      fill({.row = row,
            .height = row_top(row) - 0.5F * k_row_rise + 0.04F,
            .depth = row_front(row) - k_bench_front + k_foothold,
            .from = side,
            .to = side,
            .crowding = 0.34F},
           out);
    }
  }
  for (const auto& [depth, crowding] : {std::pair{4.90F, 0.88F}, {5.30F, 0.70F}}) {
    fill({.row = k_gallery,
          .height = k_gallery_floor,
          .depth = depth,
          .from = -k_gallery_half_width,
          .to = k_gallery_half_width,
          .crowding = crowding},
         out);
  }
  // The standard and the fire beside a gate stand on the lowest tier.
  if (bay.gate_side != 0) {
    std::erase_if(out, [](const Place& place) {
      return place.row == 0 && std::abs(std::abs(place.feet.x()) - 0.88F) < 0.42F;
    });
  }
  return out;
}

} // namespace Colosseum

auto ColosseumCrowd::take_seats(const DrawContext& ctx,
                                const ColosseumBay& bay) -> Section {
  const auto habit = [](std::uint16_t clip, float seconds, float pace) {
    return Habit{.clip = clip, .rate = pace / seconds};
  };
  const auto move = [&](Move which, float pace) {
    return habit(Animation::humanoid_showcase_clip(static_cast<std::uint8_t>(which)),
                 Animation::humanoid_showcase_move_duration(which),
                 pace);
  };
  const auto section = household_seed(ctx.entity->get_id());
  const float metre =
      1.0F / Game::Units::building_spawn_scale("marketplace").horizontal;

  // A smaller public is spread over the whole section, so take the places in no order.
  auto places = Colosseum::places(bay);
  std::vector<std::uint32_t> seeds(places.size());
  std::vector<std::size_t> order(places.size());
  for (std::size_t i = 0; i < places.size(); ++i) {
    seeds[i] = ambient_hash(section + static_cast<std::uint32_t>(i) * 0x85ebca6bU);
    order[i] = i;
  }
  std::ranges::sort(order, {}, [&](std::size_t i) { return seeds[i]; });

  Section stand;
  stand.fans.reserve(places.size());
  begin_civilian_actors();
  for (const std::size_t i : order) {
    const Place& place = places[i];
    const auto seed = ambient_hash(seeds[i]);
    const bool seated = place.row != Colosseum::k_gallery;
    const float pace = 0.86F + 0.28F * roll(seed, 4);
    const float whim = roll(seed, 5);
    Fan fan;
    fan.temper = {.seat = ctx.model.map(place.feet * metre),
                  .calm = 0.08F + 0.84F * roll(seed, 6),
                  .lag = 0.45F * roll(seed, 7)};
    fan.has_bench = seated;
    const float reach = seated
                            ? Colosseum::bench_half_width(place.row, bay.turn) - 0.25F
                            : Colosseum::k_gallery_half_width;
    // They crowd at the end of the row and do not all fit into the last seat.
    const float crush = 0.9F * roll(seed, 13);
    fan.left = std::min(0.0F, crush - reach - place.feet.x()) * metre;
    fan.right = std::max(0.0F, reach - crush - place.feet.x()) * metre;
    fan.offset = roll(seed, 8);
    fan.loud =
        move(roll(seed, 9) < 0.62F ? Move::SpectateCheer : Move::SpectateFist, pace);
    if (seated) {
      fan.quiet = move(whim < 0.70F   ? Move::SpectateWatch
                       : whim < 0.86F ? Move::SpectateTalk
                                      : Move::SpectateJeer,
                       pace);
    } else {
      fan.quiet = whim < 0.45F
                      ? habit(Animation::k_humanoid_idle_weave_clip, 3.0F, pace)
                  : whim < 0.70F ? move(Move::GestureCrossed, pace)
                  : whim < 0.85F ? move(Move::GestureTalk, pace)
                                 : move(Move::GesturePoint, pace);
    }
    const auto& rig = !seated && roll(seed, 10) < 0.45F ? nation_crew_rig(false)
                                                        : nation_civilian_rig(false);
    fan.scale = civilian_render_scale(ctx, rig) * (0.95F + 0.09F * roll(seed, 12));
    add_civilian_actor(ctx,
                       rig,
                       {.archetype = rig.idle,
                        .clip = fan.quiet.clip,
                        .owner_id = static_cast<std::uint32_t>(ctx.entity->get_id()),
                        .instance = static_cast<std::uint16_t>(i + 1U),
                        .seed = seed,
                        .dress = dress(place.row, seed)});
    stand.fans.push_back(fan);
  }
  stand.requests = take_civilian_requests();
  return stand;
}

// Seated and standing he repeats a clip. Between the two he gets up from the bench as
// far as he is roused, and the clips run into each other at either end of that.
void ColosseumCrowd::act(const Fan& fan,
                         const StreetMood& mood,
                         float applause,
                         float time,
                         Render::Creature::CreatureRenderRequest& request) {
  constexpr float k_run_in = 0.22F;
  constexpr Habit k_clap{.clip = Animation::k_humanoid_spectate_clap_clip,
                         .rate = 1.0F / 1.4F};
  const auto at = [&](const Habit& habit) {
    return fract(time * habit.rate + fan.offset);
  };
  const float up = mood.on_his_feet(fan.temper, time);
  const float clapping =
      fan.has_bench ? smooth((applause - fan.temper.calm) / 0.16F) : 0.0F;
  const Habit& seat = clapping > 0.5F ? k_clap : fan.quiet;

  auto& other = request.full_body_blend;
  const auto play =
      [&](std::uint16_t clip, float phase, const Habit& with, float share) {
        request.clip_id = clip;
        request.phase = phase;
        other.archetype = request.archetype;
        other.clip_id = with.clip;
        other.phase = at(with);
        other.weight = share;
        other.mode = share > 0.0F ? Render::Creature::PlaybackLayerMode::FullBodyBlend
                                  : Render::Creature::PlaybackLayerMode::None;
      };
  if (!fan.has_bench) {
    play(fan.quiet.clip, at(fan.quiet), fan.loud, up);
  } else if (up <= 0.0F) {
    play(fan.quiet.clip, at(fan.quiet), k_clap, clapping);
  } else if (up >= 1.0F) {
    play(fan.loud.clip, at(fan.loud), fan.loud, 0.0F);
  } else {
    const bool leaving = up < 0.5F;
    const float share = 1.0F - (leaving ? up : 1.0F - up) / k_run_in;
    play(Animation::k_humanoid_spectate_rise_clip,
         up,
         leaving ? seat : fan.loud,
         smooth(share));
  }
  request.character_motion =
      CharacterMotion(false,
                      up > 0.0F ? FacialExpression::Smile : FacialExpression::Rest,
                      up,
                      0.0F,
                      0.0F);
}

void ColosseumCrowd::frighten(Section& stand,
                              const QVector3D& along,
                              const StreetMood& mood,
                              float time) {
  constexpr float k_blade_reach = 0.95F;
  constexpr float k_up_seconds = 0.45F;
  constexpr float k_down_seconds = 3.0F;
  constexpr float k_run_speed = 1.9F;
  constexpr float k_metres_a_stride = 1.05F;
  const float dt = std::clamp(time - stand.time, 0.0F, 0.1F);
  const auto whereabouts = [&](const Fan& fan) {
    return fan.temper.seat + along * fan.fright.place;
  };

  const auto& slaughter = mood.slaughter();
  for (; stand.blows_seen < slaughter.size(); ++stand.blows_seen) {
    const auto& blow = slaughter[stand.blows_seen];
    Fan* victim = nullptr;
    float nearest = k_blade_reach;
    for (auto& fan : stand.fans) {
      const float off = (whereabouts(fan) - blow.place).length();
      if (!fan.fright.fell && off < nearest) {
        nearest = off;
        victim = &fan;
      }
    }
    if (victim != nullptr) {
      victim->fright.fell = blow.time;
    }
  }

  bool settled = !mood.panic();
  for (auto& fan : stand.fans) {
    Fright& he = fan.fright;
    if (he.fell) {
      settled = false;
      continue;
    }
    const QVector3D at = whereabouts(fan);
    const QVector3D terror = mood.terror(at);
    const float fear = terror.length();
    const bool afraid = fear > 0.0F || mood.dread(at) > fan.temper.calm;
    he.up =
        std::clamp(he.up + dt / (afraid ? k_up_seconds : -k_down_seconds), 0.0F, 1.0F);
    // With the dead straight before him one way is as good as the other.
    float way = QVector3D::dotProduct(terror, along);
    if (std::abs(way) < 0.25F * fear) {
      way = fan.offset < 0.5F ? -0.6F * fear : 0.6F * fear;
    }
    const float wish = he.up < 0.8F ? 0.0F
                                    : std::clamp(2.4F * way, -1.0F, 1.0F) *
                                          k_run_speed * (0.8F + 0.5F * fan.offset);
    he.speed += (wish - he.speed) * (1.0F - std::exp(-8.0F * dt));
    const float place = std::clamp(he.place + he.speed * dt, fan.left, fan.right);
    he.strides += std::abs(place - he.place) / k_metres_a_stride;
    if (place == fan.left || place == fan.right) {
      he.speed = 0.0F;
    }
    he.place = place;
    settled = settled && he.up <= 0.0F && he.place == 0.0F;
  }
  stand.disturbed = !settled;
}

// Up from the bench, along the row and, where it ends, back against the others.
void ColosseumCrowd::run_for_it(const Fan& fan,
                                float time,
                                Render::Creature::CreatureRenderRequest& request) {
  constexpr float k_falls_seconds = 1.15F;
  constexpr float k_runs = 0.30F;
  const Fright& he = fan.fright;
  request.full_body_blend.mode = Render::Creature::PlaybackLayerMode::None;
  request.full_body_blend.weight = 0.0F;
  request.character_motion =
      CharacterMotion(false, FacialExpression::Alarm, 1.0F, 0.0F, 0.0F);
  if (he.fell) {
    request.clip_id = fan.offset < 0.65F ? Animation::k_humanoid_die_infantry_side_clip
                                         : Animation::k_humanoid_die_infantry_clip;
    request.phase = std::clamp((time - *he.fell) / k_falls_seconds, 0.0F, 1.0F);
  } else if (std::abs(he.speed) > k_runs) {
    request.clip_id = Animation::k_humanoid_run_clip;
    request.phase = fract(he.strides + fan.offset);
  } else if (fan.has_bench && he.up < 1.0F) {
    request.clip_id = Animation::k_humanoid_spectate_rise_clip;
    request.phase = he.up;
  } else {
    // Some throw up their arms, the others shrink back.
    const Habit cowers{
        .clip = Animation::humanoid_showcase_clip(
            static_cast<std::uint8_t>(Move::GestureRecoil)),
        .rate = 1.3F / Animation::humanoid_showcase_move_duration(Move::GestureRecoil)};
    const Habit& habit = fan.temper.lag < 0.18F ? fan.loud : cowers;
    request.clip_id = habit.clip;
    request.phase = fract(time * habit.rate + fan.offset);
  }
}

void ColosseumCrowd::submit(const DrawContext& ctx,
                            const ColosseumBay& bay,
                            ISubmitter& out) {
  if (ctx.entity == nullptr || ctx.template_prewarm || ctx.home_activity == nullptr ||
      ctx.submission_visibility == nullptr || !nation_civilian_rig(false).valid() ||
      !nation_crew_rig(false).valid()) {
    return;
  }
  auto [found, arriving] = m_sections.try_emplace(ctx.entity->get_id());
  Section& stand = found->second;
  const auto& mood = ctx.home_activity->mood;
  const float time = ctx.animation_time;
  if (arriving || stand.games != mood.games()) {
    stand = take_seats(ctx, bay);
    stand.games = mood.games();
    stand.blows_seen = mood.slaughter().size();
  }
  const auto taken = static_cast<std::size_t>(std::ceil(
      ctx.home_activity->stands_filled * static_cast<float>(stand.fans.size())));

  const QVector3D inwards = ctx.model.mapVector(QVector3D(0.0F, 0.0F, -1.0F));
  const float bench_yaw = std::atan2(inwards.x(), inwards.z()) * k_degrees;
  const QVector3D focus = mood.arena_focus().value_or(QVector3D{});
  const float applause = mood.applause(ctx.model.column(3).toVector3D(), time);
  const QVector3D along = ctx.model.mapVector(QVector3D(1.0F, 0.0F, 0.0F)).normalized();
  if (mood.panic() || stand.disturbed) {
    frighten(stand, along, mood, time);
  }
  stand.time = time;

  for (std::size_t i = 0; i < taken; ++i) {
    constexpr float k_reach = 1.1F;
    constexpr float k_most_turn = 24.0F;
    const Fan& fan = stand.fans[i];
    auto& request = stand.requests[i];
    const bool frightened = fan.fright.fell || fan.fright.up > 0.0F;
    const QVector3D feet = fan.temper.seat + along * fan.fright.place;
    if (!ctx.submission_visibility->sphere_in_frustum(feet, k_reach)) {
      request.lod = Render::Creature::CreatureLOD::Culled;
      continue;
    }
    request.lod = Render::Creature::CreatureLOD::Full;
    request.alpha =
        ctx.submission_visibility->lens_gap_visibility(feet, request.entity_id);
    if (frightened) {
      run_for_it(fan, time, request);
    } else {
      act(fan, mood, applause, time, request);
    }
    // He follows the fight as far as he can turn without taking his neighbour's place.
    const float sight =
        std::atan2(focus.x() - feet.x(), focus.z() - feet.z()) * k_degrees;
    const float turn = std::remainder(sight - bench_yaw, 360.0F);
    // Whoever runs turns to where he is going.
    const float flight = 90.0F * std::clamp(fan.fright.speed, -1.0F, 1.0F);
    request.world.setToIdentity();
    request.world.translate(feet);
    request.world.rotate(
        bench_yaw +
            (frightened ? -flight : k_most_turn * std::tanh(turn / k_most_turn)),
        0.0F,
        1.0F,
        0.0F);
    request.world.scale(fan.scale);
  }
  (void)Render::Creature::Pipeline::CreaturePipeline::submit_requests(
      std::span(stand.requests).first(taken), out);
}

} // namespace Render::GL
