# Quadruped rendering

Horse and elephant now share the same high-level flow:

1. **Authoring:** each species defines a `SpeciesManifest` with:
    - topology from `skeleton_factory`
    - whole-mesh node graphs from `mesh_graph`
    - clip metadata for BPAT baking
2. **Build time:** `tools/bpat_baker` walks the manifest and writes:
    - `*.bpat` animation palettes
    - `*_full.bprm` and `*_minimal.bprm` meshes
3. **Runtime:** prepare code only resolves:
    - current animation state
    - clip phase
    - grounded world transform
    - role colors

Runtime quadruped prep must not rebuild species meshes or evaluate per-bone pose trees just to render. It should emit a `CreatureRenderRequest` plus any shadow/prewarm metadata and let the shared creature pipeline pull the baked clip and mesh data.

## Adding a new quadruped species

1. Add a manifest in `render/<species>/<species>_manifest.cpp`.
2. Reuse `Quadruped::MeshNode` shapes for the whole-mesh LODs.
3. Provide clip descriptors and a bake callback for BPAT generation.
4. Expose the manifest through the species spec/asset registry.
5. Wire the species runtime prep to emit a shared quadruped request instead of a species-specific render batch path.

## Reviewing animal animation changes

Build `wildlife_preview` and run it with `QT_QPA_PLATFORM=offscreen` to render
contact sheets from the actual mesh and bake recipe:

```sh
cmake --build build --target wildlife_preview
QT_QPA_PLATFORM=offscreen build/bin/wildlife_preview wolf /tmp/animals bite 8 side
QT_QPA_PLATFORM=offscreen build/bin/wildlife_preview sheep /tmp/animals run 8 quarter
QT_QPA_PLATFORM=offscreen build/bin/wildlife_preview horse /tmp/animals fight 8 quarter
QT_QPA_PLATFORM=offscreen build/bin/wildlife_preview elephant /tmp/animals die 8 quarter
```

An empty clip argument renders every clip. Views are `side`, `quarter`, and
`front`. One-shot sheets include the final frame, so compare `die` at 100% with
`dead` to catch corpse transition jumps. Build `bake_creature_assets` after
editing a recipe or mesh; runtime reads these generated caches.
