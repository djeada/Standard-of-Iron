#version 330 core

out vec2 v_uv;

// Covers the whole picture from as far away as the depth buffer reaches, so that the
// sky shows only where nothing else has been drawn.
void main() {
  vec2 corner = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
  v_uv = corner;
  gl_Position = vec4(corner * 2.0 - 1.0, 1.0, 1.0);
}
