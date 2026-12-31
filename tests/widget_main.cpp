#include <QApplication>

#include "tests/support/test_session.h"

auto main(int argc, char** argv) -> int {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  return TestSupport::run_session_tests(argc, argv);
}
