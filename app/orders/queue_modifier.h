#pragma once

#include <QGuiApplication>

namespace App::Orders {

// Shift on a ground order joins it to the end of the troops' march instead of
// replacing it.
[[nodiscard]] inline auto queue_modifier_held() -> bool {
  return (QGuiApplication::keyboardModifiers() & Qt::ShiftModifier) != 0;
}

} // namespace App::Orders
