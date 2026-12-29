#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "render/geom/detail_levels.h"

// Ready-made models on disk. Every family of them, be it houses, props or equipment,
// lies in packs of the same make: a table of contents, and after it the models, each
// packed by itself. The table says what a model is like: how large it is and which
// versions it has. Its corners are read when somebody needs them and belong to whoever
// asked, so that a map costs no more memory than what stands on it.
namespace Render::MeshPack {

inline constexpr std::uint32_t k_version = 3U;

// The room a model takes up: a box around its centre, and the ball around the same
// point that holds all its corners.
struct Extent {
  std::array<float, 3> centre{};
  std::array<float, 3> half_size{};
  float radius{0.0F};
};

template <typename Corner>
struct Shape {
  std::vector<Corner> corners;
  std::vector<std::uint32_t> indices;
};

template <typename Corner>
struct Model {
  std::string name;
  Shape<Corner> shape;
  // The versions of the model, finest first. Without any it has only the one.
  std::vector<GL::DetailLevel> levels;
  Extent extent{};
};

// What the table of contents says about a model.
struct Entry {
  std::uint32_t corner_count{0};
  std::uint32_t index_count{0};
  std::vector<GL::DetailLevel> levels;
  Extent extent{};
  std::uint64_t offset{0};
  std::uint64_t packed_bytes{0};
  // Which of a library's packs it lies in. Entries of one pack with the same offset are
  // the same model under several names.
  std::uint32_t pack{0};
};

struct Target {
  std::filesystem::path file;
  // Remembers what the file was made from, so that making it again from the same
  // models costs nothing. May be left out.
  std::filesystem::path sidecar;
  int compression_level{3};
  // When set, try both levels on each distinct model and keep the smaller frame.
  std::optional<int> alternate_compression_level{};
};

namespace Detail {

// A model as the packer sees it: corners are rows of 32-bit words.
struct Rows {
  std::string_view name;
  std::span<const std::byte> corners;
  std::span<const std::uint32_t> indices;
  std::span<const GL::DetailLevel> levels;
  Extent extent;
};

auto write(const Target& target,
           std::uint32_t family,
           std::uint32_t corner_bytes,
           std::span<const Rows> models,
           std::string& error) -> bool;

} // namespace Detail

// Stores the models of a family. `family` is the number the file starts with.
template <typename Corner>
auto write(const Target& target,
           std::uint32_t family,
           std::span<const Model<Corner>> models,
           std::string& error) -> bool {
  static_assert(std::is_trivially_copyable_v<Corner>);
  static_assert(sizeof(Corner) % sizeof(std::uint32_t) == 0U);
  std::vector<Detail::Rows> rows;
  rows.reserve(models.size());
  for (const Model<Corner>& model : models) {
    rows.push_back({.name = model.name,
                    .corners = std::as_bytes(std::span(model.shape.corners)),
                    .indices = model.shape.indices,
                    .levels = model.levels,
                    .extent = model.extent});
  }
  return Detail::write(target, family, sizeof(Corner), rows, error);
}

// One pack. Opening it reads no more than its table of contents.
class Archive {
public:
  using Table = std::map<std::string, Entry, std::less<>>;

  [[nodiscard]] static auto open(std::filesystem::path file,
                                 std::uint32_t family,
                                 std::uint32_t corner_bytes,
                                 std::string& error) -> std::optional<Archive>;

  [[nodiscard]] auto table() const noexcept -> const Table& { return m_table; }

  template <typename Corner>
  [[nodiscard]] auto unpack(const Entry& entry,
                            std::string& error) const -> std::optional<Shape<Corner>> {
    if (sizeof(Corner) != m_corner_bytes) {
      error = "asked for corners of another kind";
      return std::nullopt;
    }
    Shape<Corner> shape;
    shape.corners.resize(entry.corner_count);
    shape.indices.resize(entry.index_count);
    if (!unpack(entry,
                std::as_writable_bytes(std::span(shape.corners)),
                shape.indices,
                error)) {
      return std::nullopt;
    }
    return shape;
  }

private:
  auto unpack(const Entry& entry,
              std::span<std::byte> corners,
              std::span<std::uint32_t> indices,
              std::string& error) const -> bool;

  std::filesystem::path m_file;
  std::uint32_t m_corner_bytes{0};
  std::uint64_t m_models_at{0};
  Table m_table;
};

// All packs of a family in the folder of ready-made models. The first question opens
// them. May be asked from any thread.
class Library {
public:
  // `ending` is that of the family's files.
  Library(std::string_view ending, std::uint32_t family, std::uint32_t corner_bytes)
      : m_ending(ending)
      , m_family(family)
      , m_corner_bytes(corner_bytes) {}

  [[nodiscard]] auto find(std::string_view name) -> std::optional<Entry>;

  template <typename Corner>
  [[nodiscard]] auto load(std::string_view name) -> std::optional<Model<Corner>> {
    std::optional<Place> place = look_up(name);
    if (!place.has_value()) {
      return std::nullopt;
    }
    std::string error;
    auto shape = place->archive->unpack<Corner>(place->entry, error);
    if (!shape.has_value()) {
      report(name, error);
      return std::nullopt;
    }
    return Model<Corner>{.name = std::string(name),
                         .shape = *std::move(shape),
                         .levels = std::move(place->entry.levels),
                         .extent = place->entry.extent};
  }

  [[nodiscard]] auto size() -> std::size_t;

  // Forgets what is open. The next question opens the packs anew.
  void clear();
  // From now on there are none, whatever lies in the folder.
  void start_empty();

private:
  struct Place {
    std::shared_ptr<const Archive> archive;
    Entry entry;
  };

  [[nodiscard]] auto look_up(std::string_view name) -> std::optional<Place>;
  void open_all();
  static void report(std::string_view name, const std::string& error);

  std::string m_ending;
  std::uint32_t m_family;
  std::uint32_t m_corner_bytes;
  std::mutex m_mutex;
  bool m_open{false};
  std::vector<std::shared_ptr<const Archive>> m_archives;
};

} // namespace Render::MeshPack
