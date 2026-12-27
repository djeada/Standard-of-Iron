#include "render/gl/surface_textures.h"

#include <QByteArray>
#include <QDebug>
#include <QString>

#include <cstddef>
#include <utility>

#include "render/gl/bake_target.h"
#include "render/gl/gl_resource_tracking.h"
#include "render/gl/platform_gl.h"
#include "render/gl/render_constants.h"
#include "render/gl/shader.h"

namespace Render::GL {

namespace {

constexpr GLenum k_texture_max_anisotropy = 0x84FE;
constexpr float k_anisotropy = 8.0F;

auto allocate_layers(QOpenGLContext& context, int size) -> TextureHandle {
  auto* gl = context.extraFunctions();
  TextureHandle texture = TextureHandle::create();
  gl->glBindTexture(GL_TEXTURE_2D_ARRAY, texture.id());
  gl->glTexImage3D(GL_TEXTURE_2D_ARRAY,
                   0,
                   GL_RGBA8,
                   size,
                   size,
                   SurfaceTextures::k_layers,
                   0,
                   GL_RGBA,
                   GL_UNSIGNED_BYTE,
                   nullptr);
  note_texture_storage(texture_transfer_bytes(static_cast<std::size_t>(size),
                                              static_cast<std::size_t>(size),
                                              4U * SurfaceTextures::k_layers),
                       false);
  gl->glTexParameteri(
      GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  gl->glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  gl->glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
  gl->glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
  // The ground and long walls are seen at a slant.
  if (context.hasExtension(QByteArrayLiteral("GL_EXT_texture_filter_anisotropic"))) {
    gl->glTexParameterf(GL_TEXTURE_2D_ARRAY, k_texture_max_anisotropy, k_anisotropy);
  }
  gl->glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
  return texture;
}

} // namespace

void SurfaceTextures::bake(int size) {
  auto* context = QOpenGLContext::currentContext();
  if (context == nullptr || size == m_size) {
    return;
  }
  m_texture.reset();
  m_size = size;
  if (size <= 0) {
    return;
  }

  Shader painter;
  if (!painter.load_from_files(QStringLiteral(":/assets/shaders/post_fullscreen.vert"),
                               QStringLiteral(":/assets/shaders/surface_bake.frag"))) {
    qWarning() << "SurfaceTextures: the surface bake shader failed to compile";
    return;
  }
  painter.set_debug_name(QStringLiteral("surface_bake"));

  auto* gl = context->extraFunctions();
  TextureHandle texture = allocate_layers(*context, size);
  const FramebufferHandle framebuffer = FramebufferHandle::create();
  const VertexArrayHandle vertices = VertexArrayHandle::create();
  {
    const BakeTarget target(framebuffer.id(), size);
    painter.use();
    gl->glBindVertexArray(vertices.id());
    for (int layer = 0; layer < k_layers; ++layer) {
      gl->glFramebufferTextureLayer(
          GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, texture.id(), 0, layer);
      if (gl->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        qWarning() << "SurfaceTextures: bake framebuffer incomplete";
        return;
      }
      painter.set_uniform("u_layer", layer);
      gl->glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    gl->glBindVertexArray(0);
    painter.release();
  }

  gl->glBindTexture(GL_TEXTURE_2D_ARRAY, texture.id());
  gl->glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
  gl->glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
  m_texture = std::move(texture);
}

void SurfaceTextures::bind() const {
  auto* context = QOpenGLContext::currentContext();
  if (context == nullptr || !m_texture) {
    return;
  }
  auto* gl = context->functions();
  gl->glActiveTexture(GL_TEXTURE0 + TextureUnit::surface_textures);
  gl->glBindTexture(GL_TEXTURE_2D_ARRAY, m_texture.id());
  gl->glActiveTexture(GL_TEXTURE0);
}

} // namespace Render::GL
