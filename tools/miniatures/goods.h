#pragma once

#include <QString>

namespace Render::GL {
class ISubmitter;
} // namespace Render::GL

namespace Miniatures {

inline constexpr int k_most_goods = 9;

// A pile of one kind of goods: gold, food, wood, stone or iron. The pile is the gauge,
// so each count from one to k_most_goods adds one thing and moves none of the others.
auto pile_goods(Render::GL::ISubmitter& out, const QString& kind, int count) -> bool;

// The stone in front of a man who pushes to the right.
// A raft of logs with its pole, on which somebody can stand.
void float_raft(Render::GL::ISubmitter& out);

void roll_boulder(Render::GL::ISubmitter& out);

} // namespace Miniatures
