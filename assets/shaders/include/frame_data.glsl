layout(std140) uniform FrameData {
  // Some pipelines also have a standalone u_view_proj uniform.
  mat4 u_frame_view_proj;
  // x = depth-only pass, zw = perspective depth scale and offset (zero otherwise).
  vec4 u_frame_depth;
  vec4 u_lens_eye;
  vec4 u_lens_focus;
};

bool soi_depth_only_pass() {
  return u_frame_depth.x > 0.5;
}

bool soi_perspective() {
  return u_frame_depth.z != 0.0;
}

vec4 soi_stable_depth(vec4 clip) {
  // In perspective, w is -view.z. Computing z and w independently with a
  // translated view-projection matrix loses their small difference far from
  // the map origin. That can put a wall in front of its own stone facing.
  if (soi_perspective()) {
    clip.z = u_frame_depth.z * clip.w + u_frame_depth.w;
  }
  return clip;
}
