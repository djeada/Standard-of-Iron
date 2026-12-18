uniform int u_has_corruption_tex;
uniform sampler2D u_corruption_tex;
uniform vec2 u_corruption_uv_scale;
uniform vec2 u_corruption_uv_offset;

float sample_shrine_corruption(vec2 world_xz) {
  if (u_has_corruption_tex != 1) {
    return 0.0;
  }
  return clamp(textureLod(u_corruption_tex,
                          world_xz * u_corruption_uv_scale + u_corruption_uv_offset,
                          0.0)
                   .r,
               0.0,
               1.0);
}

// No household keeps a lamp lit on ground the dead have taken.
float soi_unblighted(float corruption) {
  return 1.0 - smoothstep(0.10, 0.55, corruption);
}
