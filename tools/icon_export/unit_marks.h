#pragma once

#include <QMap>
#include <QPainterPath>
#include <QString>

// The small unit and building symbols use the same 24-unit grid as the orders.
[[nodiscard]] auto unit_marks() -> QMap<QString, QPainterPath>;
