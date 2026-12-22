layout(std140) uniform FrameData {
  mat4 u_view_proj;
  float u_frame_depth_only;
  vec4 u_lens_eye;
  vec4 u_lens_focus;
};

bool soi_depth_only_pass() {
  return u_frame_depth_only > 0.5;
}
