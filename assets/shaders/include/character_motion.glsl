#include "cloak_motion.glsl"

// Read the packed CharacterMotion supplied by the normal unit animation.
// Only the detail head has the local coordinates from humanoid_face_mesh.cpp.
uniform vec3 u_camera_position;

int facial_expression(float motion) {
  return (int(motion) >> 7) & 7;
}

float expression_strength(float motion) {
  return float((int(motion) >> 1) & 63) / 63.0;
}

// How far apart the lips of a man at rest are in the middle, in metres. He opens
// them by the strength of that expression, and that is how he speaks.
float spoken_gap(float motion) {
  return facial_expression(motion) == 1 ? 0.018 * expression_strength(motion) : 0.0;
}

vec3 character_position(
    vec3 position, vec2 uv, vec3 root, float motion, float seed, inout vec3 normal) {
  position = cloak_position(position, uv, root.xz, motion, normal);
  bool brow = abs(uv.x + 6.0) < 0.3;
  if (!brow && abs(uv.x + 3.0) > 0.5) {
    return position;
  }
  int expression = facial_expression(motion);
  vec3 to_camera = root - u_camera_position;
  float distance2 = dot(to_camera, to_camera);
  if (expression == 0 || distance2 >= 100.0) {
    return position;
  }

  float fade = 1.0 - smoothstep(25.0, 100.0, distance2);
  float strength = expression_strength(motion);
  float focus = expression == 2 ? strength : 0.0;
  float effort = expression == 3 ? strength : 0.0;
  float alarm = expression == 4 ? strength : 0.0;
  float pain = expression == 5 ? strength : 0.0;
  float breath = expression == 6 ? strength : 0.0;
  float smile = expression == 7 ? strength : 0.0;
  float tense = focus + effort + pain;
  float time = environment_cloud_time() + seed * 9.73;
  vec2 shift = vec2(0.0);
  if (brow) {
    // Inside ends drop with the blow, rise in fear. Keep the two arcs
    // slightly asymmetric, and anchor their outer ends at the temples.
    float side = sign(position.x);
    float inner = 0.5 - 2.0 * (uv.x + 6.0) * side;
    shift.x = -side * 0.0035 * tense * inner;
    shift.y = (0.004 + 0.009 * inner) * (alarm - tense) + 0.004 * smile +
              0.0016 * sin(1.47 * time + side);
  } else {
    int tone = int(uv.y + 0.5);
    float x = 4.0 * (uv.y - float(tone));
    float y = 4.0 * (uv.x + 3.0);
    if (tone == 4) {
      float corner = x * x;
      float open =
          effort + alarm + 0.47 * pain + breath * (0.58 + 0.35 * sin(4.5 * time));
      shift.y = (0.011 * smile - 0.005 * alarm - 0.003 * pain) * corner +
                open * (0.008 * y - 0.003) + 0.001 * focus;
      shift.x = x * (0.005 * smile + 0.002 * pain - 0.002 * breath);
      // A spoken word takes the lower lip down with the jaw. The upper one lifts a
      // little, and the corners draw in as the mouth grows round.
      float gap = spoken_gap(motion);
      shift.y += gap * sqrt(1.0 - 0.992 * corner) * (y < 0.0 ? -0.78 : 0.22);
      shift.x -= 0.30 * gap * x;
    } else {
      y += 0.16 * x * x;
      // Move the entire iris with its catchlight. The outside edge of
      // the sclera stays put. Short glances have a hold at either end.
      float mobile = 1.0 - smoothstep(0.78, 1.0, length(vec2(x, y)));
      float glance = smoothstep(0.56, 0.9, sin(time * 1.79)) -
                     smoothstep(0.66, 0.94, sin(time * 1.13 + 2.3));
      shift.x = mobile * glance * (0.005 - 0.004 * tense);
      shift.y = mobile * (0.0012 * cos(1.26 * time) + 0.0024 * alarm);
      shift.y += y * (0.003 * alarm - 0.004 * tense - 0.002 * smile);
    }
  }
  // Slide along the head in bind space. A flat offset would bury one
  // corner of a smile in the cheek as soon as the head turns.
  float depth = -dot(shift, normal.xy) / max(0.42, normal.z);
  return position + fade * vec3(shift, depth);
}
