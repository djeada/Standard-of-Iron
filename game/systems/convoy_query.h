#pragma once

namespace Game::Systems {

class ConvoyQuery {
public:
  ConvoyQuery() = default;
  ConvoyQuery(const ConvoyQuery&) = default;
  ConvoyQuery(ConvoyQuery&&) = default;
  auto operator=(const ConvoyQuery&) -> ConvoyQuery& = default;
  auto operator=(ConvoyQuery&&) -> ConvoyQuery& = default;
  virtual ~ConvoyQuery() = default;
  [[nodiscard]] virtual auto delivered_wagons() const -> int = 0;
  [[nodiscard]] virtual auto available_wagons() const -> int = 0;
};

} // namespace Game::Systems
