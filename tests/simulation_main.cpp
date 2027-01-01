#include <QCoreApplication>

#include "tests/support/test_session.h"

auto main(int argc, char** argv) -> int {
  QCoreApplication app(argc, argv);
  return TestSupport::run_session_tests(argc, argv);
}
