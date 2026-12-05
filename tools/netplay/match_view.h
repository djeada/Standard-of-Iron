#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace Game::Session {
class SessionContext;
}

// What one seat of a headless match can see and order, in plain JSON. Nothing
// here reports what a player at that seat could not see on screen.
namespace Netplay {

class MatchView {
public:
  MatchView(Game::Session::SessionContext& session, int owner);

  [[nodiscard]] auto resources() const -> QJsonObject;
  [[nodiscard]] auto units(const QString& side) const -> QJsonObject;
  [[nodiscard]] auto buildings(const QString& side) const -> QJsonObject;
  [[nodiscard]] auto roster(const QString& building) const -> QJsonObject;

  // Runs one order such as `move all 10 -4`. Replies say what was sent; a rule
  // the simulation enforces later shows up in the rejections.
  [[nodiscard]] auto order(const QStringList& words) -> QJsonObject;

  // Summed health of everything this seat owns, and how much of it there is.
  struct Strength {
    long long health = 0;
    int count = 0;
  };
  [[nodiscard]] auto strength() const -> Strength;

private:
  Game::Session::SessionContext& m_session;
  int m_owner = 0;
};

} // namespace Netplay
