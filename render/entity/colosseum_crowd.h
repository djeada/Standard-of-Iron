#pragma once

#include <QVector3D>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

#include "render/creature/render_request.h"
#include "render/entity/street_mood.h"

namespace Render::GL {

struct ColosseumBay;
struct DrawContext;
class ISubmitter;

namespace Colosseum {

// Where one of the public has his feet, in the metres of build_colosseum_desc. There is
// a bench behind him everywhere but in the gallery.
struct Place {
  QVector3D feet;
  int row{};
};
inline constexpr int k_gallery = 16;

[[nodiscard]] auto places(const ColosseumBay& bay) -> std::vector<Place>;

} // namespace Colosseum

// The public of the games: the people who walk the streets of the towns, in the same
// clothes. Each of them keeps his place and his looks from one frame to the next, so
// that a frame only says what he does.
class ColosseumCrowd {
public:
  void submit(const DrawContext& ctx, const ColosseumBay& bay, ISubmitter& out);
  void leave() { m_sections.clear(); }

private:
  // A clip that he repeats at his own pace.
  struct Habit {
    std::uint16_t clip{};
    float rate{};
  };
  // What the dead do to somebody who has them come up to his bench.
  struct Fright {
    // How far he is on his feet.
    float up{};
    // Where he has run to along his row, how fast he goes and how many strides it took.
    float place{};
    float speed{};
    float strides{};
    // When one of their blows struck him down.
    std::optional<float> fell;
  };
  struct Fan {
    StreetMood::Spectator temper;
    Habit quiet;
    Habit loud;
    float offset{};
    float scale{};
    bool has_bench{};
    // How far he can get along his row to either side of his place.
    float left{};
    float right{};
    Fright fright;
  };
  struct Section {
    std::vector<Fan> fans;
    std::vector<Render::Creature::CreatureRenderRequest> requests;
    // The games he came for, and what he has seen of them.
    int games{};
    std::size_t blows_seen{};
    float time{};
    // Somebody here has left his place.
    bool disturbed{};
  };
  static auto take_seats(const DrawContext& ctx, const ColosseumBay& bay) -> Section;
  static void act(const Fan& fan,
                  const StreetMood& mood,
                  float applause,
                  float time,
                  Render::Creature::CreatureRenderRequest& request);

  // Brings the section up to this moment of a panic.
  static void
  frighten(Section& stand, const QVector3D& along, const StreetMood& mood, float time);
  static void run_for_it(const Fan& fan,
                         float time,
                         Render::Creature::CreatureRenderRequest& request);

  std::unordered_map<std::uint64_t, Section> m_sections;
};

} // namespace Render::GL
