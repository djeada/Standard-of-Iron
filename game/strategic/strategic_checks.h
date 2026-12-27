#pragma once

#include "strategic_validation.h"

namespace Game::Strategic::Validation {

// All checks inspect the same inputs and append to the caller's report.
// Only the timeline pass advances a private copy of the world.
struct Checks {
  const WorldDefinition& def;
  const ValidationContext& ctx;
  ValidationReport& report;

  void error(const QString& code,
             const QString& entity,
             const QString& message,
             const QString& related = {}) {
    report.add(Severity::Error, code, entity, message, related);
  }
  void warning(const QString& code,
               const QString& entity,
               const QString& message,
               const QString& related = {}) {
    report.add(Severity::Warning, code, entity, message, related);
  }
  void info(const QString& code,
            const QString& entity,
            const QString& message,
            const QString& related = {}) {
    report.add(Severity::Info, code, entity, message, related);
  }
};

void check_map(Checks checks);
void check_campaign(Checks checks);

} // namespace Game::Strategic::Validation
