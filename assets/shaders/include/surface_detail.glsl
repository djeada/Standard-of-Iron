// Lays the painted surfaces of surface_textures.glsl on meshes, most of which have no
// texture coordinates. The mipmaps end at a tone of one and no relief, so a surface
// fades into its plain colour with distance by itself.
#include "quality.glsl"
#include "surface_textures.glsl"
uniform sampler2DArray u_surface_textures;

// A place on a mesh and how it changes from one pixel to the next. Taken before any
// branch, where the neighbouring pixels are sure to have it too.
struct SoiPlace {
  vec3 position;
  vec3 dx;
  vec3 dy;
};

SoiPlace soi_place(vec3 position) {
  return SoiPlace(position, dFdx(position), dFdy(position));
}

struct SoiSurface {
  vec3 normal;
  float tone;   // multiplies the colour, one on average
  float height; // low in joints and creases, near one on top
};

SoiSurface soi_plain_surface(vec3 normal) {
  return SoiSurface(normal, 1.0, 1.0);
}

float soi_surface_cavity(SoiSurface surface, float depth) {
  return 1.0 - depth * (1.0 - smoothstep(0.10, 0.62, surface.height));
}

SoiSurface soi_blend_surface(SoiSurface a, SoiSurface b, float amount) {
  return SoiSurface(normalize(mix(a.normal, b.normal, amount)),
                    mix(a.tone, b.tone, amount),
                    mix(a.height, b.height, amount));
}

// A constant coordinate has no anisotropy axis. Some drivers return NaNs
// for this footprint even when the texture and all its mipmaps are valid.
vec4 soi_surface_texel(vec3 coord, vec2 dx, vec2 dy) {
  if (dot(dx, dx) + dot(dy, dy) <= 1e-12) {
    return textureLod(u_surface_textures, coord, 0.0);
  }
  return textureGrad(u_surface_textures, coord, dx, dy);
}

// A projection must not turn with the interpolated normal. Even a small turn
// multiplied by a large world position can cross many stones in one pixel.
// Keep the axes fixed for both the lookup and its footprint. Only the relief
// is projected back onto the smooth surface.
SoiSurface soi_project_surface(
    SoiPlace at, vec3 normal, int layer, float tile, float relief, vec3 u, vec3 v) {
  mat3x2 plane = transpose(mat2x3(u, v)) / tile;
  vec4 texel =
      soi_surface_texel(vec3(plane * at.position, layer), plane * at.dx, plane * at.dy);
  vec2 slope = texel.gb * 2.0 - 1.0;
  vec3 gradient = u * slope.x + v * slope.y;
  gradient -= normal * dot(gradient, normal);
  return SoiSurface(normalize(normal - gradient * relief), texel.r * 2.0, texel.a);
}

SoiSurface
soi_lay_surface(SoiPlace at, vec3 normal, int layer, float tile, float relief) {
  // Keep courses level, including on diagonal walls. Only sample neighbouring
  // projections in the narrow overlap on round columns and bevels.
  const vec3 up = vec3(0.0, 1.0, 0.0);
  const vec3 x = vec3(1.0, 0.0, 0.0);
  const vec3 z = vec3(0.0, 0.0, 1.0);
  float top = smoothstep(0.58, 0.78, abs(normal.y));
  SoiSurface surface = soi_plain_surface(normal);
  if (top < 1.0) {
    vec2 side = abs(normal.xz);
    float ratio = min(side.x, side.y) / max(max(side.x, side.y), 1e-5);
    float diagonal = smoothstep(0.28, 0.56, ratio);
    vec3 along_x = x * sign(normal.z);
    vec3 along_z = -z * sign(normal.x);
    if (diagonal < 1.0) {
      vec3 along = side.x > side.y ? along_z : along_x;
      surface = soi_project_surface(at, normal, layer, tile, relief, along, up);
    }
    if (diagonal > 0.0) {
      vec3 along = (along_x + along_z) * 0.70710678;
      SoiSurface corner =
          soi_project_surface(at, normal, layer, tile, relief, along, up);
      surface = diagonal == 1.0 ? corner : soi_blend_surface(surface, corner, diagonal);
    }
  }
  if (top > 0.0) {
    SoiSurface cap =
        soi_project_surface(at, normal, layer, tile, relief, x, -z * sign(normal.y));
    surface = top == 1.0 ? cap : soi_blend_surface(surface, cap, top);
  }
  return surface;
}

// The same for a mesh with coordinates of its own, which may move with a body.
SoiSurface soi_wrap_surface(SoiPlace at,
                            vec3 normal,
                            vec2 coord,
                            vec2 coord_dx,
                            vec2 coord_dy,
                            int layer,
                            float relief) {
  vec4 texel = soi_surface_texel(vec3(coord, layer), coord_dx, coord_dy);
  vec2 slope = texel.gb * 2.0 - 1.0;
  vec3 across_x = cross(at.dy, normal);
  vec3 across_y = cross(normal, at.dx);
  float facing = sign(dot(at.dx, across_x));
  vec3 u = (coord_dx.x * across_x + coord_dy.x * across_y) * facing;
  vec3 v = (coord_dx.y * across_x + coord_dy.y * across_y) * facing;
  u *= inversesqrt(max(dot(u, u), 1e-20));
  v *= inversesqrt(max(dot(v, v), 1e-20));
  return SoiSurface(
      normalize(normal - (u * slope.x + v * slope.y) * relief), texel.r * 2.0, texel.a);
}

// A triangle's model-space face comes from screen derivatives. Rounding
// changes it slightly with the camera. Use that face only to blend fixed
// projections, never to rotate texture coordinates or choose a discrete turn.
SoiSurface soi_clothe_surface(
    SoiPlace at, SoiPlace modelled, vec3 normal, int layer, float tile, float relief) {
  vec3 face = abs(cross(modelled.dx, modelled.dy));
  float major = max(face.x, max(face.y, face.z));
  if (major <= 1e-12) {
    return soi_plain_surface(normal);
  }
  vec3 weights = smoothstep(vec3(0.52), vec3(1.0), face / major);
  weights /= weights.x + weights.y + weights.z;

  // Keep the grain upright on the sides. Most triangles need only one lookup.
  SoiSurface result = SoiSurface(vec3(0.0), 0.0, 0.0);
  for (int axis = 0; axis < 3; ++axis) {
    float weight = weights[axis];
    if (weight > 0.0) {
      vec3 u = axis == 0 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
      vec3 v = axis == 1 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
      mat3x2 plane = transpose(mat2x3(u, v)) / tile;
      SoiSurface side = soi_wrap_surface(at,
                                         normal,
                                         plane * modelled.position,
                                         plane * modelled.dx,
                                         plane * modelled.dy,
                                         layer,
                                         relief);
      result.normal += side.normal * weight;
      result.tone += side.tone * weight;
      result.height += side.height * weight;
    }
  }
  result.normal = normalize(result.normal);
  return result;
}
