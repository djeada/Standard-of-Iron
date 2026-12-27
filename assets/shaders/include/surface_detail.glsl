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

// The horizontal direction along a face, in steps of 45 degrees: a wall keeps its
// courses level at any angle, and a round column does not smear them.
vec3 soi_surface_along(vec3 normal) {
  const float k_step = 0.7853981634;
  vec3 along = vec3(1.0, 0.0, 0.0);
  if (abs(normal.y) < 0.93) {
    float turn = floor(atan(normal.x, normal.z) / k_step + 0.5) * k_step;
    along = vec3(cos(turn), 0.0, -sin(turn));
  }
  return normalize(along - normal * dot(along, normal));
}

SoiSurface
soi_lay_surface(SoiPlace at, vec3 normal, int layer, float tile, float relief) {
  vec3 along = soi_surface_along(normal);
  vec3 up = cross(normal, along);
  vec3 u = along / tile;
  vec3 v = up / tile;
  vec4 texel = textureGrad(u_surface_textures,
                           vec3(dot(at.position, u), dot(at.position, v), layer),
                           vec2(dot(at.dx, u), dot(at.dx, v)),
                           vec2(dot(at.dy, u), dot(at.dy, v)));
  vec2 slope = texel.gb * 2.0 - 1.0;
  return SoiSurface(normalize(normal - (along * slope.x + up * slope.y) * relief),
                    texel.r * 2.0,
                    texel.a);
}

// The same for a mesh with coordinates of its own, which may move with a body.
SoiSurface soi_wrap_surface(SoiPlace at,
                            vec3 normal,
                            vec2 coord,
                            vec2 coord_dx,
                            vec2 coord_dy,
                            int layer,
                            float relief) {
  vec4 texel = textureGrad(u_surface_textures, vec3(coord, layer), coord_dx, coord_dy);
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

// For what moves: laid on the body as it was modelled and carried along by it.
SoiSurface soi_clothe_surface(
    SoiPlace at, SoiPlace modelled, vec3 normal, int layer, float tile, float relief) {
  vec3 face = cross(modelled.dx, modelled.dy);
  face *= inversesqrt(max(dot(face, face), 1e-24));
  vec3 u = soi_surface_along(face);
  vec3 v = cross(face, u);
  v = v.y < 0.0 ? -v : v;
  vec2 coord = vec2(dot(modelled.position, u), dot(modelled.position, v)) / tile;
  vec2 coord_dx = vec2(dot(modelled.dx, u), dot(modelled.dx, v)) / tile;
  vec2 coord_dy = vec2(dot(modelled.dy, u), dot(modelled.dy, v)) / tile;
  return soi_wrap_surface(at, normal, coord, coord_dx, coord_dy, layer, relief);
}
