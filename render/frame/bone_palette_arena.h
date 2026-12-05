#pragma once

#include <QMatrix4x4>

#include <cstddef>
#include <cstdint>

namespace Render::GL {

class BonePaletteArena {
public:
  static constexpr std::size_t k_palette_width = 64;
  static constexpr std::size_t k_matrix_floats = 16;
  static constexpr std::size_t k_palette_floats = k_palette_width * k_matrix_floats;
  static constexpr std::size_t k_palette_bytes = k_palette_floats * sizeof(float);

  // Baked frames lie this far apart in a palette block: the room their bones
  // need, not the 64 the shader's block declares. A draw still binds a whole
  // k_palette_bytes range from its frame, so the range runs on into the frames
  // behind it, which the mesh never indexes; baked_palette_bytes leaves room
  // for the last frame's range. Steps of 256 bytes meet any
  // UNIFORM_BUFFER_OFFSET_ALIGNMENT a driver may ask for.
  static constexpr std::size_t k_offset_step_bytes = 256;
  [[nodiscard]] static constexpr auto
  baked_frame_stride_bytes(std::size_t bone_count) noexcept -> std::size_t {
    const std::size_t wanted = bone_count * k_matrix_floats * sizeof(float);
    const std::size_t stepped =
        ((wanted + k_offset_step_bytes - 1U) / k_offset_step_bytes) *
        k_offset_step_bytes;
    return stepped < k_offset_step_bytes
               ? k_offset_step_bytes
               : (stepped > k_palette_bytes ? k_palette_bytes : stepped);
  }
  [[nodiscard]] static constexpr auto
  baked_palette_bytes(std::size_t frames,
                      std::size_t bone_count) noexcept -> std::size_t {
    const std::size_t stride = baked_frame_stride_bytes(bone_count);
    return frames == 0U ? 0U : frames * stride + (k_palette_bytes - stride);
  }

  static void pack_palette_for_gpu(const QMatrix4x4* src, float* dst) noexcept;

  BonePaletteArena() = delete;
  ~BonePaletteArena() = delete;
};

} // namespace Render::GL
