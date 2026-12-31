#include <QApplication>
#include <QSettings>
#include <QTemporaryDir>

#include "tests/support/test_session.h"

int main(int argc, char** argv) {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);

  QTemporaryDir settings_sandbox;
  if (!settings_sandbox.isValid()) {
    qCritical("could not create a throwaway settings profile for the tests");
    return 1;
  }
  QSettings::setPath(
      QSettings::IniFormat, QSettings::UserScope, settings_sandbox.path());

  return TestSupport::run_session_tests(argc, argv);
}
