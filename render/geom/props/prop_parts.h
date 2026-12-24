#pragma once

#include <cstdint>
#include <span>

#include "render/geom/props/prop_mesh_builder.h"

namespace Render::GL::BackendPipelines {

struct PropPoint {
  float x{0.0F};
  float y{0.0F};
  float z{0.0F};
};

struct PropLimbPart {
  PropPoint a;
  PropPoint b;
  float r0{0.0F};
  float r1{0.0F};
  int segments{8};
};

struct PropBeamPart {
  PropPoint a;
  PropPoint b;
  float half_width{0.0F};
  float half_depth{0.0F};
};

struct PropBoxPart {
  PropPoint lo;
  PropPoint hi;
};

struct PropTaperPart {
  float cx{0.0F};
  float y0{0.0F};
  float cz{0.0F};
  float r0{0.0F};
  float r1{0.0F};
  float height{0.0F};
  int segments{8};
};

void append_parts(PropMeshVerts& verts,
                  PropMeshIndices& idx,
                  std::span<const PropLimbPart> parts);
void append_parts(PropMeshVerts& verts,
                  PropMeshIndices& idx,
                  std::span<const PropBeamPart> parts);
void append_parts(PropMeshVerts& verts,
                  PropMeshIndices& idx,
                  std::span<const PropBoxPart> parts);
void append_parts(PropMeshVerts& verts,
                  PropMeshIndices& idx,
                  std::span<const PropTaperPart> parts);

} // namespace Render::GL::BackendPipelines
