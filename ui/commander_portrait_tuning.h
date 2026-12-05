#pragma once

#include <QVector3D>

namespace UI {

// How the commander's bust is shot. These are the shipped values; the preview
// tool overrides them (--tune) so a new look can be judged without a rebuild.
struct CommanderPortraitTuning {
  // A long lens from just below his eye line: he speaks with his chin tucked,
  // and from any higher the helmet hides the face.
  float field_of_view = 20.0F;
  float camera_distance = 0.86F;
  QVector3D camera_direction{0.40F, -0.26F, 0.88F};
  // Focus this far below the middle of his head, so the face is centred and
  // the crest is what the frame crops.
  float focus_drop = 0.035F;

  // The key comes from the camera's side and low enough to reach under the
  // brim; the helmet's own shadow is kept soft so it shapes the brow without
  // cutting the face in two.
  QVector3D light_direction{0.55F, 0.30F, 0.80F};
  float light_intensity = 1.15F;
  float ambient_intensity = 0.52F;
  float shadow_strength = 0.5F;
  float shadow_softness = 0.35F;
  // How much of the commander's own colour tints the key light and how bright
  // the wall behind him is.
  float key_tint = 0.55F;
  float backdrop_gain = 0.62F;

  // Preview only: hold one showcase move instead of the spoken gestures, and
  // hide the animated face to see the head underneath.
  int forced_move = 0;
  bool animate_face = true;
};

[[nodiscard]] auto commander_portrait_tuning() -> CommanderPortraitTuning&;

} // namespace UI
