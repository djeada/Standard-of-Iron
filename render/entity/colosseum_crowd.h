#pragma once

#include <QVector3D>

#include <cstdint>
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
  struct Fan {
    StreetMood::Spectator temper;
    Habit quiet;
    Habit loud;
    float offset{};
    float scale{};
    bool has_bench{};
  };
  struct Section {
    std::vector<Fan> fans;
    std::vector<Render::Creature::CreatureRenderRequest> requests;
  };
  static auto take_seats(const DrawContext& ctx, const ColosseumBay& bay) -> Section;
  static void act(const Fan& fan,
                  const StreetMood& mood,
                  float applause,
                  float time,
                  Render::Creature::CreatureRenderRequest& request);

  std::unordered_map<std::uint64_t, Section> m_sections;
};

} // namespace Render::GL
