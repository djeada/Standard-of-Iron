#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

#include "app/core/battlefield_presenter.h"
#include "app/core/motion_track.h"
#include "app/core/presentation_frame.h"
#include "app/input/viewport_state.h"
#include "game/map/visibility_service.h"
#include "render/ground/fog_renderer.h"
#include "render/ground/rain_renderer.h"
#include "render/scene/scene_renderer.h"

namespace {

using App::Core::BattlefieldPresenter;
using App::Core::MotionTrack;
using App::Core::PacedMotion;
using App::Core::PresentationDelay;
using App::Core::PresentationFrame;
using App::Core::PresentedCommanderPose;
using App::Core::PresentedMotion;
using namespace std::chrono_literals;

using Clock = MotionTrack::Clock;

constexpr Clock::time_point k_start{100s};
constexpr auto k_tick = std::chrono::microseconds(16667);

auto seconds(Clock::duration duration) -> double {
  return std::chrono::duration<double>(duration).count();
}

// A camera flying east at a steady speed, seen from behind and above.
auto flying(Clock::time_point at, float metres_per_second) -> PresentedMotion {
  const auto x = static_cast<float>(seconds(at - k_start)) * metres_per_second;
  return {.eye = {x, 20.0F, 20.0F},
          .target = {x, 0.0F, 0.0F},
          .animation_time = static_cast<float>(seconds(at - k_start))};
}

// Runs ticks and frames side by side the way the two threads do, and returns how far
// the view moved in each frame, divided by how far it should have moved.
auto frame_steps(Clock::duration frame_interval,
                 const std::vector<Clock::duration>& tick_costs)
    -> std::vector<double> {
  constexpr float k_speed = 60.0F;
  PacedMotion motion;
  PresentationDelay delay{k_tick};
  std::vector<double> steps;
  Clock::time_point next_tick = k_start;
  std::size_t tick = 0;
  std::optional<float> last_x;
  std::vector<std::pair<Clock::time_point, Clock::time_point>> pending;

  for (Clock::time_point now = k_start; now < k_start + 4s; now += frame_interval) {
    while (next_tick + tick_costs[tick % tick_costs.size()] <= now) {
      const auto cost = tick_costs[tick % tick_costs.size()];
      motion.track.record(next_tick, flying(next_tick, k_speed));
      delay.observe_tick_cost(cost);
      motion.delay = delay.value();
      next_tick += k_tick;
      ++tick;
    }
    if (motion.track.empty() || now < k_start + 1s) {
      continue;
    }
    const float x = motion.shown_at(now).eye.x();
    if (last_x.has_value()) {
      steps.push_back((x - *last_x) / (k_speed * seconds(frame_interval)));
    }
    last_x = x;
  }
  return steps;
}

TEST(MotionTrackTest, TheViewMovesByTheTimeThatPassedAtEveryFrameRate) {
  for (const auto interval : {4167us, 6944us, 10000us, 13333us, 16667us, 25000us}) {
    for (const double step : frame_steps(interval, {2ms})) {
      ASSERT_NEAR(step, 1.0, 0.02) << "a frame every " << interval.count() << " us";
    }
  }
}

TEST(MotionTrackTest, TicksThatCostMoreOrLessDoNotShakeTheView) {
  for (const auto interval : {6944us, 10000us, 16667us}) {
    for (const double step : frame_steps(interval, {1ms, 6ms, 2ms, 9ms, 1ms, 4ms})) {
      ASSERT_NEAR(step, 1.0, 0.02) << "a frame every " << interval.count() << " us";
    }
  }
}

TEST(MotionTrackTest, TheNewestTickAloneWouldHaveShakenIt) {
  // The fault this class exists for: at 100 frames a second the newest of 60 ticks
  // moves the view by a whole step in some frames and not at all in the next.
  constexpr float k_speed = 60.0F;
  double largest = 0.0;
  double smallest = 10.0;
  for (int frame = 1; frame < 100; ++frame) {
    const auto shown = [](int index) {
      const auto now = index * 10000us;
      return std::floor(seconds(now) / seconds(k_tick)) * seconds(k_tick) * k_speed;
    };
    const double step = (shown(frame) - shown(frame - 1)) / (k_speed * 0.010);
    largest = std::max(largest, step);
    smallest = std::min(smallest, step);
  }
  EXPECT_EQ(smallest, 0.0);
  EXPECT_GT(largest, 1.6);
}

TEST(MotionTrackTest, ALateTickIsCoveredForAMomentAndThenTheViewHolds) {
  MotionTrack track;
  track.record(k_start, flying(k_start, 30.0F));
  track.record(k_start + k_tick, flying(k_start + k_tick, 30.0F));

  const float coasted = track.at(k_start + k_tick + 10ms).eye.x();
  EXPECT_NEAR(coasted, flying(k_start + k_tick + 10ms, 30.0F).eye.x(), 1.0e-3F);

  const float held = track.at(k_start + k_tick + 500ms).eye.x();
  EXPECT_NEAR(held,
              flying(k_start + k_tick + MotionTrack::k_max_coast, 30.0F).eye.x(),
              1.0e-3F);
}

TEST(MotionTrackTest, ACutIsShownAtOnceAndNeverHalfway) {
  MotionTrack track;
  PresentedMotion strategic = flying(k_start, 0.0F);
  PresentedMotion shoulder = strategic;
  shoulder.eye += QVector3D(0.5F, 0.0F, 0.0F);
  track.record(k_start, strategic);
  track.record(k_start + k_tick, shoulder, true);

  EXPECT_EQ(track.at(k_start).eye, shoulder.eye);
  EXPECT_EQ(track.at(k_start + 8ms).eye, shoulder.eye);
}

TEST(MotionTrackTest, ALeapAcrossTheMapIsACut) {
  MotionTrack track;
  PresentedMotion here = flying(k_start, 0.0F);
  PresentedMotion there = here;
  there.eye += QVector3D(80.0F, 0.0F, 0.0F);
  there.target += QVector3D(80.0F, 0.0F, 0.0F);
  track.record(k_start, here);
  track.record(k_start + k_tick, there);

  EXPECT_EQ(track.at(k_start + 8ms).target, there.target);
}

TEST(MotionTrackTest, ACommanderTurnsTheShortWayRound) {
  MotionTrack track;
  PresentedMotion before = flying(k_start, 0.0F);
  before.commander = PresentedCommanderPose{.entity_id = 7, .yaw = 350.0F};
  PresentedMotion after = before;
  after.commander->yaw = 10.0F;
  track.record(k_start, before);
  track.record(k_start + 10ms, after);

  const auto halfway = track.at(k_start + 5ms);
  ASSERT_TRUE(halfway.commander.has_value());
  EXPECT_NEAR(std::remainder(halfway.commander->yaw, 360.0F), 0.0F, 1.0e-3F);
}

TEST(MotionTrackTest, ACommanderIsNotDrawnBetweenTwoMen) {
  MotionTrack track;
  PresentedMotion before = flying(k_start, 0.0F);
  before.commander = PresentedCommanderPose{.entity_id = 7, .position = {1, 0, 0}};
  PresentedMotion after = before;
  after.commander = PresentedCommanderPose{.entity_id = 8, .position = {9, 0, 0}};
  track.record(k_start, before);
  track.record(k_start + 10ms, after);

  EXPECT_EQ(track.at(k_start + 5ms).commander->position, QVector3D(9, 0, 0));
}

TEST(PresentationDelayTest, RisesAtOnceSettlesSlowlyAndStaysBounded) {
  PresentationDelay delay{k_tick};
  delay.observe_tick_cost(1ms);
  const auto quiet = delay.value();
  EXPECT_GT(quiet, k_tick + 1ms);

  delay.observe_tick_cost(8ms);
  EXPECT_GE(delay.value(), k_tick + 8ms);

  delay.observe_tick_cost(1ms);
  EXPECT_GT(delay.value(), quiet + 5ms) << "one quick tick does not undo a slow one";
  for (int tick = 0; tick < 300; ++tick) {
    delay.observe_tick_cost(1ms);
  }
  EXPECT_LT(delay.value(), quiet + 100us);

  delay.observe_tick_cost(900ms);
  EXPECT_LE(delay.value(), 2 * k_tick + 1ms)
      << "a stall must not leave the view behind";
}

TEST(PacedMotionTest, AFilmThatStepsTheClockItselfSeesTheNewestTick) {
  PacedMotion motion;
  motion.track.record(k_start, flying(k_start, 30.0F));
  motion.track.record(k_start + k_tick, flying(k_start + k_tick, 30.0F));
  EXPECT_EQ(motion.shown_at(k_start).eye, flying(k_start + k_tick, 30.0F).eye);
}

TEST(ViewportMailboxTest, TheReaderNeverSeesHalfASize) {
  ViewportMailbox mailbox;
  EXPECT_FALSE(mailbox.latest().known());

  constexpr ViewportState k_wide{.width = 1920, .height = 1022};
  constexpr ViewportState k_tall{.width = 800, .height = 1400};
  mailbox.report(k_wide.width, k_wide.height);
  std::atomic<bool> stop{false};
  std::thread writer([&] {
    while (!stop.load()) {
      mailbox.report(k_wide.width, k_wide.height);
      mailbox.report(k_tall.width, k_tall.height);
    }
  });
  bool torn = false;
  for (int read = 0; read < 200000; ++read) {
    const auto size = mailbox.latest();
    torn = torn || !(size == k_wide || size == k_tall);
  }
  stop = true;
  writer.join();
  EXPECT_FALSE(torn);
}

class BattlefieldPresenterTest : public ::testing::Test {
protected:
  BattlefieldPresenterTest() {
    m_presenter.bind({.renderer = &m_renderer, .fog = &m_fog, .rain = &m_rain});
  }

  static auto frame_at(float x) -> PresentationFrame {
    PresentationFrame frame;
    frame.has_camera = true;
    frame.camera.set_perspective(45.0F, 1920.0F / 1022.0F, 0.1F, 500.0F);
    frame.camera.look_at({x, 20.0F, 20.0F}, {x, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F});
    PresentedMotion motion{.eye = frame.camera.get_position(),
                           .target = frame.camera.get_target(),
                           .fov_degrees = 45.0F};
    frame.motion.track.record(k_start, motion);
    return frame;
  }

  void present(const PresentationFrame& frame) {
    m_presenter.present(frame,
                        {.pixel_width = 987, .pixel_height = 525, .moment = k_start});
  }

  Render::GL::Renderer m_renderer{Render::ShaderQuality::None};
  Render::GL::FogRenderer m_fog;
  Render::GL::RainRenderer m_rain;
  BattlefieldPresenter m_presenter;
};

TEST_F(BattlefieldPresenterTest, TheRendererDrawsWithThePresentersOwnCamera) {
  present(frame_at(5.0F));
  ASSERT_EQ(m_renderer.camera(), &m_presenter.camera());
  EXPECT_FLOAT_EQ(m_renderer.camera()->get_position().x(), 5.0F);
  EXPECT_FLOAT_EQ(m_renderer.camera()->get_aspect(), 1920.0F / 1022.0F)
      << "the shape of the view, however few pixels it is drawn with";
}

TEST_F(BattlefieldPresenterTest, AWholeFrameIsAppliedAndAnOlderOneIsForgotten) {
  auto frame = frame_at(0.0F);
  frame.look.commander_view = true;
  frame.look.followed_commander = 42;
  frame.look.weather = App::Core::WeatherLook{
      .enabled = true, .type = Game::Map::WeatherType::Snow, .intensity = 0.5F};
  present(frame);
  EXPECT_EQ(m_renderer.world_render_mode(), Render::GL::Renderer::WorldRenderMode::Rpg);
  EXPECT_EQ(m_renderer.rpg_camera_focus(), 42U);
  EXPECT_TRUE(m_rain.is_enabled());

  present(frame_at(0.0F));
  EXPECT_EQ(m_renderer.world_render_mode(), Render::GL::Renderer::WorldRenderMode::Rts);
  EXPECT_EQ(m_renderer.rpg_camera_focus(), 0U);
}

TEST_F(BattlefieldPresenterTest, WithoutFogOfWarNothingIsHidden) {
  auto snapshot = std::make_shared<Game::Map::VisibilityService::Snapshot>();
  snapshot->initialized = true;
  snapshot->width = 28;
  snapshot->height = 28;
  snapshot->tile_size = 1.0F;
  snapshot->cells.assign(28 * 28,
                         static_cast<std::uint8_t>(Game::Map::VisibilityState::Unseen));
  auto frame = frame_at(0.0F);
  frame.look.fog_of_war = snapshot;
  present(frame);
  EXPECT_TRUE(m_fog.is_enabled());
  EXPECT_EQ(m_fog.patch_count(), 4U);

  present(frame_at(0.0F));
  EXPECT_FALSE(m_fog.is_enabled());
}

TEST_F(BattlefieldPresenterTest, AFrameDrawnWhileTheSimulationMovesOnIsNeverMixed) {
  // The simulation's camera and the frames it publishes, against a render thread that
  // draws as fast as it can. Every picture must have the shape of the window and an eye
  // and target that belong together.
  std::shared_ptr<const PresentationFrame> published =
      std::make_shared<PresentationFrame>(frame_at(0.0F));
  std::atomic<bool> stop{false};
  std::thread simulation([&] {
    for (int tick = 1; !stop.load(); ++tick) {
      auto next =
          std::make_shared<PresentationFrame>(frame_at(static_cast<float>(tick % 97)));
      std::atomic_store_explicit(&published,
                                 std::shared_ptr<const PresentationFrame>(next),
                                 std::memory_order_release);
    }
  });
  bool wrong_shape = false;
  bool torn = false;
  for (int picture = 0; picture < 20000; ++picture) {
    const auto frame = std::atomic_load_explicit(&published, std::memory_order_acquire);
    present(*frame);
    const auto* camera = m_renderer.camera();
    wrong_shape = wrong_shape || camera->get_aspect() != 1920.0F / 1022.0F;
    torn = torn || camera->get_position().x() != camera->get_target().x();
  }
  stop = true;
  simulation.join();
  EXPECT_FALSE(wrong_shape);
  EXPECT_FALSE(torn);
}

} // namespace
