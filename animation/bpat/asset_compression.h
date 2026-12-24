#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace Render::Creature::Bpat {

inline constexpr int k_asset_compression_level = 19;

[[nodiscard]] auto is_zstd_frame(const std::uint8_t* data, std::size_t size) -> bool;

auto read_asset_file(const std::string& path,
                     std::vector<std::uint8_t>& out,
                     std::string& error) -> bool;

auto decode_asset_bytes(std::vector<std::uint8_t> bytes,
                        std::vector<std::uint8_t>& out,
                        std::string& error) -> bool;

// One zstd frame made from `bytes`, or nothing when that failed.
[[nodiscard]] auto
compress_asset(std::string_view bytes, int level, std::string& error) -> std::string;

// A frame back into the `size` bytes it was made from.
auto decompress_asset(std::string_view frame,
                      void* out,
                      std::size_t size,
                      std::string& error) -> bool;

auto write_compressed_asset(const std::filesystem::path& path,
                            std::string_view bytes,
                            std::string& error,
                            int level = k_asset_compression_level) -> bool;

auto write_cached_asset(const std::filesystem::path& path,
                        const std::filesystem::path& sidecar,
                        std::string_view bytes,
                        std::string& error,
                        int level) -> bool;

// Writes what `make` returns, unless the file was already made from the same source at
// the same level and nobody has touched it since. The sidecar remembers that; without
// one the file is always made anew.
auto write_unless_current(const std::filesystem::path& path,
                          const std::filesystem::path& sidecar,
                          std::string_view source_hash,
                          int level,
                          const std::function<std::string(std::string& error)>& make,
                          std::string& error) -> bool;

} // namespace Render::Creature::Bpat
