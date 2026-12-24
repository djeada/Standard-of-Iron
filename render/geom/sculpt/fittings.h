#pragma once

#include <QVector3D>

#include <cstddef>
#include <span>

#include "render/geom/sculpt/field.h"
#include "render/geom/sculpt/mesh.h"

// Pieces too thin or too sharp to carve: shafts, blades, feathers, leaves. They
// are laid out by hand with unit normals; weather() shades them afterwards.
namespace Render::GL::Sculpt {

// One ring of a turned piece: how far along the axis, and how wide.
struct Turn {
  float along{0.0F};
  float radius{0.0F};
  // The surface breaks here instead of flowing on.
  bool hard{false};
};

// Spins an outline round the y axis of `pose`.
void append_turned(Mesh& mesh,
                   const Pose& pose,
                   std::span<const Turn> outline,
                   int sides);

// A small round box with a domed lid, standing at `foot`.
void append_incense_box(Mesh& mesh, const QVector3D& foot);

// A flat pointed piece with a raised spine on both faces.
struct Blade {
  QVector3D root;
  QVector3D tip;
  // Points out of the flat face.
  QVector3D face;
  float width{0.05F};
  float thickness{0.012F};
  // Where along its length it is widest, and how wide it still is at the root.
  float belly{0.45F};
  float root_width{0.45F};
  // How far the middle bows out along `face`.
  float bow{0.0F};
  // 0 ends in a point, 1 in a square end as wide as the belly.
  float tip_width{0.0F};
  int pieces{2};
};

void append_blade(Mesh& mesh, const Blade& blade);

// A roughly trimmed pole from `a` to `b`. A snapped one ends in a splinter.
struct Pole {
  QVector3D a;
  QVector3D b;
  float radius_a{0.030F};
  float radius_b{0.028F};
  bool snapped{false};
  int sides{6};
};

void append_pole(Mesh& mesh, const Pole& pole);

// A flat box with sawn edges, turned as `pose` says and centred on its origin.
void append_plank(Mesh& mesh, const Pose& pose, const QVector3D& half);

// The eyes a bronze head was given last: bone for the white, dark glass for the
// pupil. `head` is the frame of face() in anatomy.h and `size` its scale.
void append_inlaid_eyes(Mesh& mesh,
                        const Pose& head,
                        float size,
                        Material pupil = Material::Iron);

// A ring of round wire, for wreaths and handles.
void append_hoop(Mesh& mesh,
                 const QVector3D& centre,
                 const QVector3D& axis,
                 float radius,
                 float thickness,
                 int pieces,
                 int sides);

} // namespace Render::GL::Sculpt
