#pragma once

#include <QVector3D>

#include <vector>

namespace Render::GL {

struct StoneImpactEffect {
  QVector3D position;
  QVector3D color{0.75F, 0.65F, 0.45F};
  float start_time{0.0F};
  float duration{5.0F};
  float radius{6.0F};
  float intensity{1.5F};
};

// Ground impacts (an elephant's stomp) that keep showing for a while after the
// hit. The renderer that draws them owns the list and stamps each impact with its
// own animation clock, so a second renderer or a restarted clock never inherits
// another world's impacts.
class StoneImpactLog {
public:
  void add(const StoneImpactEffect& effect) { m_impacts.push_back(effect); }

  // Drops impacts that have run their course, and any stamped by a clock that has
  // since been restarted.
  void expire(float current_time) {
    std::erase_if(m_impacts, [current_time](const StoneImpactEffect& impact) {
      float const age = current_time - impact.start_time;
      return age < 0.0F || age > impact.duration;
    });
  }

  [[nodiscard]] auto impacts() const noexcept -> const std::vector<StoneImpactEffect>& {
    return m_impacts;
  }
  void clear() noexcept { m_impacts.clear(); }

private:
  std::vector<StoneImpactEffect> m_impacts;
};

} // namespace Render::GL
