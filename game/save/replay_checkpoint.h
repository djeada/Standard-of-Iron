#pragma once

#include <QByteArray>
#include <QJsonObject>

#include <cstdint>
#include <functional>
#include <optional>

namespace Game::Session {
class SessionContext;
}

namespace Game::Save {

[[nodiscard]] auto
capture_replay_checkpoint(Game::Session::SessionContext& session,
                          const QJsonObject& runtime = {}) -> QByteArray;

[[nodiscard]] auto restore_replay_checkpoint(
    Game::Session::SessionContext& session,
    const QByteArray& snapshot,
    const std::function<void(const QJsonObject&)>& restore_runtime = {}) -> bool;

[[nodiscard]] auto
seek_replay(Game::Session::SessionContext& session,
            std::uint64_t target_tick,
            const std::function<void(float)>& per_tick = {},
            const std::function<void(const QJsonObject&)>& restore_runtime = {})
    -> std::optional<std::uint64_t>;

} // namespace Game::Save
