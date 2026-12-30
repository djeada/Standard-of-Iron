// The edge of a road is ragged. These say how far in it can reach, in shares of the
// strip along its rim: up to the clumps of the meadow on a country road, less where it
// is paved. It ends softly over so much to either side.
const float k_paved_edge_reach = 0.74;
const float k_road_edge_reach = 0.88;
const float k_road_edge_softness = 0.085;

// From here on nothing of the ground can be seen through a road.
float road_solid_from(int surface_kind) {
  return (surface_kind == 2 ? k_paved_edge_reach : k_road_edge_reach) +
         k_road_edge_softness;
}
