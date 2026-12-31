#include "tests/render/shader_source/shader_test_support.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <locale>
#include <sstream>

namespace TestSupport::Shaders {

auto find_repo_root() -> std::filesystem::path {
  auto has_repo_markers = [](const std::filesystem::path& path) {
    return std::filesystem::exists(path / "CMakeLists.txt") &&
           std::filesystem::exists(path / "assets" / "shaders" / "combat_dust.frag") &&
           std::filesystem::exists(path / "render" / "backend" /
                                   "combat_dust_pipeline.cpp");
  };

  auto path = std::filesystem::path(__FILE__).parent_path();
  while (!path.empty()) {
    if (has_repo_markers(path)) {
      return path;
    }
    const auto parent = path.parent_path();
    if (parent == path) {
      break;
    }
    path = parent;
  }
  return std::filesystem::current_path();
}

auto read_text(const std::filesystem::path& path) -> std::string {
  std::ifstream input(path);
  if (!input.is_open()) {
    return {};
  }
  std::ostringstream buffer;
  buffer << input.rdbuf();
  return buffer.str();
}

auto inline_shader_includes(const std::filesystem::path& shader_dir,
                            const std::string& source,
                            std::vector<std::string>& already_included) -> std::string {
  std::istringstream input(source);
  std::string line;
  std::string resolved;
  while (std::getline(input, line)) {
    const auto include_at = line.find("#include \"");
    if (include_at != std::string::npos) {
      const auto start = line.find('"', include_at);
      const auto end = line.find('"', start + 1);
      if (start != std::string::npos && end != std::string::npos) {
        const std::string included = line.substr(start + 1, end - start - 1);
        if (std::find(already_included.begin(), already_included.end(), included) !=
            already_included.end()) {
          continue;
        }
        already_included.push_back(included);
        resolved += inline_shader_includes(
            shader_dir, read_text(shader_dir / "include" / included), already_included);
        resolved += '\n';
        continue;
      }
    }
    resolved += line;
    resolved += '\n';
  }
  return resolved;
}

auto read_shader_with_includes(const std::filesystem::path& repo_root,
                               const std::string& name) -> std::string {
  const auto shader_dir = repo_root / "assets" / "shaders";
  std::vector<std::string> already_included;
  return inline_shader_includes(
      shader_dir, read_text(shader_dir / name), already_included);
}

auto collapse_whitespace(const std::string& text) -> std::string {
  std::string collapsed;
  collapsed.reserve(text.size());
  bool in_space = false;
  for (const char character : text) {
    if (std::isspace(static_cast<unsigned char>(character)) != 0) {
      in_space = true;
      continue;
    }
    if (in_space && !collapsed.empty()) {
      collapsed.push_back(' ');
    }
    in_space = false;
    collapsed.push_back(character);
  }
  return collapsed;
}

auto parse_glsl_float(const std::string& text) -> float {
  std::istringstream stream(text);
  stream.imbue(std::locale::classic());
  float value = 0.0F;
  stream >> value;
  return value;
}

} // namespace TestSupport::Shaders
