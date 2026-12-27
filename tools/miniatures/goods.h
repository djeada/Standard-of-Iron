#pragma once

#include <QString>

#include "game/systems/nation_id.h"

namespace Render::GL {
class ISubmitter;
} // namespace Render::GL

namespace Miniatures {

inline constexpr int k_most_goods = 9;

// A pile of one kind of goods: gold, food, wood, stone or iron. The pile is the gauge,
// so each count from one to k_most_goods adds one thing and moves none of the others.
auto pile_goods(Render::GL::ISubmitter& out, const QString& kind, int count) -> bool;

// A raft of logs with its pole, on which somebody can stand.
void float_raft(Render::GL::ISubmitter& out);

// The stone in front of a man who pushes to the right.
void roll_boulder(Render::GL::ISubmitter& out);

// What a commander has of breath, and of his guard.
void set_down_jug(Render::GL::ISubmitter& out, bool empty);
void stand_shield(Render::GL::ISubmitter& out, Game::Systems::NationID nation);

} // namespace Miniatures
