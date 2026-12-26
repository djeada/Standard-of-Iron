#pragma once

#include <QPointF>
#include <QVector3D>

#include <cstdint>
#include <optional>

#include "app/input/cursor_mode.h"

namespace Engine::Core {
class Entity;
class World;
} // namespace Engine::Core

namespace App::Core {

struct ClientContext;
class ClientHost;

// The cursor is the placement state. The preview only records the last hit,
// so moving over the sky doesn't discard a valid ground position.
class RallyPlacement {
public:
  RallyPlacement(const ClientContext& context, ClientHost& host)
      : m_context(context)
      , m_host(host) {}

  [[nodiscard]] auto preview() const -> const std::optional<QVector3D>& {
    return m_preview;
  }
  [[nodiscard]] auto placing_flag() const -> bool;
  void clear() { m_preview.reset(); }
  void update_preview(QPointF screen);

  enum class FlagResult : std::uint8_t {
    NoChange,
    InvalidCommander,
    Submitted,
  };

  [[nodiscard]] static auto can_start(const Engine::Core::Entity& commander) -> bool;
  void begin_flag();
  [[nodiscard]] auto confirm_flag(Engine::Core::Entity* commander,
                                  QPointF screen) -> FlagResult;
  [[nodiscard]] static auto rally_at_feet(Engine::Core::World& world,
                                          Engine::Core::Entity& commander,
                                          int owner) -> bool;
  void cancel_flag();

  void begin_barracks();
  void confirm_barracks(QPointF screen);
  void cancel_barracks();
  void seed_from_selection();

private:
  [[nodiscard]] auto mode() const -> CursorMode;
  void cancel(CursorMode expected);
  void preview_flag(QPointF screen);

  const ClientContext& m_context;
  ClientHost& m_host;
  std::optional<QVector3D> m_preview;
};

} // namespace App::Core
