#pragma once

#include "render/backend/gl_state_cache.h"
#include "render/frame/draw_queue.h"
#include "render/frame/pass/frame_context.h"
#include "render/geom/view_volume.h"
#include "render/gl/frame_stream.h"
#include "render/gl/instance_buffer_table.h"
#include "render/gl/mesh_gpu_table.h"
#include "render/gl/texture_table.h"
#include "scene/camera.h"

namespace Render::GL {

struct PipelineDrawContext {
  const DrawQueue& queue;
  Render::Pass::FrameContext& frame;
  GlStateCache& state;
  MeshGpuTable& meshes;
  InstanceBufferTable& instances;
  TextureTable& textures;
  FrameStream& stream;

  // What can be seen of something that is drawn with `model`. Behind the loading
  // screen all of it counts, so that nothing is left to get ready when it comes into
  // view.
  [[nodiscard]] auto view_of(const QMatrix4x4& model) const -> ViewVolume {
    return queue.loading_draws().enabled
               ? ViewVolume()
               : ViewVolume::of(frame.view_proj, frame.camera->get_position(), model);
  }
};

} // namespace Render::GL
