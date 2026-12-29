#pragma once

#include <QVector4D>

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

#include "render/frame/vessel_wake.h"

namespace Render::GL::BackendPipelines {

// Water remembers a blade's last wet position while the rower recovers. Keep those
// four small ripples in world space so turning the boat cannot pull them round.
class WaterWakes {
public:
  [[nodiscard]] auto update(std::span<const VesselWake> wakes,
                            float time) -> std::span<const QVector4D> {
    constexpr float k_lifetime = 0.62F;
    std::size_t used = 0;
    wakes = wakes.first(std::min(wakes.size(), m_contacts.size()));
    for (std::size_t i = 0; i < wakes.size(); ++i) {
      auto const& wake = wakes[i];
      auto& previous = m_contacts[i];
      if (previous.owner != wake.owner) {
        previous = {};
        previous.owner = wake.owner;
      }
      m_data[used++] = wake.hull;
      m_data[used++] = wake.shape;
      for (std::size_t j = 0; j < wake.blades.size(); ++j) {
        auto& last = previous.blades[j];
        auto const& blade = wake.blades[j];
        float age = (time - last.w()) / k_lifetime;
        if (age < 0.0F || age >= 1.0F) {
          last = {};
          age = 0.0F;
        }
        if (blade.z() > 0.0F) {
          // Carry a little of the churn through the last shallow part of the pull.
          float const power = std::max(blade.z(), last.z() * (1.0F - age));
          last = {blade.x(), blade.y(), power, time};
          age = 0.0F;
        }
        m_data[used++] = {last.x(), last.y(), last.z(), age};
      }
    }
    for (std::size_t i = wakes.size(); i < m_contacts.size(); ++i) {
      m_contacts[i] = {};
    }
    return {m_data.data(), used};
  }

private:
  // Two vectors describe a hull, then one per blade. See river.frag.
  std::array<QVector4D, VesselWake::k_limit * (2 + VesselWake::k_blades)> m_data{};
  std::array<VesselWake, VesselWake::k_limit> m_contacts{};
};

} // namespace Render::GL::BackendPipelines
