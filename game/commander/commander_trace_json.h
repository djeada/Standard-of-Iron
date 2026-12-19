#pragma once

#include <QJsonObject>

namespace Game::Commander {

struct CommanderPresentationTrace;

// Shared by Arena scenario reports and the production film recorder.
[[nodiscard]] auto
commander_trace_json(const CommanderPresentationTrace& trace) -> QJsonObject;

} // namespace Game::Commander
