#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace Render::GL {

enum class GpuLifetimeKind : std::uint8_t {
  Mesh,
  RiggedMesh,
  InstanceBlock,
  TextureImage,
};

namespace Detail {

inline constexpr std::size_t k_gpu_lifetime_kind_count = 4;

inline std::array<std::atomic<std::uint64_t>, k_gpu_lifetime_kind_count>
    g_gpu_lifetimes_retired{};

} // namespace Detail

// The GPU tables hold a weak reference to this token and drop an entry once
// its owner is gone. A city keeps thousands of entries alive, and asking every
// one of them "are you expired?" on every frame cost about a millisecond, so
// the token also counts retirements: a table only needs to sweep when the
// count for its kind has moved since it last looked.
[[nodiscard]] inline auto
make_gpu_lifetime(GpuLifetimeKind kind) -> std::shared_ptr<const int> {
  return std::shared_ptr<const int>(new int(0), [kind](const int* token) {
    delete token;
    Detail::g_gpu_lifetimes_retired[static_cast<std::size_t>(kind)].fetch_add(
        1, std::memory_order_release);
  });
}

[[nodiscard]] inline auto
gpu_lifetimes_retired(GpuLifetimeKind kind) noexcept -> std::uint64_t {
  return Detail::g_gpu_lifetimes_retired[static_cast<std::size_t>(kind)].load(
      std::memory_order_acquire);
}

// A retirement bumps the count just after its weak references expire, so the
// count is read before the sweep: an owner that dies mid-sweep moves it again
// and is collected on the next frame instead of being missed.
class GpuRetirementWatch {
public:
  [[nodiscard]] auto sweep_due(GpuLifetimeKind kind) noexcept -> bool {
    std::uint64_t const retired = gpu_lifetimes_retired(kind);
    if (retired == m_seen) {
      return false;
    }
    m_seen = retired;
    return true;
  }

private:
  std::uint64_t m_seen{0};
};

} // namespace Render::GL
