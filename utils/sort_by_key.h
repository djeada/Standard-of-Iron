#pragma once

#include <algorithm>
#include <cstddef>
#include <type_traits>
#include <utility>
#include <vector>

namespace Utils {

// Puts the smallest key first and leaves things with equal keys in their old order.
// Each key is worked out once. The game is built with fast maths, which lets a compiler
// round the two sides of a comparison differently. Two things of the same size can then
// each come out larger than the other, and a sort told so may read past its list.
template <typename Thing, typename KeyOf>
void sort_by_key(std::vector<Thing>& things, const KeyOf& key_of) {
  using Key = std::decay_t<decltype(key_of(things.front()))>;
  std::vector<std::pair<Key, Thing>> keyed;
  keyed.reserve(things.size());
  for (const Thing& thing : things) {
    keyed.emplace_back(key_of(thing), thing);
  }
  std::stable_sort(keyed.begin(), keyed.end(), [](const auto& lhs, const auto& rhs) {
    return lhs.first < rhs.first;
  });
  for (std::size_t i = 0; i < keyed.size(); ++i) {
    things[i] = std::move(keyed[i].second);
  }
}

} // namespace Utils
