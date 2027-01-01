#pragma once

namespace Game::Systems {

class EvacuationQuery {
public:
  EvacuationQuery() = default;
  EvacuationQuery(const EvacuationQuery&) = default;
  EvacuationQuery(EvacuationQuery&&) = default;
  auto operator=(const EvacuationQuery&) -> EvacuationQuery& = default;
  auto operator=(EvacuationQuery&&) -> EvacuationQuery& = default;
  virtual ~EvacuationQuery() = default;
  [[nodiscard]] virtual auto gate_stands() const -> bool = 0;
  [[nodiscard]] virtual auto civilian_count() const -> int = 0;
  [[nodiscard]] virtual auto safe_count() const -> int = 0;
  [[nodiscard]] virtual auto bonus() const -> int = 0;
};

} // namespace Game::Systems
