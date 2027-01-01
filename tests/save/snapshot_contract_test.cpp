#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "game/save/snapshot_contract.h"
#include "game/systems/persistence/save_format.h"

namespace {

using Game::Save::FieldClass;

auto find_repo_root() -> std::filesystem::path {
  auto path = std::filesystem::current_path();
  for (int i = 0; i < 8; ++i) {
    if (std::filesystem::exists(path / "game" / "core" / "component.h")) {
      return path;
    }
    path = path.parent_path();
  }
  return std::filesystem::current_path();
}

auto read_text(const std::filesystem::path& path) -> std::string {
  std::ifstream stream(path);
  std::ostringstream buffer;
  buffer << stream.rdbuf();
  return buffer.str();
}

auto component_headers() -> std::vector<std::filesystem::path> {
  const auto core = find_repo_root() / "game" / "core";
  std::vector<std::filesystem::path> headers;
  for (const char* name : {"component_core.h",
                           "component_combat.h",
                           "component_structures.h",
                           "component_commander.h",
                           "commander_climb.h",
                           "commander_ride.h",
                           "duellist.h",
                           "arena_entrant.h",
                           "scrambler.h",
                           "rampager.h",
                           "own_strength.h",
                           "vessel.h",
                           "component_gameplay.h",
                           "component_economy.h",
                           "component_presentation.h"}) {
    headers.push_back(core / name);
  }
  return headers;
}

auto declared_components() -> std::set<std::string> {
  const std::regex pattern(R"(^(?:class|struct) ([A-Za-z0-9_]+Component) \{)",
                           std::regex::multiline);

  std::set<std::string> names;
  for (const auto& header : component_headers()) {
    const auto source = read_text(header);
    for (auto it = std::sregex_iterator(source.begin(), source.end(), pattern);
         it != std::sregex_iterator();
         ++it) {
      names.insert((*it)[1].str());
    }
  }
  return names;
}

enum class ComponentAccess {
  ThroughTheEntity,
  // Also straight from the registry, as the entity-access budget asks newer
  // codecs to.
  ThroughTheEntityOrRegistry
};

auto serialized_components(ComponentAccess access = ComponentAccess::ThroughTheEntity)
    -> std::set<std::string> {
  std::string source;
  for (const auto& entry :
       std::filesystem::directory_iterator(find_repo_root() / "game" / "save")) {
    const auto name = entry.path().filename().string();
    if (name == "component_checkpoint_codec.cpp") {
      continue;
    }
    if (name == "serialization.cpp" ||
        (name.starts_with("component_") && name.ends_with("_codec.cpp"))) {
      source += read_text(entry.path());
    }
  }
  const std::regex pattern(
      access == ComponentAccess::ThroughTheEntity
          ? R"((?:\bcomponent|get_component|add_component)<([A-Za-z0-9_]+)>)"
          : R"((?:\bcomponent|get_component|add_component|try_get|emplace)<(?:const\s+)?([A-Za-z0-9_]+)>)");

  std::set<std::string> names;
  for (auto it = std::sregex_iterator(source.begin(), source.end(), pattern);
       it != std::sregex_iterator();
       ++it) {
    names.insert((*it)[1].str());
  }
  return names;
}

auto contract_components() -> std::set<std::string> {
  std::set<std::string> names;
  for (const auto& spec : Game::Save::fields()) {
    const std::string name = spec.name;
    if (name.find('.') == std::string::npos) {
      names.insert(name);
    }
  }
  return names;
}

TEST(SnapshotContractTest, EveryComponentIsClassified) {

  const auto declared = declared_components();
  ASSERT_FALSE(declared.empty()) << "the component headers could not be scanned";

  const auto classified = contract_components();
  for (const auto& name : declared) {
    EXPECT_TRUE(classified.contains(name))
        << name
        << " is not in the snapshot contract. Add it to game/save/"
           "snapshot_contract.cpp and say whether it is authoritative-serialized, "
           "derived-rebuilt or presentation-only.";
  }
}

TEST(SnapshotContractTest, ContractDoesNotNameComponentsThatNoLongerExist) {
  const auto declared = declared_components();
  ASSERT_FALSE(declared.empty());

  for (const auto& name : contract_components()) {
    EXPECT_TRUE(declared.contains(name))
        << name << " is classified in the contract but no longer exists.";
  }
}

TEST(SnapshotContractTest, AuthoritativeComponentsAreActuallySerialized) {
  const auto serialized =
      serialized_components(ComponentAccess::ThroughTheEntityOrRegistry);
  ASSERT_FALSE(serialized.empty()) << "serialization.cpp could not be scanned";

  for (const auto& spec : Game::Save::fields()) {
    if (spec.classification != FieldClass::AuthoritativeSerialized) {
      continue;
    }
    const std::string name = spec.name;
    if (name.find('.') != std::string::npos) {
      continue;
    }
    EXPECT_TRUE(serialized.contains(name))
        << name
        << " is declared authoritative-serialized but the world serializer "
           "never touches it, so it is silently lost on save.";
  }
}

TEST(SnapshotContractTest, DerivedAndPresentationStateIsNeverWrittenToASave) {

  const auto serialized = serialized_components();
  ASSERT_FALSE(serialized.empty());

  for (const auto& spec : Game::Save::fields()) {
    const std::string name = spec.name;
    if (name.find('.') != std::string::npos) {
      continue;
    }
    if (spec.classification == FieldClass::AuthoritativeSerialized) {
      continue;
    }

    if (name == "ConstructionPreviewComponent") {
      continue;
    }
    EXPECT_FALSE(serialized.contains(name))
        << name << " is " << Game::Save::field_class_name(spec.classification)
        << " but the world serializer writes it.";
  }
}

TEST(SnapshotContractTest, SessionStoresAreAllAccountedFor) {

  for (const char* store : {"session.world",
                            "session.terrain",
                            "session.owners",
                            "session.economy",
                            "session.nations",
                            "session.stats",
                            "session.clock",
                            "session.rng",
                            "session.visibility",
                            "session.troop_counts",
                            "session.building_collision",
                            "session.commands"}) {
    EXPECT_NE(Game::Save::find(store), nullptr) << store << " is unclassified";
  }
}

TEST(SnapshotContractTest, TheSaveLayerRecordsTheContractsSnapshotVersion) {
  EXPECT_EQ(Game::Systems::Save::k_snapshot_version, Game::Save::k_snapshot_version);
}

TEST(SnapshotContractTest, TheDatabaseSchemaVersionIsNotTheSnapshotVersion) {
  Game::Systems::Save::Record record;
  EXPECT_EQ(record.snapshot_version, Game::Save::k_snapshot_version)
      << "a new save must be stamped with the snapshot version it was written by";
  EXPECT_GT(Game::Systems::Save::k_database_schema_version, 0);
}

TEST(SnapshotContractTest, EveryEntryExplainsItself) {
  for (const auto& spec : Game::Save::fields()) {
    ASSERT_NE(spec.rationale, nullptr) << spec.name;
    EXPECT_GT(std::string(spec.rationale).size(), 10U)
        << spec.name << " needs a rationale someone can act on";
  }
}

} // namespace

namespace {

auto snapshot_copy_list(const std::string& function_name) -> std::vector<std::string> {
  const auto source =
      read_text(find_repo_root() / "game" / "core" / "world_render_snapshot.cpp");
  auto start = source.find("void " + function_name + "(");
  if (start == std::string::npos) {
    start = source.find("auto " + function_name + "(");
  }
  if (start == std::string::npos) {
    return {};
  }
  const auto end = source.find("\n}\n", start);
  const std::string body = source.substr(start, end - start);
  const std::regex pattern(
      R"(copy(?:_revisioned)?_snapshot_component<([A-Za-z0-9_]+)>)");
  std::vector<std::string> names;
  for (auto it = std::sregex_iterator(body.begin(), body.end(), pattern);
       it != std::sregex_iterator();
       ++it) {
    names.push_back((*it)[1].str());
  }
  return names;
}

} // namespace

TEST(SnapshotContractTest, RenderSnapshotSplitMatchesTheContract) {
  const auto authoritative =
      snapshot_copy_list("copy_authoritative_snapshot_components");
  const auto presentation = snapshot_copy_list("copy_presentation_snapshot_components");
  ASSERT_FALSE(authoritative.empty()) << "world.cpp could not be scanned";
  ASSERT_FALSE(presentation.empty()) << "world.cpp could not be scanned";

  std::set<std::string> seen;
  for (const auto& name : authoritative) {
    EXPECT_TRUE(seen.insert(name).second) << name << " is copied twice";
    const auto* spec = Game::Save::find(name.c_str());
    ASSERT_NE(spec, nullptr) << name << " is not in the snapshot contract";
    EXPECT_NE(spec->classification, FieldClass::PresentationOnly)
        << name
        << " is presentation-only in the contract but is copied as authoritative "
           "state; move it to copy_presentation_snapshot_components";
  }
  for (const auto& name : presentation) {
    EXPECT_TRUE(seen.insert(name).second) << name << " is copied twice";
    const auto* spec = Game::Save::find(name.c_str());
    ASSERT_NE(spec, nullptr) << name << " is not in the snapshot contract";
    EXPECT_EQ(spec->classification, FieldClass::PresentationOnly)
        << name
        << " is authoritative in the contract but is copied as presentation "
           "state; move it to copy_authoritative_snapshot_components";
  }
}
