#include "render/cache/mesh_pack.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QString>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <ios>
#include <map>
#include <memory>
#include <ranges>
#include <system_error>

#include "animation/bpat/asset_compression.h"
#include "render/cache/in_parallel.h"
#include "render/cache/static_mesh_pack.h"

namespace Render::MeshPack {
namespace {

namespace bpat = Render::Creature::Bpat;

constexpr std::size_t k_word = sizeof(std::uint32_t);

struct FileHeader {
  std::uint32_t family{0};
  std::uint32_t version{k_version};
  std::uint32_t corner_bytes{0};
  std::uint32_t model_count{0};
  // How long the table of contents is, which follows. The models come after it.
  std::uint64_t table_bytes{0};
};

struct EntryHeader {
  std::uint32_t name_bytes{0};
  std::uint32_t corner_count{0};
  std::uint32_t index_count{0};
  std::uint32_t level_count{0};
  std::uint64_t offset{0};
  std::uint64_t packed_bytes{0};
  Extent extent{};
  std::uint32_t unused{0};
};

template <typename T>
void append(std::string& out, const T& value) {
  static_assert(std::is_trivially_copyable_v<T>);
  out.append(reinterpret_cast<const char*>(&value), sizeof(T));
}

// Takes values off the front of some bytes.
class Reader {
public:
  explicit Reader(std::string_view bytes)
      : m_left(bytes) {}

  template <typename T>
  auto take(T& value) -> bool {
    return take_bytes(&value, sizeof(T));
  }

  auto take(std::string& value, std::size_t count) -> bool {
    if (count > m_left.size()) {
      return false;
    }
    value.assign(m_left.substr(0, count));
    m_left.remove_prefix(count);
    return true;
  }

  template <typename T>
  auto take(std::vector<T>& values, std::size_t count) -> bool {
    if (count > m_left.size() / sizeof(T)) {
      return false;
    }
    values.resize(count);
    return count == 0U || take_bytes(values.data(), count * sizeof(T));
  }

private:
  auto take_bytes(void* out, std::size_t count) -> bool {
    if (count > m_left.size()) {
      return false;
    }
    std::memcpy(out, m_left.data(), count);
    m_left.remove_prefix(count);
    return true;
  }

  std::string_view m_left;
};

// What lies next to each other in a model has little in common, what lies in the same
// place of the next corner nearly everything. So the first words of all corners go
// first, then the second ones, and each index says how far it is from the one before
// it. That halves the pack and unpacks faster than rows would.
auto in_columns(const Detail::Rows& model, std::size_t corner_bytes) -> std::string {
  std::string out(model.corners.size() + (model.indices.size() * k_word), '\0');
  const std::size_t corners = model.corners.size() / corner_bytes;
  char* to = out.data();
  for (std::size_t word = 0; word < corner_bytes / k_word; ++word) {
    const std::byte* from = model.corners.data() + (word * k_word);
    for (std::size_t corner = 0; corner < corners; ++corner) {
      std::memcpy(to, from, k_word);
      to += k_word;
      from += corner_bytes;
    }
  }
  std::uint32_t before = 0;
  for (const std::uint32_t index : model.indices) {
    const std::uint32_t step = index - before;
    const std::uint32_t folded = (step << 1U) ^ (0U - (step >> 31U));
    std::memcpy(to, &folded, k_word);
    to += k_word;
    before = index;
  }
  return out;
}

void from_columns(const std::string& columns,
                  std::size_t corner_bytes,
                  std::span<std::byte> corners,
                  std::span<std::uint32_t> indices) {
  const std::size_t count = corners.size() / corner_bytes;
  const char* from = columns.data();
  for (std::size_t word = 0; word < corner_bytes / k_word; ++word) {
    std::byte* to = corners.data() + (word * k_word);
    for (std::size_t corner = 0; corner < count; ++corner) {
      std::memcpy(to, from, k_word);
      from += k_word;
      to += corner_bytes;
    }
  }
  std::uint32_t before = 0;
  for (std::uint32_t& index : indices) {
    std::uint32_t folded = 0;
    std::memcpy(&folded, from, k_word);
    from += k_word;
    before += (folded >> 1U) ^ (0U - (folded & 1U));
    index = before;
  }
}

// Where in the file a packed model lies.
struct Stretch {
  std::uint64_t offset{0};
  std::uint64_t bytes{0};
};

auto table_of(std::span<const Detail::Rows> models,
              std::uint32_t corner_bytes,
              std::span<const Stretch> places) -> std::string {
  std::string table;
  for (std::size_t i = 0; i < models.size(); ++i) {
    const Detail::Rows& model = models[i];
    const Stretch place = places.empty() ? Stretch{} : places[i];
    append(table,
           EntryHeader{
               .name_bytes = static_cast<std::uint32_t>(model.name.size()),
               .corner_count =
                   static_cast<std::uint32_t>(model.corners.size() / corner_bytes),
               .index_count = static_cast<std::uint32_t>(model.indices.size()),
               .level_count = static_cast<std::uint32_t>(model.levels.size()),
               .offset = place.offset,
               .packed_bytes = place.bytes,
               .extent = model.extent,
           });
    table.append(model.name);
    for (const GL::DetailLevel& level : model.levels) {
      append(table, level);
    }
  }
  return table;
}

auto shape_hash(const Detail::Rows& model) -> QByteArray {
  QCryptographicHash hash(QCryptographicHash::Sha256);
  const auto add = [&hash](std::span<const std::byte> bytes) {
    hash.addData(QByteArrayView(reinterpret_cast<const char*>(bytes.data()),
                                static_cast<qsizetype>(bytes.size())));
  };
  const std::uint64_t corner_bytes = model.corners.size();
  add(std::as_bytes(std::span(&corner_bytes, 1U)));
  add(model.corners);
  add(std::as_bytes(model.indices));
  return hash.result();
}

auto source_hash(std::span<const Detail::Rows> models,
                 std::uint32_t family,
                 std::uint32_t corner_bytes,
                 std::optional<int> alternate_level) -> std::string {
  QCryptographicHash hash(QCryptographicHash::Sha256);
  const auto add = [&hash](const void* bytes, std::size_t count) {
    hash.addData(
        QByteArrayView(static_cast<const char*>(bytes), static_cast<qsizetype>(count)));
  };
  const FileHeader header{.family = family,
                          .corner_bytes = corner_bytes,
                          .model_count = static_cast<std::uint32_t>(models.size())};
  add(&header, sizeof(header));
  if (alternate_level) {
    add(&*alternate_level, sizeof(int));
  }
  const std::string table = table_of(models, corner_bytes, {});
  add(table.data(), table.size());
  for (const Detail::Rows& model : models) {
    add(model.corners.data(), model.corners.size());
    add(model.indices.data(), model.indices.size_bytes());
  }
  return hash.result().toHex().toStdString();
}

} // namespace

auto Detail::write(const Target& target,
                   std::uint32_t family,
                   std::uint32_t corner_bytes,
                   std::span<const Rows> models,
                   std::string& error) -> bool {
  const auto pack_all = [&](std::string& failure) -> std::string {
    // The same model under several names is stored once.
    std::map<QByteArray, std::size_t> known;
    std::vector<std::size_t> different;
    std::vector<std::size_t> stored_as(models.size());
    for (std::size_t i = 0; i < models.size(); ++i) {
      const auto [found, is_new] =
          known.try_emplace(shape_hash(models[i]), different.size());
      if (is_new) {
        different.push_back(i);
      }
      stored_as[i] = found->second;
    }
    std::vector<std::string> packed(different.size());
    std::vector<std::string> failures(different.size());
    in_parallel(different.size(), [&](std::size_t i) {
      const auto columns = in_columns(models[different[i]], corner_bytes);
      packed[i] = bpat::compress_asset(columns, target.compression_level, failures[i]);
      if (target.alternate_compression_level && !packed[i].empty()) {
        auto other = bpat::compress_asset(
            columns, *target.alternate_compression_level, failures[i]);
        if (!other.empty() && other.size() < packed[i].size()) {
          packed[i] = std::move(other);
        }
      }
    });
    std::vector<Stretch> stretches;
    std::uint64_t offset = 0;
    for (std::size_t i = 0; i < packed.size(); ++i) {
      if (packed[i].empty()) {
        failure = failures[i];
        return {};
      }
      stretches.push_back({.offset = offset, .bytes = packed[i].size()});
      offset += packed[i].size();
    }
    std::vector<Stretch> places;
    places.reserve(models.size());
    for (const std::size_t stored : stored_as) {
      places.push_back(stretches[stored]);
    }
    const std::string table = table_of(models, corner_bytes, places);
    std::string out;
    append(out,
           FileHeader{.family = family,
                      .corner_bytes = corner_bytes,
                      .model_count = static_cast<std::uint32_t>(models.size()),
                      .table_bytes = table.size()});
    out += table;
    for (const std::string& model : packed) {
      out += model;
    }
    return out;
  };
  const auto hash =
      source_hash(models, family, corner_bytes, target.alternate_compression_level);
  return bpat::write_unless_current(
      target.file, target.sidecar, hash, target.compression_level, pack_all, error);
}

auto Archive::open(std::filesystem::path file,
                   std::uint32_t family,
                   std::uint32_t corner_bytes,
                   std::string& error) -> std::optional<Archive> {
  std::ifstream in(file, std::ios::binary);
  FileHeader header{};
  if (!in || !in.read(reinterpret_cast<char*>(&header), sizeof(header))) {
    error = "cannot be read";
    return std::nullopt;
  }
  if (header.family != family) {
    error = "is not a pack of this family";
    return std::nullopt;
  }
  if (header.version != k_version || header.corner_bytes != corner_bytes) {
    error = "was made for another version of the game";
    return std::nullopt;
  }
  std::error_code size_error;
  const std::uint64_t file_bytes = std::filesystem::file_size(file, size_error);
  if (size_error || header.table_bytes > file_bytes - sizeof(header)) {
    error = "ends inside its table of contents";
    return std::nullopt;
  }
  std::string bytes(static_cast<std::size_t>(header.table_bytes), '\0');
  if (!in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) {
    error = "cannot be read";
    return std::nullopt;
  }

  Archive archive;
  archive.m_corner_bytes = corner_bytes;
  archive.m_models_at = sizeof(header) + header.table_bytes;
  const std::uint64_t models_bytes = file_bytes - archive.m_models_at;
  Reader reader(bytes);
  for (std::uint32_t i = 0; i < header.model_count; ++i) {
    EntryHeader about{};
    std::string name;
    Entry entry;
    if (!reader.take(about) || !reader.take(name, about.name_bytes) ||
        !reader.take(entry.levels, about.level_count)) {
      error = "ends inside its table of contents";
      return std::nullopt;
    }
    const bool levels_fit =
        std::ranges::all_of(entry.levels, [&](const GL::DetailLevel& level) {
          return std::uint64_t{level.first_index} + level.index_count <=
                 about.index_count;
        });
    if (!levels_fit || about.offset > models_bytes ||
        about.packed_bytes > models_bytes - about.offset) {
      error = "says something impossible about " + name;
      return std::nullopt;
    }
    entry.corner_count = about.corner_count;
    entry.index_count = about.index_count;
    entry.extent = about.extent;
    entry.offset = about.offset;
    entry.packed_bytes = about.packed_bytes;
    archive.m_table.insert_or_assign(std::move(name), std::move(entry));
  }
  archive.m_file = std::move(file);
  return archive;
}

auto Archive::unpack(const Entry& entry,
                     std::span<std::byte> corners,
                     std::span<std::uint32_t> indices,
                     std::string& error) const -> bool {
  std::string packed(static_cast<std::size_t>(entry.packed_bytes), '\0');
  std::ifstream in(m_file, std::ios::binary);
  if (!in.seekg(static_cast<std::streamoff>(m_models_at + entry.offset)) ||
      !in.read(packed.data(), static_cast<std::streamsize>(packed.size()))) {
    error = "cannot be read";
    return false;
  }
  std::string columns(corners.size() + indices.size_bytes(), '\0');
  if (!bpat::decompress_asset(packed, columns.data(), columns.size(), error)) {
    return false;
  }
  from_columns(columns, m_corner_bytes, corners, indices);
  const bool known = std::ranges::all_of(
      indices, [&](std::uint32_t index) { return index < entry.corner_count; });
  if (!known) {
    error = "names corners it does not have";
  }
  return known;
}

auto Library::look_up(std::string_view name) -> std::optional<Place> {
  const std::lock_guard<std::mutex> lock(m_mutex);
  open_all();
  for (std::size_t pack = 0; pack < m_archives.size(); ++pack) {
    const auto& archive = m_archives[pack];
    if (const auto it = archive->table().find(name); it != archive->table().end()) {
      Place place{.archive = archive, .entry = it->second};
      place.entry.pack = static_cast<std::uint32_t>(pack);
      return place;
    }
  }
  return std::nullopt;
}

auto Library::find(std::string_view name) -> std::optional<Entry> {
  std::optional<Place> place = look_up(name);
  if (!place.has_value()) {
    return std::nullopt;
  }
  return std::move(place->entry);
}

auto Library::size() -> std::size_t {
  const std::lock_guard<std::mutex> lock(m_mutex);
  open_all();
  std::size_t count = 0;
  for (const auto& archive : m_archives) {
    count += archive->table().size();
  }
  return count;
}

void Library::clear() {
  const std::lock_guard<std::mutex> lock(m_mutex);
  m_archives.clear();
  m_open = false;
}

void Library::start_empty() {
  const std::lock_guard<std::mutex> lock(m_mutex);
  m_archives.clear();
  m_open = true;
}

void Library::open_all() {
  if (m_open) {
    return;
  }
  m_open = true;
  std::error_code ec;
  for (const auto& file : std::filesystem::directory_iterator(
           GL::find_baked_mesh_directory("assets/meshes"), ec)) {
    if (file.path().extension() != m_ending) {
      continue;
    }
    std::string error;
    auto archive = Archive::open(file.path(), m_family, m_corner_bytes, error);
    if (!archive.has_value()) {
      report(file.path().string(), error);
      continue;
    }
    m_archives.push_back(std::make_shared<const Archive>(*std::move(archive)));
  }
}

void Library::report(std::string_view name, const std::string& error) {
  qWarning().noquote() << "MeshPack:"
                       << QString::fromUtf8(name.data(),
                                            static_cast<qsizetype>(name.size()))
                       << QString::fromStdString(error);
}

} // namespace Render::MeshPack
