

#include <QByteArray>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <filesystem>
#include <gtest/gtest.h>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

auto find_repo_root() -> fs::path {
  fs::path current = fs::current_path();
  for (int depth = 0; depth < 8; ++depth) {
    if (fs::exists(current / "CMakeLists.txt") && fs::exists(current / "scripts") &&
        fs::exists(current / "game")) {
      return current;
    }
    if (!current.has_parent_path()) {
      break;
    }
    current = current.parent_path();
  }
  return fs::current_path();
}

auto read_text(const fs::path& path) -> QString {
  QFile file(QString::fromStdString(path.string()));
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return {};
  }
  return QString::fromUtf8(file.readAll());
}

auto module_rules(const fs::path& root) -> QJsonObject {
  QFile file(QString::fromStdString((root / "scripts" / "module_rules.json").string()));
  if (!file.open(QIODevice::ReadOnly)) {
    return {};
  }
  QJsonParseError error{};
  const auto document = QJsonDocument::fromJson(file.readAll(), &error);
  EXPECT_EQ(error.error, QJsonParseError::NoError)
      << "scripts/module_rules.json is not valid JSON: "
      << error.errorString().toStdString();
  return document.object();
}

auto declared_libraries(const QString& lists) -> std::set<QString> {
  std::set<QString> names;
  static const QRegularExpression pattern(
      R"(add_library\(\s*(\w+)\s+(?:STATIC|OBJECT|SHARED)\b)");
  auto it = pattern.globalMatch(lists);
  while (it.hasNext()) {
    names.insert(it.next().captured(1));
  }
  return names;
}

auto shell_array(const QString& script, const QString& name) -> QStringList {

  const QString text = QStringLiteral("\n") + script;
  const QString opener = QStringLiteral("\n") + name + QStringLiteral("=(");
  const auto start = text.indexOf(opener);
  if (start < 0) {
    return {};
  }
  const auto end = text.indexOf(u')', start);
  if (end < 0) {
    return {};
  }
  const auto from = start + opener.size();
  QStringList suites;
  for (const auto& token : text.mid(from, end - from)
                               .split(QRegularExpression("\\s+"), Qt::SkipEmptyParts)) {
    suites.push_back(token.trimmed());
  }
  return suites;
}

auto shell_suite_list(const QString& script) -> QStringList {
  auto suites = shell_array(script, "suites");
  if (suites.isEmpty()) {
    return {};
  }
  suites += shell_array(script, "soak_suites");
  suites.sort();
  return suites;
}

auto cmake_suite_list(const QString& lists) -> QStringList {
  const auto start = lists.indexOf("soi_test_binaries\n");
  if (start < 0) {
    return {};
  }
  const auto end = lists.indexOf(")", start);
  if (end < 0) {
    return {};
  }
  const auto body = lists.mid(start, end - start);
  QStringList suites;
  for (const auto& token : body.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts)) {
    if (token.endsWith("_tests")) {
      suites.push_back(token);
    }
  }
  suites.sort();
  return suites;
}

} // namespace

TEST(ModuleBoundaries, EveryModuleNamesNeighboursThatExist) {
  const auto root = find_repo_root();
  const auto rules = module_rules(root);
  ASSERT_FALSE(rules.isEmpty()) << "scripts/module_rules.json not found from " << root;

  const auto modules = rules.value("modules").toObject();
  ASSERT_FALSE(modules.isEmpty());

  const auto names = modules.keys();
  for (const auto& name : names) {
    const auto spec = modules.value(name).toObject();
    const auto claims =
        spec.value("paths").toArray().size() + spec.value("files").toArray().size();
    EXPECT_GT(claims, 0) << "module " << name.toStdString() << " claims no files";

    for (const auto entry : spec.value("may_use").toArray()) {
      const auto neighbour = entry.toString();
      EXPECT_TRUE(names.contains(neighbour))
          << "module " << name.toStdString() << " may_use names "
          << neighbour.toStdString() << ", which is not a module";
      EXPECT_NE(neighbour, name)
          << "module " << name.toStdString() << " lists itself in may_use";
    }
  }
}

TEST(ModuleBoundaries, EveryModuleIsBackedByACmakeTargetTheLinkerEnforces) {
  const auto root = find_repo_root();
  const auto rules = module_rules(root);
  ASSERT_FALSE(rules.isEmpty());

  const auto lists = read_text(root / "game" / "CMakeLists.txt") +
                     read_text(root / "game" / "audio" / "CMakeLists.txt");
  ASSERT_FALSE(lists.isEmpty());
  const auto libraries = declared_libraries(lists);
  ASSERT_FALSE(libraries.empty())
      << "could not parse add_library() in game/CMakeLists.txt";

  const auto modules = rules.value("modules").toObject();
  for (const auto& name : modules.keys()) {
    const auto targets = modules.value(name).toObject().value("targets").toArray();
    EXPECT_FALSE(targets.isEmpty())
        << "module " << name.toStdString()
        << " names no CMake target. Every module is shipped by a static library so "
           "that a wrong-way edge is a link error, not just a script finding.";
    for (const auto target : targets) {
      EXPECT_TRUE(libraries.count(target.toString()) > 0)
          << "module " << name.toStdString() << " says it is built into "
          << target.toString().toStdString()
          << ", which neither game/CMakeLists.txt nor game/audio/CMakeLists.txt "
             "declares.";
    }
  }
}

TEST(ModuleBoundaries, NoWrongWayEdgeIsToleratedAnyMore) {
  const auto root = find_repo_root();
  const auto rules = module_rules(root);
  ASSERT_FALSE(rules.isEmpty());

  EXPECT_FALSE(rules.contains("baseline"))
      << "scripts/module_rules.json has grown a baseline again. Fix the edge.";
}

TEST(ModuleBoundaries, TestBinariesLinkProductionCodeRatherThanRecompilingIt) {
  const auto root = find_repo_root();

  std::vector<std::pair<std::string, QString>> files;
  files.emplace_back("tests/CMakeLists.txt",
                     read_text(root / "tests" / "CMakeLists.txt"));
  ASSERT_FALSE(files.front().second.isEmpty());
  std::vector<std::filesystem::path> suites;
  for (const auto& entry :
       std::filesystem::directory_iterator(root / "tests" / "suites")) {
    if (entry.path().extension() == ".cmake") {
      suites.push_back(entry.path());
    }
  }
  std::sort(suites.begin(), suites.end());
  ASSERT_FALSE(suites.empty()) << "tests/suites/*.cmake not found from " << root;
  for (const auto& suite : suites) {
    files.emplace_back("tests/suites/" + suite.filename().string(), read_text(suite));
  }

  std::vector<std::string> offenders;
  for (const auto& [file_name, lists] : files) {
    const auto lines = lists.split('\n');
    for (int index = 0; index < lines.size(); ++index) {
      auto line = lines.at(index).trimmed();
      if (line.startsWith('#') || !line.endsWith(".cpp")) {
        continue;
      }

      if (line.contains("${CMAKE_SOURCE_DIR}") || line.startsWith("../")) {
        offenders.push_back(QString("%1:%2: %3")
                                .arg(QString::fromStdString(file_name))
                                .arg(index + 1)
                                .arg(line)
                                .toStdString());
      }
    }
  }

  EXPECT_TRUE(offenders.empty())
      << "a test binary compiles a production source instead of linking the "
         "target that ships it. A separately compiled copy can pass while the "
         "object the game ships is broken:\n  "
      << [&] {
           std::string joined;
           for (const auto& entry : offenders) {
             joined += entry + "\n  ";
           }
           return joined;
         }();
}

TEST(ModuleBoundaries, EachGoogleTestSourceHasOneDefaultSuite) {
  const auto dir = find_repo_root() / "tests";
  const auto suites = cmake_suite_list(read_text(dir / "CMakeLists.txt"));
  ASSERT_FALSE(suites.isEmpty());

  // Count only the binaries run by default. The standalone model targets
  // intentionally reuse two of the render suite's sources.
  std::map<QString, QStringList> owners;
  const QRegularExpression separators(R"(["\s()]+)");
  for (const auto& suite : suites) {
    const auto lists = read_text(dir / "suites" / (suite.toStdString() + ".cmake"));
    ASSERT_FALSE(lists.isEmpty()) << suite.toStdString();
    for (const auto& line : lists.split('\n')) {
      const auto code = line.section('#', 0, 0);
      for (const auto& path : code.split(separators, Qt::SkipEmptyParts)) {
        if (path.endsWith("_test.cpp")) {
          owners[path].push_back(suite);
        }
      }
    }
  }

  for (const auto& entry : fs::recursive_directory_iterator(dir)) {
    const auto path =
        QString::fromStdString(entry.path().lexically_relative(dir).generic_string());
    // The QML driver uses QtQuickTest and has its own optional target.
    if (!path.endsWith("_test.cpp") || path == "ui/design_system_qml_test.cpp") {
      continue;
    }
    const auto& matches = owners[path];
    EXPECT_EQ(matches.size(), 1)
        << path.toStdString() << " must appear in one default suite. Found ["
        << matches.join(", ").toStdString() << "]";
  }
}

TEST(ModuleBoundaries, TheSuiteListsCiRunsAndCmakeBuildsAgree) {
  const auto root = find_repo_root();
  const auto script = read_text(root / "scripts" / "run-tests.sh");
  const auto lists = read_text(root / "tests" / "CMakeLists.txt");
  ASSERT_FALSE(script.isEmpty());
  ASSERT_FALSE(lists.isEmpty());

  const auto from_shell = shell_suite_list(script);
  const auto from_cmake = cmake_suite_list(lists);

  ASSERT_FALSE(from_shell.isEmpty())
      << "could not parse the suites=() and soak_suites=() arrays in run-tests.sh";
  ASSERT_FALSE(from_cmake.isEmpty())
      << "could not parse soi_test_binaries in tests/CMakeLists.txt";

  EXPECT_EQ(from_shell, from_cmake)
      << "scripts/run-tests.sh and soi_test_binaries disagree about which suites "
         "exist. A binary the build produces but the script never runs is a suite "
         "nobody is checking.\n  run-tests.sh: "
      << from_shell.join(", ").toStdString()
      << "\n  CMake:       " << from_cmake.join(", ").toStdString();
}
