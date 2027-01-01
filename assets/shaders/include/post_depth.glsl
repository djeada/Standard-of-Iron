#include "frame_data.glsl"

uniform vec2 u_depth_range;
uniform mat4 u_inverse_view_proj;

float soi_linear_depth(float raw) {
  float near_plane = u_depth_range.x;
  float far_plane = u_depth_range.y;
  if (!soi_perspective()) {
    return mix(near_plane, far_plane, raw);
  }
  // Avoid subtracting two nearly equal far-plane terms near the horizon.
  float remaining = 1.0 - raw;
  if (u_frame_depth.y > 1.0) {
    // Undo both branches of soi_stable_depth, retaining 1-d directly
    // so distant windows still resolve in fog, occlusion and reflections.
    remaining = max(1.0 - 4.0 * raw, remaining / u_frame_depth.y);
  }
  return near_plane * far_plane /
         (remaining * far_plane + (1.0 - remaining) * near_plane);
}

float soi_clip_depth(vec4 clip) {
  return soi_perspective() ? clip.w : soi_linear_depth(clip.z * 0.5 + 0.5);
}

vec3 soi_camera_offset(vec2 uv, float raw) {
  vec2 ndc = uv * 2.0 - 1.0;
  if (!soi_perspective()) {
    vec4 world = u_inverse_view_proj * vec4(ndc, raw * 2.0 - 1.0, 1.0);
    return world.xyz / world.w - u_lens_eye.xyz;
  }
  // The camera uses a centred perspective projection. The w row points
  // forward and the first two inverse columns span the image at unit depth.
  // Leave the large map translation out of neighbouring pixel differences.
  vec3 forward =
      vec3(u_frame_view_proj[0].w, u_frame_view_proj[1].w, u_frame_view_proj[2].w);
  vec3 ray =
      forward + u_inverse_view_proj[0].xyz * ndc.x + u_inverse_view_proj[1].xyz * ndc.y;
  return ray * soi_linear_depth(raw);
}
