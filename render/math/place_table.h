#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace Render {

// Spreads numbers that lie close together over a table of any size.
[[nodiscard]] constexpr auto scattered(std::uint64_t value) noexcept -> std::size_t {
  constexpr std::uint64_t k_golden_ratio = 0x9E3779B97F4A7C15U;
  return static_cast<std::size_t>((value * k_golden_ratio) >> 32U);
}

[[nodiscard]] inline auto scattered(const void* what) noexcept -> std::size_t {
  return scattered(std::uint64_t{reinterpret_cast<std::uintptr_t>(what)});
}

// Remembers at which place of a list something is, until all of it is forgotten at
// once. It is made for lists that are written anew in every frame: neither forgetting
// nor filling it again costs any memory.
class PlaceTable {
public:
  struct Place {
    std::uint32_t at{0};
    bool is_new{false};
  };

  [[nodiscard]] static auto key_of(const void* what) noexcept -> std::uint64_t {
    return std::uint64_t{reinterpret_cast<std::uintptr_t>(what)};
  }

  void forget_all() {
    ++m_round;
    m_count = 0;
    if (m_round == 0U) {
      m_entries.assign(m_entries.size(), Entry{});
      m_round = 1U;
    }
  }

  [[nodiscard]] auto find(std::uint64_t key) const -> std::optional<std::uint32_t> {
    if (m_count == 0U) {
      return std::nullopt;
    }
    const Entry& entry = m_entries[slot_for(key)];
    return entry.round == m_round ? std::optional(entry.at) : std::nullopt;
  }

  // The place it has already, or the one offered if it is new.
  auto find_or_add(std::uint64_t key, std::uint32_t offered) -> Place {
    if (m_count * 2U >= m_entries.size()) {
      grow();
    }
    Entry& entry = m_entries[slot_for(key)];
    if (entry.round == m_round) {
      return {.at = entry.at, .is_new = false};
    }
    entry = Entry{.key = key, .at = offered, .round = m_round};
    ++m_count;
    return {.at = offered, .is_new = true};
  }

  // For something that has a place already.
  void move(std::uint64_t key, std::uint32_t at) { m_entries[slot_for(key)].at = at; }

private:
  struct Entry {
    std::uint64_t key{0};
    std::uint32_t at{0};
    // Entries of an earlier round are free.
    std::uint32_t round{0};
  };

  // Where the key is, or the free slot it would get.
  [[nodiscard]] auto slot_for(std::uint64_t key) const -> std::size_t {
    const std::size_t mask = m_entries.size() - 1U;
    std::size_t slot = scattered(key) & mask;
    while (m_entries[slot].round == m_round && m_entries[slot].key != key) {
      slot = (slot + 1U) & mask;
    }
    return slot;
  }

  void grow() {
    constexpr std::size_t k_smallest = 1024U;
    std::vector<Entry> old(std::max(k_smallest, m_entries.size() * 2U));
    old.swap(m_entries);
    for (const Entry& entry : old) {
      if (entry.round == m_round) {
        m_entries[slot_for(entry.key)] = entry;
      }
    }
  }

  std::vector<Entry> m_entries;
  std::size_t m_count{0};
  // Starts above that of an empty entry.
  std::uint32_t m_round{1};
};

} // namespace Render
