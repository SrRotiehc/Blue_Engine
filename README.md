<table>
  <tr>
    <td>
      <h1>TheRottenEngine (TRE)</h1>
      <p><strong>V0.20 · 宇宙ステーションのレベル7</strong></p>
      <p>A 3D engine for Python by SrRotiehc. Write game logic in Python and use a native C++17 module for graphics, input, model animation, physics and audio. TRE uses OpenGL 3.3 and SDL2 on Linux x86_64.</p>
    </td>
    <td><img src="TRE_logo.png" width="170" alt="TheRottenEngine logo"></td>
  </tr>
</table>

[Get the modules](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/Compilations/) · [Read the V0.20 guide](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/README.md) · [Changes since V0.15](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/CHANGES.md) · [Compile](#compile)

## Install

Use standard CPython with the GIL, SDL2 2.0.16 or newer, zlib and an OpenGL 3.3 driver. Copy the matching file from [Compilations](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/Compilations/) into your game directory. Keep its filename. You can place both files side by side.

| Python | Linux x86_64 extension |
| --- | --- |
| 3.11 | `tre.cpython-311-x86_64-linux-gnu.so` |
| 3.12, 3.13, 3.14, 3.15 | `tre.abi3.so` |

The V0.20 binaries include the model importers and image and audio decoders. No Python packages are needed at runtime. Run `sha256sum -c SHA256SUMS` inside the compilation directory to verify both files.

## Your first scene

Save this script beside the module and run it with Python. The cube rotates at 60 degrees per second. Press Escape to exit or F11 to switch fullscreen modes.

```python
import tre

tre.start(960, 540)
try:
    cube = tre.loadModel("cube", color=(255, 156, 54), rotation=(20, 0, 0))
    while tre.running():
        if tre.keyPressed("escape"):
            break
        cube.rotate(y=60 * tre.deltaTime())
        cube.render()
        tre.flip()
finally:
    tre.quit()
```

### Moving from BlueEngine V0.15

Replace `import BlueEngine as be` with the following line to keep the `be.*` calls in your game.

```python
import tre as be
```

Use the new binary. Renaming an old extension leaves its Python entry point unchanged. Run `python3 -c 'import tre as be; print(be.__file__); be.ver()'` to check the module and its version.

Lighting is enabled by default. To keep the older flat look, call `be.setLighting(False)` after `be.start()`. For a single model, use `be.loadModel("cube", lit=False, castShadow=False, receiveShadow=False)`. If you read pixels with OpenGL, call `be.renderScene()` before the readback. See the [migration notes](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/CHANGES.md) for changes to fullscreen shortcuts, image loading and render order.

## Examples

Run the demos from the V0.20 folder. For a local checkout on Linux, run `PYTHONPATH=Compilations python3 animation_demo.py` to load the module without copying it. Keep `Scout.gltf` and the other example files together.

| Example | Controls |
| --- | --- |
| [Animation and model editing](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/animation_demo.py) | 1, 2 and 3 switch clips. Space pauses, E extends the antenna and R resets it. |
| [Lighting and shadows](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/lighting_demo.py) | L toggles lighting and R reloads [lighting.txt](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/lighting.txt). |
| [Lighting on one model](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/model_lighting_demo.py) | L, C and R switch lighting, casting and reception on the right robot. |
| [Physics](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/physics_demo.py) | A and D move, Space jumps and R resets the scene. |
| [Rendering](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/rendering_demo.py) | 1, 2 and 3 toggle GPU skinning, instancing and HUD batching. |

## API guide

| Topic | Guide |
| --- | --- |
| Assets | [3D files and textures](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/README.md#load-models-and-textures) · [Built-in shapes](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/README.md#built-in-shapes) · [HUD and pivots](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/README.md#hud-shapes) |
| Motion | [Animations and mesh editing](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/README.md#model-animation-and-editing) · [Physics](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/README.md#3d-physics) |
| Graphics | [Lights, normals and shadows](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/README.md#raster-lighting-and-shadows) · [Rendering performance](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/README.md#skinning-instancing-and-hud-batching) |
| Display | [Windows and monitors](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/README.md#window-controls) · [Internal resolution](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/README.md#internal-resolution) |
| Audio | [Loading and controlling sounds](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/README.md#play-sounds) |

### Game loop and input

- Call `start()` once, create reusable assets, draw 3D models followed by the HUD and call `flip()` once per frame. The engine clears the background with `windowColor((r,g,b))`, presents the frame, reads events and advances automatic simulation. `stop()` ends the loop and `quit()` releases resources.
- `deltaTime()` returns seconds, initially 1/60 and capped at 0.1. `setFPS()` uses vsync, `setFPS(0)` removes the limit and a positive value sets a cap. Use `setGPU()` to list GPUs and `setGPU(index)` before startup to select one. Read `gpuName()` after startup.
- `keyDown("w")` checks whether a key is held. `keyPressed("space")` detects a new press. Use `mouseBTDown("left")` and `mouseBTPressed("left")` for buttons. Other names include `middle`, `right`, `x1` and `x2`.
- `mousePos()` reads relative movement, `mousePosXY()` reads absolute HUD coordinates and `mouseScroll()` reads horizontal and vertical wheel motion. Use `setMouseCap(True)` for relative mouse control and `mouseCap()` to check the state.

### Camera and objects

- The camera starts at `(0, 0, 5)` with a 60-degree field of view. Use `camera.pos()`, `camera.yaw()`, `camera.pitch()` and `camera.fov()` as getters or pass a value to set them. `camera.rotate(yaw, pitch)` adds a relative turn. Positive pitch looks down and vertical movement stops at 89 degrees in either direction.
- Absolute angles use degrees from 0 to 360, with 360 wrapping to zero. Relative rotation accepts signed values. A model supports `pos()`, `move()`, `rotation()`, `rotate()`, `scale()`, `transparent()` and `color()`. Positive model scales multiply, negative values divide by their magnitude and zero uses the original size.
- HUD positions use pixels from the top left. Use `hud.size()`, `hud.imageSize()`, `hud.opacity()` and `hud.render()`. A model or HUD can release its resources early with `unload()`. The 3D controls `setShade((r,g,b))` and `setWireframe(True)` leave the HUD unchanged.

## Compile

### TheRottenEngine V0.20

Follow the [V0.20 build guide](V0.20%20%28%E5%AE%87%E5%AE%99%E3%82%B9%E3%83%86%E3%83%BC%E3%82%B7%E3%83%A7%E3%83%B3%E3%81%AE%E3%83%AC%E3%83%99%E3%83%AB7%29/README.md#build) for compiler and library dependencies. From the repository root, use the builder in the version directory.

```bash
cd "V0.20 (宇宙ステーションのレベル7)"
python3.12 -m pip install nanobind==3.1.0
bash Build.sh
python3.12 -I -S smoke.py --events
```

The builder requires CPython 3.11 and 3.12 with headers. It checks which extension each installed interpreter imports. The [Linux workflow](.github/workflows/v020.yml) builds and tests both files with CPython 3.11 through 3.15. The repository root builder is for V0.05 and V0.10.

### BlueEngine V0.15 and earlier

Older versions keep their original `import BlueEngine as be` and require NumPy and Pillow. See the [V0.15 API and build instructions](https://github.com/SrRotiehc/TheRottenEngine/blob/510a1e64dfcabb1a61292469db0396508fac6671/README.md).

| Standard CPython with the GIL | File in [V0.15 / Compilations](V0.15%20%28Erl%20King%29/Compilations/) |
| --- | --- |
| 3.11 | `BlueEngine.cpython-311-x86_64-linux-gnu.so` |
| 3.12, 3.13, 3.14 and 3.15 | `BlueEngine.abi3.so` |

The V0.15 binaries were tested on all five versions. Free-threaded builds are outside this target.

#### Use a prebuilt module

Use an x86_64 Linux system with glibc 2.32 or newer, SDL2 and an OpenGL 3.3-capable driver. Copy the matching file beside your Python script and keep its original name. You can also keep both files in that directory. Move any old version-specific BlueEngine modules for 3.12–3.15 out of the import path because CPython prefers a version-specific extension over `abi3`.

In the project's Python environment, install NumPy and Pillow and check the path Python loaded.

```bash
python -m pip install numpy pillow
python -c 'import BlueEngine as be; print(be.__file__); be.ver()'
```

The loader in `main.py` is embedded in both modules. Only the build needs nanobind.

#### Build both files from source

Use the `Build.sh` inside the selected version directory. The repository root script is for releases before V0.15. Use a C++17 compiler, CMake 3.26 or newer, pkg-config, SDL2 and OpenGL development files, and both CPython 3.11 and 3.12 with their headers. Package names and interpreter availability vary by distribution.

- Debian/Ubuntu — `sudo apt install build-essential cmake pkg-config libsdl2-dev libgl-dev python3.11-dev python3.12-dev`
- Fedora — `sudo dnf install gcc-c++ cmake pkgconf-pkg-config SDL2-devel mesa-libGL-devel python3.11-devel python3.12-devel`
- Arch — `sudo pacman -S base-devel cmake pkgconf sdl2-compat mesa` and install both Python versions separately.
- openSUSE — `sudo zypper install gcc-c++ cmake pkg-config SDL2-devel Mesa-libGL-devel python311-devel python312-devel`

Run these commands from the repository root in environments with pip available.

```bash
python3.11 -m pip install numpy pillow
python3.12 -m pip install numpy pillow nanobind==3.1.0
cd "V0.15 (Erl King)"
bash Build.sh
```

To use two virtual environments, run `bash Build.sh /path/to/py311/bin/python /path/to/py312/bin/python` from that same folder with the dependencies installed in those environments.

The script builds the CPython 3.11 module and uses CPython 3.12 as the minimum stable ABI target. It writes both files to `Compilations/`, removes stale 3.12–3.15 modules there and checks which file each interpreter imports. CPython 3.13–3.15 are optional for this check. Install NumPy and Pillow in each additional environment you want to test. Rebuild after editing either `BlueEngine.cpp` or `main.py`.

For a rendering check, run `python smoke.py` from the version directory with a graphical display available. It checks the imported file, opens a small window, draws a textured OBJ and a HUD, verifies their pixels and closes the window.

### BlueEngine V0.05 and V0.10

Use a separate extension for each Python version. Install the C++ compiler, SDL2, OpenGL and Python development packages for your distribution. Copy the repository root `Build.sh` into the old version folder alongside `BlueEngine.cpp` and `main.py`. Run the following commands there for each required interpreter.

```bash
python3.12 -m pip install pybind11 numpy pillow
bash Build.sh python3.12
```

To build several targets, use `bash Build.sh python3.12 python3.14`. Rebuild after editing the embedded `main.py`. The [legacy instructions](https://github.com/SrRotiehc/TheRottenEngine/blob/510a1e64dfcabb1a61292469db0396508fac6671/README.md#blueengine-versions-before-v015) also cover manual compilation.
