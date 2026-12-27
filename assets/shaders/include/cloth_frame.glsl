// Hung cloth carries the place of every thread in its texture coordinate: how far it
// lies from the middle of the sheet and how far along it, counted from the free hem.
// Sixteen steps of 16 on the first say how loose it hangs, an offset on the second
// whether it is dyed. Written by building_sheet_mesh.
const float k_cloth_undyed = 64.0;
const float k_cloth_dyed = 192.0;
const float k_cloth_stride = 16.0;

bool soi_is_hung_cloth(vec2 frame) {
  return frame.y > k_cloth_undyed * 0.5;
}

// How freely the wind moves this place, from 0 to 1. Leaves the thread itself in
// `frame`.
float soi_cloth_looseness(inout vec2 frame) {
  float notch = floor((frame.x + 0.5 * k_cloth_stride) / k_cloth_stride);
  frame.x -= notch * k_cloth_stride;
  return notch / 15.0;
}
