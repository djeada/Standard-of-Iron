#pragma once

#include <QMatrix4x4>
#include <QOpenGLFunctions_3_3_Core>
#include <QString>
#include <QStringList>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "render/gl/gl_handle.h"

namespace Render::GL {

class Shader : protected QOpenGLFunctions_3_3_Core {
public:
  using UniformHandle = GLint;
  static constexpr UniformHandle InvalidUniform = -1;
  struct UniformNameHash {
    using is_transparent = void;
    auto operator()(std::string_view name) const noexcept -> std::size_t {
      return std::hash<std::string_view>{}(name);
    }
  };
  using UniformCache =
      std::unordered_map<std::string, UniformHandle, UniformNameHash, std::equal_to<>>;

  Shader();
  ~Shader() override;

  auto load_from_files(const QString& vertex_path,
                       const QString& fragment_path,
                       const QString& variant_defines = QString()) -> bool;
  auto load_from_source(const QString& vertex_source,
                        const QString& fragment_source) -> bool;

  auto reload() -> bool;

  static auto reload_all() -> std::size_t;

  static void set_global_defines(const QString& defines);

  void use();
  void release();

  // Every draw reports here. Many drivers finish compiling a program only when it
  // is first drawn, which can hold the frame for tens of milliseconds. So the
  // loading screen draws everything once; whatever it missed is counted as a cold
  // draw and named in the log.
  static void note_draw(bool blended);

  // Nothing was drawn with it yet.
  [[nodiscard]] auto is_cold() const -> bool {
    return m_drawn == 0U && static_cast<bool>(m_program);
  }

  void set_debug_name(QString name) { m_debug_name = std::move(name); }
  [[nodiscard]] auto debug_name() const -> const QString& { return m_debug_name; }

  auto uniform_handle(const char* name) -> UniformHandle;
  auto optional_uniform_handle(const char* name) -> UniformHandle;

  void set_uniform(UniformHandle handle, float value);
  void set_uniform(UniformHandle handle, const QVector3D& value);
  void set_uniform(UniformHandle handle, const QVector4D& value);
  void set_uniform(UniformHandle handle, const QVector2D& value);
  void set_uniform(UniformHandle handle, const QMatrix4x4& value);
  void set_uniform(UniformHandle handle, int value);
  void set_uniform(UniformHandle handle, unsigned int value);
  void set_uniform(UniformHandle handle, bool value);

  void set_uniform(UniformHandle handle, std::span<const QVector4D> values);

  void set_uniform(const char* name, float value);
  void set_uniform(const char* name, const QVector3D& value);
  void set_uniform(const char* name, const QVector4D& value);
  void set_uniform(const char* name, const QVector2D& value);
  void set_uniform(const char* name, const QMatrix4x4& value);
  void set_uniform(const char* name, int value);
  void set_uniform(const char* name, bool value);

  void set_uniform(const QString& name, float value);
  void set_uniform(const QString& name, const QVector3D& value);
  void set_uniform(const QString& name, const QVector4D& value);
  void set_uniform(const QString& name, const QVector2D& value);
  void set_uniform(const QString& name, const QMatrix4x4& value);
  void set_uniform(const QString& name, int value);
  void set_uniform(const QString& name, bool value);

  auto bind_uniform_block(const char* block_name, std::uint32_t binding_point) -> bool;
  [[nodiscard]] static auto preprocess_source(const QString& source) -> QString;

private:
  enum class SourceKind : std::uint8_t {
    None,
    Files,
    Sources
  };

  ProgramHandle m_program;
  // One bit for solid draws and one for blended ones, set by the first of each.
  std::uint8_t m_drawn = 0;
  std::uint64_t m_defines_generation = 0;
  QString m_debug_name;
  auto compile_shader(const QString& source, GLenum type) -> ShaderHandle;
  auto link_program(const ShaderHandle& vertex_shader,
                    const ShaderHandle& fragment_shader) -> ProgramHandle;
  auto build_graphics_program(const QString& vertex_source,
                              const QString& fragment_source) -> ProgramHandle;
  void adopt_program(ProgramHandle program);
  void bind_standard_blocks();
  void replay_uniform_state();
  [[nodiscard]] auto location_for(UniformHandle handle) const noexcept -> GLint;

  SourceKind m_source_kind{SourceKind::None};
  QString m_vertex_path;
  QString m_fragment_path;
  QString m_vertex_source;
  QString m_fragment_source;
  QString m_variant_defines;

  UniformCache m_uniform_cache;
  std::vector<std::string> m_uniform_names;
  std::vector<GLint> m_uniform_locations;
  std::vector<std::pair<std::string, std::uint32_t>> m_block_bindings;

  // What the program was last given, by handle. Handles are small consecutive
  // numbers, and this is read for every uniform of every draw.
  using UniformValue = std::variant<std::monostate,
                                    float,
                                    int,
                                    unsigned int,
                                    QVector2D,
                                    QVector3D,
                                    QVector4D,
                                    QMatrix4x4>;
  std::vector<UniformValue> m_uniform_values;

  template <typename T>
  auto is_uniform_dirty(UniformHandle handle, const T& value) -> bool;
};

} // namespace Render::GL
