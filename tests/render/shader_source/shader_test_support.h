#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace TestSupport::Shaders {

auto find_repo_root() -> std::filesystem::path;

auto read_text(const std::filesystem::path& path) -> std::string;

auto inline_shader_includes(const std::filesystem::path& shader_dir,
                            const std::string& source,
                            std::vector<std::string>& already_included) -> std::string;

auto read_shader_with_includes(const std::filesystem::path& repo_root,
                               const std::string& name) -> std::string;

auto collapse_whitespace(const std::string& text) -> std::string;

auto parse_glsl_float(const std::string& text) -> float;

} // namespace TestSupport::Shaders
