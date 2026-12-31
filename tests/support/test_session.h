#pragma once

#include <gtest/gtest.h>

#include "animation/bpat/bpat_registry.h"
#include "game/session/session_context.h"
#include "tests/support/bpat_assets.h"

namespace TestSupport {

// Each binary chooses its Qt application and settings before entering the session.
inline auto run_session_tests(int& argc, char** argv) -> int {
  auto const root = TestAssets::find_species_dir();
  if (!root.empty()) {
    Render::Creature::Bpat::BpatRegistry::instance().load_all(root);
  }

  Game::Session::SessionContext session;
  Game::Session::ScopedSession const active_session(session);
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}

} // namespace TestSupport
