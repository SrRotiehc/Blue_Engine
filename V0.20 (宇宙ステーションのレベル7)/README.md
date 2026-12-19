# TheRottenEngine (TRE) V0.20 · 宇宙ステーションのレベル7

The native Python module is now `tre`. Use `import tre` for calls like `tre.start()`, or `import tre as be` to keep existing `be.*` calls. Both imports share the same engine, camera and window. V0.15 and earlier use `BlueEngine`.

[Changes since V0.15](CHANGES.md) · [Native modules](Compilations/) · [Build from source](#build)

## Run a game

Use Linux x86_64, standard CPython with the GIL, SDL2 2.0.16 or newer, OpenGL 3.3 or newer and zlib. Copy the matching module beside the game script. Keep its filename. Both builds include the default TRE window icon. Set a custom icon with `be.windowIcon("icon.png")` after startup.

| CPython | Module in `Compilations/` |
| --- | --- |
| 3.11 | `tre.cpython-311-x86_64-linux-gnu.so` |
| 3.12 through 3.15 | `tre.abi3.so` |

There are no Python packages to install at runtime. The engine no longer embeds or executes `main.py`. NumPy, Pillow and nanobind are unnecessary on the player's machine. The version folder contains source code and tests. The CI artifact contains the tested binaries, checksums and license notices.

```python
import tre as be

be.start(960, 540, "TheRottenEngine V0.20")
try:
    be.ver()
    plane = be.loadModel()
    while be.running():
        if be.keyPressed("escape"):
            be.stop()
        plane.rotate(y=45 * be.deltaTime())
        plane.render()
        be.flip()
finally:
    be.quit()
```

Run `python3 model_lighting_demo.py` beside the extension, `animation_demo.py` and `Scout.gltf`. L, C and R toggle lighting, shadow casting and shadow reception on the right robot only.

## Model animation and editing

Run `python3 animation_demo.py` beside the extension and [Scout.gltf](Scout.gltf). Scout is one articulated model. Press 1 for idle, 2 to walk in place and 3 to wave. Space toggles pause, E extends the antenna, R resets it and Escape exits. The [demo](animation_demo.py) needs no extra packages.

### Switch clips without reloading

```python
import tre as be

be.start(960, 540, "Scout")
try:
    be.camera.pos(0, 1.8, 6)
    robot = be.loadModel("Scout.gltf")
    print(robot.animations())  # ['Idle', 'Walk', 'Wave']
    robot.playAnimation("Idle")
    while be.running():
        if be.keyPressed("escape"):
            break
        if be.keyPressed("space"):
            robot.playAnimation("Wave", loop=False, fade=0.2, restart=True)
        if robot.currentAnimation() != "Wave" or not robot.isAnimationPlaying():
            robot.playAnimation("Walk" if be.keyDown("w") else "Idle", fade=0.2)
        robot.render()
        be.flip()
finally:
    be.quit()
```

Each instance has an independent clock and pose. Use the exact names from `animations()`. Some exporters prefix clip names with the armature name. The engine assigns a name to unnamed clips and disambiguates duplicates.

| Method | Behavior |
| --- | --- |
| `playAnimation(name, loop=True, speed=1, fade=0, restart=False)` | Play or switch immediately. A positive fade blends from the current pose over that many seconds, even during another fade. Repeating the same active name updates speed and looping while keeping the current time. Set restart to replay from the start. |
| `currentAnimation()`, `isAnimationPlaying()` | Read the selected name and playback state. A one-shot holds its last pose and returns false when finished. |
| `pauseAnimation()`, `resumeAnimation()`, `stopAnimation()` | Pause preserves the pose. Stop clears the selection and restores the rest pose with any manual node edits. |
| `animationLength(name)`, `animationLength()` | Duration in seconds of a named clip or the selected one. |
| `animationTime()`, `animationTime(seconds)` | Get or seek within the selected clip. Seeking cancels a fade. |
| `animationSpeed()`, `animationSpeed(1.5)` | Get or set the positive playback multiplier. |
| `animationAuto(False)`, `updateAnimation(dt)` | Use your own clock, with elapsed time in seconds. Automatic advancement happens once at `flip()`, regardless of render count. A manual update skips that automatic step for this instance. |

### Create clips in code

Built-in shapes and OBJ files can also play user-defined clips. Each track takes a list of dictionaries. Start at zero with at least two strictly increasing times in seconds. Specify one or more of `pos`, `rotation` (XYZ degrees) and `scale` (three positive factors). Each property interpolates between its own keys and holds its nearest value outside that interval. Positions and scales use linear interpolation. Rotations take the shortest quaternion arc. Use intermediate keys for a full revolution.

```python
cube = be.loadModel("cube")
cube.addAnimation("Hover", [
    {"time": 0,   "pos": (0, 0, 0)},
    {"time": 0.5, "pos": (0, 0.6, 0)},
    {"time": 1,   "pos": (0, 0, 0)},
])
cube.playAnimation("Hover", speed=1.2)
```

The default track targets the virtual root `@model`. Supply `node="Head"` to animate one part of Scout. For a custom multi-part clip, call `addAnimation()` with the same name and a different node for each track. The longest track sets the duration. A custom track adds translation in parent coordinates, composes rotation after the rest rotation and multiplies the rest scale. Imported names and existing tracks are reserved.

### Edit the hierarchy and mesh at runtime

```python
print(robot.nodes(), robot.bones())
robot.setNode("Head", rotation=(0, 20, 0))
robot.setNode("Antenna", scale=(1, 1.4, 1))
print(robot.nodePosition("Beacon"))
robot.resetNode("Head")
robot.setNodeParent("Antenna", "Chest")
robot.resetHierarchy()
robot.resetNode()

# Taper a cube into a truncated pyramid. Edit all copies along UV seams.
points = cube.vertices()
cube.setVertices([(x*0.5, y, z*0.5) if y > 0 else (x, y, z) for x, y, z in points])
```

- `nodes()` includes the virtual root, joints, rigid pieces and grouping nodes. `bones()` lists skin joints. `nodePosition(name)` returns the posed origin in model space. `nodeParent(name)` returns the parent name or an empty string for the virtual root.
- `setNode(name, pos=(0,0,0), rotation=(0,0,0), scale=(1,1,1))` replaces a persistent local offset applied after sampling and blending. Children follow the node. `resetNode(name)` clears one offset and `resetNode()` clears all offsets.
- `setNodeParent(node, parent)` retains the local transform and tracks of the child. Its model-space pose can change. Cycles and moving the virtual root are rejected. `resetHierarchy()` restores the original parents.
- `vertices()` and `triangles()` return copies of bind positions and zero-based index triples. Use `vertices(posed=True)` for the currently deformed positions. All positions are model-local, before the instance's world transform.
- `setVertex(index, pos)` and `setVertices(points)` edit bind positions while preserving UVs, indices and skin weights. Prefer a batch for many edits. The shader computes flat face normals after geometry edits.
- `setMesh(vertices, triangles, uv=None)` replaces the topology of a single-part, single-material mesh without skin joints. UVs default to zero. For example, `cube.setMesh([(-1,0,0),(1,0,0),(0,1,0)], [(0,1,2)])` makes a triangle. `resetMesh()` restores the loaded geometry, normals and UVs.
- Changes are per instance and in memory. Automatic collider dimensions and centers follow mesh edits. Explicit collider parameters stay fixed. Playback and hierarchy edits affect appearance and shadows. Move the physics body separately for locomotion.

The importer reads node tracks and skin weights provided by Assimp. Use unique node names and bake constraints to transform keys when exporting. The player evaluates translation, quaternion rotation and scale. It uses linear blend skinning in the vertex shader when supported and uploads each changed pose once for both raster passes. The first edit of a static model reads its buffers back from the GPU. Morph targets, automatic root motion, source-specific spline curves and saving edited models to disk are outside this build.

## 3D physics

Physics is opt-in. Call `addPhysics()` on a loaded 3D model. Its existing position, rotation and scale define the collider. Keep a reference to every model you want to simulate, including the floor. Draw the objects normally. Physics runs independently of visibility.

```python
import tre as be

be.start(960, 540, "Jump")
try:
    floor = be.loadModel("cube", pos=(0, -1.25, 0), scale=(8, 0.5, 4))
    floor.addPhysics("static")
    ball = be.loadModel("sphere", pos=(0, 1.5, 0), color=(255, 110, 55))
    ball.addPhysics(mass=1, restitution=0.35, friction=0.4)

    while be.running():
        if be.keyPressed("escape"):
            break
        if be.keyPressed("space") and ball.isGrounded():
            ball.applyImpulse((0, 6, 0))
        floor.render()
        ball.render()
        be.flip()
finally:
    be.quit()
```

Run [physics_demo.py](physics_demo.py) next to the extension. Use A and D to accelerate the orange ball, Space to jump, R to reset and Escape to quit.

### Attach a body

```python
model.addPhysics(body="dynamic", collider="auto", mass=1.0, gravity=True,
                 friction=0.5, restitution=0.0, sensor=False, size=None, offset=None)
```

| Option | Behavior |
| --- | --- |
| `body="dynamic"` | Gravity, force and impacts change velocity. Mass must be positive. |
| `body="static"` | Fixed solid such as a floor or wall. You can reposition it directly. |
| `body="kinematic"` | Moves by velocity and can push dynamic bodies. Ignores forces and gravity. |
| `collider="auto"` | Uses a sphere for the built-in sphere and an oriented bounding box for other models. Override with `"sphere"` or `"box"`. |
| `size`, `offset` | Optional local triples. Size sets full positive dimensions. Offset sets the center relative to the model origin. Defaults use the mesh bounds, including off-center imported geometry. A sphere uses the largest scaled dimension as its diameter. Zero-thickness geometry gets a thickness of 0.02 world units. |
| `friction`, `restitution` | Values from 0 to 1. Pair friction is the geometric mean. The greater restitution sets bounce. Slow impacts settle. |
| `sensor=True` | Detect overlap without blocking movement. Use a static sensor for a stationary pickup or goal. |

### Control movement and query contacts

| Method | Behavior |
| --- | --- |
| `be.setGravity((0, -9.81, 0))`, `be.getGravity()` | Set or read world acceleration. Y points up. Distances are in world units and time is in seconds. |
| `model.gravity(False)`, `model.gravity()` | Disable or check the gravity flag on this model. Turning off gravity preserves velocity. |
| `model.velocity(2, 0, 0)`, `model.velocity()` | Set or read world velocity. A tuple is also accepted. Static bodies cannot be given velocity. |
| `model.applyImpulse((0, 6, 0))` | Instantly change dynamic velocity by impulse divided by mass. |
| `model.force((10, 0, 0))`, `model.force()` | Set or read a persistent force on a dynamic body. Pass `(0, 0, 0)` to stop applying it. |
| `model.collision(False)`, `model.collision()` | Disable or check collision detection and response. Motion continues. |
| `a.collidesWith(b)` | Check current contact or overlap, including sensors. Both models must have physics. A short impact may end before this query. |
| `model.isGrounded()` | Check current support against gravity. Sensors do not provide support. |
| `model.hasPhysics()`, `model.removePhysics()` | Inspect or detach the body. The pose stays intact. Remove before replacing a body. Unloading a model or quitting automatically detaches it. |

### Simulation clock and limits

The solver estimates both the initial speed and the speed after force and gravity when choosing collision substeps. The normal `flip()` advances physics once after presentation for the next frame. It uses the engine's capped frame delta and a fixed 1/120 s accumulator. For deterministic stepping, call `be.setPhysicsAuto(False)` and then `be.stepPhysics(dt)` with 0 to 1 second per call. Use `be.setPhysicsAuto(True)` to resume. A manual step suppresses automatic advancement at the next `flip()` even if auto mode is enabled. Rendering a model twice never steps it twice.

The native solver handles linear motion and contacts between oriented boxes and spheres. The broad phase sorts bounds on X before testing candidate pairs. Rotation follows the model's transform. Impacts do not generate angular velocity or torque. Concave meshes and capsules use simple proxy colliders. The solver takes up to 16 subdivisions per tick for speed. Extreme speeds or teleporting with `pos()` or `move()` can still skip thin obstacles. Use velocity for continuous movement.

## Raster lighting and shadows

3D lighting is enabled by default. The built-in GLSL 330 shaders use a directional sun, sky and ground ambient light, Blinn-Phong highlights, filtered shadow mapping and an approximate single bounce of diffuse light. The first raster pass stores depth, surface orientation and reflected color as seen from the sun. The camera pass uses this reflective shadow map to estimate nearby color bleed. No rays, path tracing, temporal reconstruction or frame generation are used.

Run [lighting_demo.py](lighting_demo.py) from this directory with the matching extension next to it. Press L to compare lighting with flat colors, R to reload [lighting.txt](lighting.txt), F11 for fullscreen and Escape to quit.

```python
import tre as be

be.start(1280, 720, "Lighting", resizable=False)
try:
    be.setResolution(960, 540)
    be.camera.pos(0, 2, 5)
    be.camera.pitch(18)
    floor = be.loadModel("cube", pos=(0, -0.6, 0), scale=(12, 0.2, 12))
    box = be.loadModel("cube", color=(220, 115, 55))
    while be.running():
        if be.keyPressed("escape"):
            break
        box.rotate(y=30 * be.deltaTime())
        floor.render()
        box.render()
        be.flip()
finally:
    be.quit()
```

Submit all 3D objects before drawing the HUD. The first visible HUD draw or `flip()` completes the 3D passes. A fully transparent or offscreen HUD can be skipped without closing a batch. Calls to `render()` capture transforms and keep their assets alive for that view. Changing cameras or calling `renderScene()` explicitly ends the current batch. Use `renderScene()` before reading the OpenGL framebuffer. Shadows are shared within each batch. The HUD always uses its own unlit shader.

### Skinning, instancing and HUD batching

Run [rendering_demo.py](rendering_demo.py) beside the module and Scout.gltf. Press **1** for GPU skinning, **2** for 3D instancing and **3** for HUD batching. Each key switches one feature on or off. The window title shows the number of bytes uploaded for animation and the 3D and HUD draw counts for a recent frame.

GPU skinning and instancing start enabled. The default HUD draws immediately so existing programs can read pixels right after drawing. Call `be.setHudBatching(True)` once after `start()` to batch normal HUD calls across a frame. To group just one list, call `be.renderHuds(items)` in immediate mode. The list is drawn before that call returns.

```python
# After be.start(), with the camera facing the origin.
be.camera.pos(0, 0, 6)
be.setHudBatching(True)
cube = be.loadModel("cube")
dot = be.loadHud("circle", size=(10, 10))
positions = [(-1.5, 0, 0), (0, 0, 0), (1.5, 0, 0)]
colors = [(255, 180, 65), (79, 215, 193), (100, 150, 255)]
while be.running():
    if be.keyPressed("escape"):
        break
    cube.renderInstances(positions, colors=colors)
    for i, tint in enumerate(colors):
        dot.render(pos=(20 + 16*i, 20), color=tint)
    be.flip()
    stats = be.renderStats()
```

- **Animation**. The CPU evaluates the hierarchy and sends the changed transforms to the vertex shader. The same pose drives positions and normals in both passes. Models with more than four influences on any vertex or a palette larger than the OpenGL texture buffer limit keep all their weights and use CPU deformation. `be.setGpuSkinning(False)` forces this path. An explicit `vertices(True)` query still computes posed geometry on the CPU.
- **Models**. Consecutive opaque submissions can share a draw if they share one mesh, pose, texture and normal map, have a single material and compatible lighting flags. Each instance can have a different transform and tint. Transparent and multi-material submissions retain their usual draw order. `be.setInstancing(False)` turns off merging. With global lighting disabled, single `render()` calls remain immediate. Use `renderInstances()` to group copies in this mode.
- **Copies**. Call `model.renderInstances(positions, rotations=None, scales=None, colors=None)` to reuse one loaded model, including an imported mesh, in its current pose. Pass absolute XYZ positions and optionally one XYZ rotation in degrees (0 to 360), positive XYZ scale or RGB triple (0 to 255) per position. Omitted values come from the model. Copies are visual only and leave its transform and physics body unchanged. Use separate models for independent animation clocks or colliders.
- **HUD**. The batch keeps each item's position, rotation, pivot, shape, opacity and color in submission order. Shapes can share a draw. Images can share a draw when they use the same texture object. A texture change, a subsequent 3D draw, `renderScene()`, `flip()` or `be.setHudBatching(False)` flushes pending items. Use `renderScene()` before reading pixels in batched mode. Both 3D and HUD batches split after 4,096 items.

Call `be.renderStats()` after `be.flip()` for the completed frame, or after `be.renderScene()` for work submitted so far. Counters reset for the next frame.

| Counter | What it measures |
| --- | --- |
| `draws3D`, `instancedDraws`, `instances` | Total 3D draw calls, the subset using instancing, and the number of copies in that subset. Camera and light passes count separately. A cached light map needs no new draw. |
| `shadowDraws`, `shadowPixels` | Draws in the light pass and texels cleared for its updates, summed over the frame. A reused map adds zero. A full 2048² update adds 4,194,304 texels. |
| `hudDraws`, `hudItems` | HUD draw calls and the number of visible items submitted through them. |
| `gpuPoses`, `cpuPoses`, `poseBytes` | Changed poses uploaded through each path and their combined position/normal or matrix payload in bytes. Excludes static geometry, binding weights, indices and instance streams. |

### Edit lighting.txt

At startup the engine reads `lighting.txt` from the current working directory if present. The embedded defaults match the supplied file. Use `be.loadLighting()` to reload it or `be.loadLighting("levels/night.txt")` to load another preset. Missing keys take their built-in defaults. An invalid setting raises ValueError with its line number and leaves the previous preset active. Use `be.setLighting(False)` for the original unlit colors or `be.setLighting(True)` to enable the current lighting preset.

| Settings | Meaning |
| --- | --- |
| `enabled`, `shadows`, `normal_maps` | Independent true/false switches. |
| `sun_direction`, `sun_color`, `sun_intensity` | Nonzero world vector **toward** the sun, RGB and strength from 0 to 32. Y points up. |
| `sky_color`, `ground_color`, `ambient` | Hemisphere colors and ambient intensity from 0 to 8. Colors use three space-separated values from 0 to 255. |
| `indirect`, `bounce_radius` | Bounce strength from 0 to 4 and search radius from 0.01 to 100 world units. Set `indirect = 0` to skip the gather. This approximation only sees surfaces visible from the light and can leak color through thin geometry. |
| `specular`, `shininess`, `exposure` | Highlight strength from 0 to 8, exponent from 1 to 512, brightness multiplier from 0 to 16. |
| `normal_strength` | Tangent-space XY multiplier from 0 to 8. |
| `shadow_size`, `shadow_distance` | Map width in texels, a power of two from 128 to 4096, and half-width of camera-centered coverage from 0.1 to 5000 world units. Shadows fade near the boundary. |
| `shadow_filter`, `shadow_bias`, `shadow_strength` | PCF radius 0, 1 or 2, depth bias from 0 to 16 and direct-light attenuation from 0 to 1. |

The renderer tests each submitted mesh against the camera and light volumes independently. An object outside the camera can still cast shadows. For unchanged light passes, the engine reuses the previous map. It checks camera position, lighting settings, the ordered list of casters, material and mesh revisions, pose, transparency, color and shade. Rotating the camera in place can reuse the map. For stationary cameras, a moving or animated caster updates the rectangle covering its previous and current projections. The renderer clears that part of the depth map and redraws all casters intersecting it, preserving submission order and indirect lighting. A camera translation, a lighting reload or a change covering at least 75% of the map triggers a full update. Unchanged skin matrices reuse the previous GPU pose. A pose outside both the camera and light volumes is uploaded only when needed. Keep persistent models loaded across frames and avoid reloading identical lighting settings in the game loop.

With shadows enabled and `indirect = 0`, the light pass needs only depth. At 2048 × 2048 this avoids allocating 24 MiB of color and normal attachments. Fully opaque batches also skip the alpha discard in the shader. Effects and quality settings stay enabled by default.

For a lower GPU cost start with `shadow_size = 1024`, `shadow_filter = 1` and `indirect = 0`. Setting both `shadows = false` and `indirect = 0` skips the light pass.

### Normals and materials

Use `be.loadModel("cube", texture="wall.png", normalMap="wall_normal.png")` for an RGB tangent-space normal map (+Y, OpenGL convention). The engine builds a tangent frame from UV derivatives. Supply valid UVs. The native OBJ loader supports independent `vn` indices, including negative indices, and MTL `norm` or `map_Kn` entries. Assimp materials use the normals slot on the same UV channel as the base color. An explicit base texture overrides imported material maps. Supply `normalMap=` as well if needed. Models without vertex normals use flat face normals. Rounded built-ins have smooth normals. Node transforms and nonuniform model scaling use inverse-transpose normal transforms.

### Disable lighting for one model

Keep global lighting enabled. To draw a marker using its own color and texture and leave it out of the light pass, use these settings after `be.start()`.

```python
marker = be.loadModel("cube", color=(255, 175, 60),
                      lit=False, castShadow=False, receiveShadow=False)

# Apply the same settings to an existing object.
marker.lighting(False)
marker.castShadow(False)
marker.receiveShadow(False)
```

Each switch is independent. Set it to `True` to restore that behavior on subsequent draws.

| Option on load | Method | Effect when disabled |
| --- | --- | --- |
| `lit=False` | `model.lighting(False)` | Draw with the base texture, material color, tint and global shade. Skip lighting, normal mapping and shadow reception in the camera pass. The object can still cast a shadow. |
| `castShadow=False` | `model.castShadow(False)` | Leave this model out of the light pass, including its contribution to reflected light. Other objects keep their shadows. |
| `receiveShadow=False` | `model.receiveShadow(False)` | Keep the model lit and skip direct shadow attenuation. Indirect lighting remains enabled when configured. |

These controls apply to built-in shapes, imported models, animations and copies drawn with `renderInstances()`. They leave other models sharing the mesh unchanged. With `transparent=True`, texels with alpha at or below 0.5 do not enter the light pass.

## Internal resolution

Use `be.setResolution(1280, 720)` after startup and before drawing a frame. This sets the pixel grid for the 3D camera, HUD and `mousePosXY()`. `be.resolution()` reads it. The setting persists across windowed, fullscreen, borderless and exclusive transitions. The image is fitted to the drawable with a linear framebuffer copy and black bars where needed. Mouse coordinates in the bars are outside the HUD. `be.setResolution()` restores automatic matching to the drawable.

The operating system window size is independent. Use `be.windowSize(1280, 720)` to resize the actual window or `be.windowMode("exclusive", 1920, 1080, 144)` to request a supported display mode. For example, a game can render at 1280 by 720 in a 1920 by 1080 fullscreen desktop without switching monitor modes.

## Window controls

`resizable` controls manual resizing only. F11, Alt+Enter and `toggleFullscreen()` work with fixed and resizable windows. They return to the saved window position, size and borders, then reuse the last fullscreen mode. The initial shortcut selects desktop fullscreen.

```python
import tre as be

be.start(960, 540, "Game", resizable=False, mode="fullscreen", monitor=0)
try:
    while be.running():
        if be.keyPressed("1"):
            be.windowMode("windowed")
        if be.keyPressed("2"):
            be.windowMode("fullscreen")
        if be.keyPressed("3"):
            be.windowMode("borderless")
        if be.keyPressed("4"):
            be.windowMode("exclusive")
        be.flip()
finally:
    be.quit()
```

| Mode | Behavior |
| --- | --- |
| `windowed` (default) | Ordinary window. Use `bordered=False` for a smaller undecorated window or `maximized=True` to start maximized. |
| `fullscreen` | SDL desktop fullscreen at the current desktop resolution. |
| `borderless` | Undecorated regular window sized to the monitor bounds. Panels and placement follow desktop policy. |
| `exclusive` | Requests an SDL fullscreen display mode. Omit both dimensions for the desktop resolution, or supply a supported width and height and optionally `refresh=144` in Hz. |

Call `windowMode()` to read the selected mode. `monitorCount()` returns the number of displays. Indices start at zero. `displayModes()` lists (width, height, Hz) tuples for the current display, or pass a monitor index. A refresh of zero uses the default. For example, use `be.windowMode("exclusive", 1920, 1080, 144)` only when listed. Unsupported combinations raise ValueError. By default the window is 1600 by 800, fixed and bordered on monitor 0, with the title "TheRottenEngine".

| Call | Effect |
| --- | --- |
| `windowSize(960, 540)` | Resize even a fixed window or request a supported exclusive resolution. Desktop modes follow the monitor. |
| `windowPosition(40, 80)`, `windowCenter()` | Move or center a window in windowed mode. |
| `windowMonitor(1)` | Move to another display. Returning from fullscreen restores the original window location. |
| `windowBordered(False)`, `windowResizable(True)` | Change the windowed preferences, including while fullscreen. |
| `windowLimits((320, 180), (1920, 1080))` | Set minimum and maximum window dimensions. Call without arguments to reset. |
| `windowAspect(16/9)` | Fit height to width within the limits on windowed resize. Call without arguments to unlock. |
| `windowMaximize()`, `windowMinimize()`, `windowRestore()` | Request a window state change. Maximization requires windowed mode. |
| `windowHide()`, `windowShow()`, `windowFocus()` | Hide, show or raise the window. |
| `windowTitle("Game")`, `windowIcon("icon.png")` | Set title and icon using the engine image loader. |
| `windowAlwaysOnTop(True)`, `windowOpacity(0.85)` | Request topmost placement or uniform opacity from 0 to 1. This applies to the entire window, including the HUD. |

Read size, position, monitor, border and resize preferences or opacity by calling the same function without arguments. SDL2 2.0.16 or newer is required. Compositors, particularly Wayland, may ignore placement, focus, icon, stacking or maximization requests and emulate exclusive fullscreen. Opacity can raise RuntimeError on unsupported backends. Per-pixel desktop transparency is unavailable.

## What changed

- `src/Obj.cpp` reads OBJ positions, UVs and faces into interleaved float vertices and 32-bit indices. It preserves UV seams, negative indices, polygon fans and repeat wrapping for tiled UVs. The native reader now associates faces with their MTL materials.
- `src/Image.cpp` owns the RGBA8 storage for models and HUDs. It extends edge colors by two pixels without changing alpha. Texture uploads release CPU buffers once OpenGL has copied them.
- `src/Png.cpp` handles PNG chunks, CRCs, filters, palettes, transparency and Adam7 in the engine. It uses zlib for DEFLATE. `src/Jpeg.cpp` decodes JPEG into the same storage with libjpeg-turbo.
- `flip()` accumulates SDL input in C++ and measures frame time after the frame limiter. Only an explicit call to `_pollRaw()` constructs a Python list of event tuples. The first frame uses 1/60 second and subsequent deltas are capped at 0.1 seconds.
- `src/Gpu.cpp` implements Linux PCI discovery, PRIME selection and restoration of the previous environment. Select a GPU with `setGPU(index)` before `start()`. Use `gpuName()` after startup to check the renderer.

## Built-in shapes

After `start()`, pass a shape name to `loadModel` or `loadHud`. Both return the same objects as their file-based counterparts. The following example runs without any asset files.

```python
import tre as be

be.start(960, 540, "Built-in shapes")
try:
    cube = be.loadModel("cube", scale=2, rotation=(25, 35, 0), color=(64, 155, 255))
    dot = be.loadHud("circle", pos=(24, 24), size=(48, 48), color=(255, 185, 60))
    while be.running():
        if be.keyPressed("escape"):
            break
        cube.rotate(y=45 * be.deltaTime())
        cube.render()
        dot.render()
        be.flip()
finally:
    be.quit()
```

### 3D models

| Name | Dimensions at scale 1 |
| --- | --- |
| `cube` or `box` | Unit cube. Use `scale=(2, 1, 3)` for a rectangular box. |
| `sphere` | Diameter 1 |
| `cylinder`, `cone` | Diameter 1, height 1, vertical Y axis |
| `pyramid` | Square base with side 1, height 1 |
| `capsule` | Diameter 0.5, total height 1 along Y |
| `torus` | Outer diameter 1, tube diameter 0.25, ring in the XZ plane |
| `plane`, `quad` or `square` | Unit square in the XY plane |
| `circle`, `triangle` | Flat shapes in a unit square in the XY plane |

Models are centered on the origin. Use `pos`, `scale` and `rotation` as usual. A cube viewed straight on looks square. Rotate it or call `be.setWireframe(True)` to inspect its triangles. Lighting is enabled by default. Instances of the same shape share the GPU mesh until an instance needs its own pose or edited geometry.

Every shape has UV coordinates. For example, `be.loadModel("cube", texture="brick.png")` maps the entire image onto each face. An explicit primitive texture must exist. `be.loadModel("plane", texture="photo.jpg")` fits the image into a square. `be.loadModel(texture="photo.jpg")` retains the image's aspect ratio. The original blank `be.loadModel()` still becomes invisible with `transparent=True`.

### HUD shapes

| Name | Default size in pixels |
| --- | --- |
| `circle`, `ring`, `square` | 64 × 64 |
| `capsule` | 128 × 64 |
| `line` | 128 × 2, or a segment between two points |
| `polygon` | Bounding box of three required points |

Coordinates are in render pixels from the top left, with Y increasing downward. Create the shapes once after `be.start()`. Draw them after the 3D models and before `be.flip()`.

```python
marker = be.loadHud("polygon", points=[(40, 100), (150, 50), (110, 140)], color=(46, 207, 172))
stroke = be.loadHud("line", points=[(180, 125), (310, 60)], thickness=6, color=(255, 197, 95))
bar = be.loadHud("capsule", pos=(350, 75), size=(180, 40), color=(98, 162, 255))

# Inside the game loop
marker.render()
stroke.render()
bar.render()
```

- `polygon` fills exactly three distinct, non-collinear vertices. Either winding order works. Supply the vertices as a list or tuple of `(x, y)` pairs.
- `line` connects two distinct endpoints with flat ends. Without points, it starts horizontally. Its size is (length, thickness). Use `stroke.thickness(4)` to change the width in pixels without moving the endpoints.
- `capsule` fits semicircular ends to the shorter dimension. A tall size gives a vertical capsule and equal dimensions give a circle.

Read the current screen coordinates with `marker.points()` or `stroke.points()`. Replace them with `marker.points([(30, 20), (80, 35), (50, 90)])` or update and draw in one call with `stroke.render(points=[(10, 20), (90, 50)], thickness=3)`. New points set the position, dimensions and direction, and reset the extra rotation. Line thickness is preserved.

When combined with points, `size` overrides the dimensions, `thickness` sets the final line width, and `pos` places the top-left corner of the unrotated quad. For a line, rotation is relative to the direction defined by the endpoints. `imageSize()` returns the original pixel dimensions. Use `opacity` to fade any shape. Its outline is preserved with `transparent=False`.

The `triangle` and `ellipse` HUD presets have been removed. Use `polygon` with explicit points for a triangular HUD. `loadModel("triangle")` still creates a 3D model.

### Rotate HUD shapes and images

Each HUD has a rotation in degrees. Positive angles turn counterclockwise. `rotation=` and `.rotation(degrees)` set an angle from 0 to 360. `.rotate(degrees)` adds a signed turn, so it accepts negative values and multiple revolutions. `.rotation()` reads the current angle, with 360 wrapped to 0.

Use `square` for a rectangle by choosing unequal dimensions. For a diamond, rotate an equal-sided square by 45 degrees.

```python
# Create once after be.start()
panel = be.loadHud("square", pos=(40, 80), size=(160, 60))
tile = be.loadHud("square", pos=(260, 70), size=(80, 80), rotation=45)
needle = be.loadHud("line", points=[(500, 110), (570, 110)], thickness=5, pivot=(0, 0.5))

# Inside the game loop
panel.render()
tile.render()
needle.rotate(-90 * be.deltaTime())
needle.render()
```

By default the pivot is the center, `(0.5, 0.5)`. The two fractions run from 0 to 1 across the original width and height. Use `(0, 0)` for the top-left corner or `(0, 0.5)` for a line's first endpoint. The pivot follows changes in size. `pos()` still returns the top-left corner before rotation. For a square with side length `s` at 45 degrees, the visible width and height are both `s * sqrt(2)`.

Read or set the pivot with `hud.pivot()` or `hud.pivot((0.5, 1))`. You can also pass `pivot=` to `loadHud`, `render`, `rotation` and `rotate`. A new pivot stays in effect until changed and applies to the entire current angle. For example, `panel.render(rotation=30, pivot=(0, 0))` draws the panel around its top-left corner. The same controls apply to images. A solid circle or ring looks unchanged when rotated around its center.

### Color and file paths

Both loaders take an optional `color=(r, g, b)` with values from 0 to 255. White is the default. Read it with `.color()` and change it with `.color((255, 80, 0))`. A HUD also accepts `hud.render(color=(0, 220, 140))`, which keeps the new color. Color multiplies texture and material colors. The global `setShade` still applies to 3D models only.

Only the bare names above select built-in shapes, ignoring ASCII case. File paths such as `cube.obj`, `circle.png` and `assets/cube.glb` use the file loaders. For a file named exactly `cube` or `circle` in the working directory, pass `./cube` or `./circle`.

## Load models and textures

Use `loadModel()` after `start()`. Its first argument keeps the name `obj` for compatibility and accepts any supported model path. The filename extension selects the importer. For Blender, export a GLB with UVs and base color textures to keep the scene in one file.

```python
scene = be.loadModel("assets/room.glb")
car = be.loadModel(obj="assets/car.fbx", texture="paint.dds")
sign = be.loadModel("assets/sign.obj", transparent=True)
poster = be.loadModel(texture="poster.webp")
icon = be.loadHud("icon.ktx2", pos=(16, 16))
```

Each call returns one model or HUD. Draw it with `.render()`. The model's position, scale and rotation affect all of its parts together.

| Model | Geometry and color |
| --- | --- |
| OBJ + MTL | Native OBJ reader. Supports `mtllib`, `usemtl`, `map_Kd`, `Kd`, `d` and `Tr`. Place the MTL and images alongside the model or in subdirectories. |
| glTF 2.0 / GLB | Mesh instances, node and skeletal animation, texture coordinates, base color factors and images. External buffers, data URIs and embedded GLB images are supported. |
| FBX / COLLADA (.dae) / 3DS | Triangle geometry, node transforms, diffuse images and animation channels when supplied by the importer. |
| PLY / STL | Triangle geometry. PLY can supply UVs for an explicit texture. STL has no standard UV channel. |

Assimp imports the non-OBJ formats. The engine uses positions, texture coordinates and triangle indices. It retains node hierarchies, animation channels and skin bindings. Vertex colors and additional PBR material channels are outside this build. Export plain meshes without Draco compression. If an asset appears too large or small, set the model's `scale` to match its units.

### Texture selection

- With no explicit texture, each material uses its own base color or diffuse texture if available. The engine shares repeated images within the model and draws material ranges from a single vertex and index buffer.
- Passing `texture=` replaces the imported color and texture for every part. An image needs UV coordinates. Use `transparent=True` to enable alpha blending and material opacity.
- Keep automatically referenced files inside the model directory or its subdirectories. A texture path supplied directly to Python is relative to the game's working directory or absolute.
- A missing optional image leaves the model visible with its color. Invalid geometry, HUD images and standalone plane textures raise `RuntimeError`.

### Supported texture files

| Format | Supported data |
| --- | --- |
| PNG | Grayscale, RGB, indexed, grayscale with alpha and RGBA, including interlaced images |
| JPEG | Grayscale and RGB/YCbCr, baseline and progressive |
| BMP | Uncompressed 24-bit and 32-bit RGB |
| TGA | 24-bit and 32-bit true color, uncompressed or RLE |
| WebP | Static, lossy or lossless, including alpha |
| DDS | Legacy or DX10 header, common 8-bit uncompressed channels and BC1–BC7 blocks, including DXT1, DXT3 and DXT5 |
| KTX / KTX2 | Little-endian 2D textures with common unsigned 8-bit channels or BC blocks. No Basis Universal, supercompression, ASTC or ETC. |
| Radiance HDR | Y-major RGBE data, flat or scanline RLE. Converted to 8-bit sRGB for display. |

`loadModel` and `loadHud` share the same RGBA8 pipeline. For DDS and KTX, the engine decodes the largest 2D mip level on the CPU. Cube maps, arrays and volume textures are unsupported. BC4 and BC5 use unsigned channels. HDR and BC6H lose values outside the display range. This build does not provide HDR lighting. The maximum encoded image size is 256 MiB. A decoded image can contain up to 67,108,864 pixels, subject to the OpenGL driver limit per dimension.

## Play sounds

`loadSound(path)` decodes a WAV, AIFF, MP3, FLAC or Ogg Vorbis file and returns a reusable `Sound`. Use a string path. The engine accepts mono and stereo audio. Call `playSound(sound, volume=1.0, loop=False)` once per trigger. It starts a new playback immediately and returns a `Playback` handle. Changing a Python variable alone has no effect on a playing sound. Pass its new value to `setSoundVolume`.

```python
import tre as be

be.start(960, 540, "Sound test")
try:
    music = be.loadSound("music.ogg")
    click = be.loadSound("click.wav")
    volume = 0.5
    track = be.playSound(music, volume=volume, loop=True)
    while be.running():
        if be.keyPressed("escape"):
            break
        if be.keyPressed("space"):
            be.playSound(click, volume=0.8)
        if be.keyPressed("p"):
            if be.isSoundPaused(track):
                be.resumeSound(track)
            else:
                be.pauseSound(track)
        if be.keyPressed("up") or be.keyPressed("down"):
            step = 0.1 if be.keyPressed("up") else -0.1
            volume = max(0.0, min(1.0, volume + step))
            be.setSoundVolume(track, volume)
        be.flip()
finally:
    be.quit()
```

Use a `Playback` to control one instance or pass the `Sound` to control all its current instances. Future plays always use the volume passed to `playSound`. All volumes must be finite numbers from `0.0` (silent) to `1.0` (full level).

| Function | Effect |
| --- | --- |
| `setSoundVolume(target, volume)` | Change the level during playback or while paused. |
| `pauseSound(target)`, `resumeSound(target)` | Freeze and continue from the same sample. |
| `stopSound(target)` | End playback. A new play starts at the beginning. |
| `isSoundPlaying(target)`, `isSoundPaused(target)` | Check whether any matching instance is playing or paused, respectively. |
| `setMasterVolume(volume)`, `getMasterVolume()` | Set or read the multiplier applied to all sounds. The default is 1.0. |
| `stopAllSounds()` | Stop all playing and paused instances. |
| `sound.duration()`, `sound.unload()` | Read the length in seconds, or stop all copies and release this sound's PCM data. |

The SDL2 output opens on the first play. Loading and playback also work without a window. The mixer runs independently of `flip()` and supports up to 64 simultaneous instances, including paused ones. A further play raises `RuntimeError` until a channel becomes free. Completed handles cannot affect subsequent plays. `quit()` closes the device, stops all playback and resets master volume. Loaded sounds remain reusable until unloaded or released.

Files are decoded into memory at their original sample rate. The limits per sound are 128 MiB encoded and 256 MiB of float PCM. For example, a stereo track at 48 kHz uses about 22 MiB per minute. The mixer converts to 48 kHz stereo and clips the sum to the output range. Source audio at 48 kHz skips interpolation. Muted sounds still advance and finish on schedule. Lower the master volume when layering many loud sounds. Ogg Opus, AAC and streaming are outside this build.

## Build

Use a compiler with C++17 floating-point `std::from_chars`, CMake 3.26+, pkg-config, CPython 3.11 and 3.12 with headers, SDL2, OpenGL, zlib, Assimp 5.2 or newer, libwebp and the TurboJPEG development files. Install the native development packages for your distribution.

- Fedora — `sudo dnf install gcc-c++ cmake pkgconf-pkg-config SDL2-devel mesa-libGL-devel zlib-ng-compat-devel turbojpeg-devel assimp-devel libwebp-devel`
- Debian or Ubuntu — `sudo apt install build-essential cmake pkg-config libsdl2-dev libgl-dev zlib1g-dev libturbojpeg0-dev libassimp-dev libwebp-dev`

The first configure downloads the four pinned [dr_libs](https://github.com/mackron/dr_libs) and [stb_vorbis](https://github.com/nothings/stb) source files to `.build/audio-codecs/`. CMake verifies their SHA-256 checksums. To build offline, place the files listed in `cmake/AudioCodecs.cmake` in that directory first. Both Python modules include the audio decoders. Games require no additional audio libraries beyond SDL2.

From the V0.20 directory, run the following with both Python interpreters available.

```bash
python3.12 -m pip install nanobind==3.1.0
bash Build.sh
python3.12 -I -S smoke.py
python3.12 -I -S tests/formats.py
python3.12 -I -S tests/primitives.py
python3.12 -I -S tests/physics.py
python3.12 -I -S tests/animation.py
python3.12 -I -S tests/rendering.py
python3.12 -I -S tests/regressions.py
python3.12 -I -S tests/audio.py
```

You can also pass two interpreter paths to `bash Build.sh /path/to/python3.11 /path/to/python3.12`. The builder checks which file each available interpreter loads with Python site packages disabled. Use a graphical session for the rendering test, or run `xvfb-run -a python3.12 -I -S smoke.py --events` with Mesa and Xvfb for the automated input checks.

The audio test captures SDL output to a temporary file and checks levels, pause continuity, channel reuse and cleanup. CI also generates five short tone fixtures with FFmpeg for the decoder tests. FFmpeg is only used for generating test files.

Local builds normally link the system Assimp, WebP and TurboJPEG shared libraries. Install their matching runtimes when distributing those builds. The [Linux workflow](../.github/workflows/v020.yml) builds position-independent archives of Assimp 6.0.6, the libwebp 1.6.0 decoder and libjpeg-turbo 3.2.2 into both modules. It checks that the resulting binaries can run without these shared libraries. The BC decoder is the unmodified [bcdec 0.985](https://github.com/iOrange/bcdec/tree/80859ed3b7afb1c527a2a99d70c61457bea72d0c) header.

This software is based in part on the work of the Independent JPEG Group. See [third-party notices](Compilations/THIRD_PARTY_NOTICES.txt).
