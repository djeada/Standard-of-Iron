// The sculptor stores two things in the length of a normal: the material, and how
// open to the sky the spot is (see render/geom/sculpt/mesh.h).
void carved_unpack(vec3 normal, out float material, out float openness) {
  float tag = length(normal);
  material = floor(tag - 0.25);
  openness = clamp((tag - material - 0.5) * 2.0, 0.0, 1.0);
}

// Moves the pattern of the stone, so that no two props share their veins.
vec2 carved_quarry(vec3 instance_position) {
  return fract(instance_position.xz * vec2(0.137, 0.193)) * 19.0;
}
