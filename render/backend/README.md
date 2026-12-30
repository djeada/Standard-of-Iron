# Backend Module Structure

This directory contains the modular implementation of the OpenGL rendering backend.

## Architecture

Start with [the frame overview](../../docs/RENDERING_ARCHITECTURE.md).
`backend.h` declares the OpenGL backend. `Backend::execute_scene()` in
`backend.cpp` sets up the frame, runs shadow passes and plays the prepared
draw batches.

- `frame_data.h` packs the camera or light matrix for the shared GLSL block.
  Keep the layout consistent with `assets/shaders/include/frame_data.glsl`.
- `directional_shadow_pass.cpp` owns the cascade targets, samplers and static
  shadow cache. The fitting and culling calculations live in `shadow_cascade_fit.h`.
- `mesh_command_executor.cpp` selects building instances. `building_upload.h`
  packs their rows and `mesh_instancing_pipeline.cpp` switches the vertex
  array between the colour and shadow layouts.
- `creature_frame.cpp` gathers people and animals without OpenGL.
  `creature_pipeline.cpp` draws them in the picture and in shadow maps.
- The terrain, vegetation, water, cylinder and effects pipelines handle the
  remaining scenery and effects. `post_process_pipeline.cpp` resolves the
  scene to the output framebuffer.

## Naming Conventions

Use the shader declaration's exact spelling in `uniform_handle()`,
`optional_uniform_handle()` and `set_uniform()`, for example `u_view_proj`.

Run the check from the repository root.

```bash
python3 scripts/validate_shader_uniforms.py
```

The script compares literal lookups across the backend with declarations in
shader files, shared includes and embedded GLSL. It flags undeclared required
names and spelling mismatches even for optional handles. It does not resolve
dynamically constructed names or verify which uniforms a particular linked
program exposes.

## Adding New Pipelines

1. Inherit from `IPipeline` interface
2. Implement `initialize()`, `shutdown()`, `cacheUniforms()`, `is_initialized()`
    - Own every GL object through a handle from `render/gl/gl_handle.h`
      (`BufferHandle::create()`, `.id()`, `.reset()`). Reset handles in
      `shutdown()`. `scripts/check-gl-ownership.py` rejects raw `glGen*`/`glDelete*`.
3. Add validation to ensure uniform names match shader files
4. Document any shader dependencies
5. Update this README with the new pipeline

## Debugging

1. Check shader compilation errors in console
2. Run `validate_shader_uniforms.py` to find naming mismatches
3. Enable OpenGL debug output
4. Verify VAO/VBO bindings are correct
5. Check uniform locations aren't `InvalidUniform` (-1)
