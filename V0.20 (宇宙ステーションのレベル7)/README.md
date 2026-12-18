# BlueEngine V0.20 (宇宙ステーションのレベル7)

Development build for Linux x86_64, based on V0.15 (Erl King). Games still use `import BlueEngine as be`. The extension contains the engine implementation in C++17. The public Python API, model and HUD methods, and low-level SDL entry points carry over from V0.15.

## Run a game

Use standard CPython with the GIL, SDL2, OpenGL 3.3 or newer and zlib. Place the matching module beside the game script and keep its name. Move older BlueEngine binaries out of the import path before testing.

| CPython | Module in `Compilations/` |
| --- | --- |
| 3.11 | `BlueEngine.cpython-311-x86_64-linux-gnu.so` |
| 3.12 through 3.15 | `BlueEngine.abi3.so` |

There are no Python packages to install at runtime. The engine no longer embeds or executes `main.py`. NumPy, Pillow and nanobind are unnecessary on the player's machine. The version folder contains source code and tests. The CI artifact contains the development binaries, checksums and license notices.

```python
import BlueEngine as be

be.start(960, 540, "BlueEngine V0.20")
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

## What changed

- `src/Obj.cpp` reads OBJ positions, UVs and faces into interleaved float vertices and 32-bit indices. It preserves UV seams, negative indices, polygon fans and repeat wrapping for tiled UVs. Normals and materials are ignored as in V0.15.
- `src/Image.cpp` owns the RGBA8 storage for models and HUDs. It extends edge colors by two pixels without changing alpha. Texture uploads release CPU buffers once OpenGL has copied them.
- `src/Png.cpp` handles PNG chunks, CRCs, filters, palettes, transparency and Adam7 in the engine. It uses zlib for DEFLATE. `src/Jpeg.cpp` decodes JPEG into the same storage with libjpeg-turbo.
- `flip()` accumulates SDL input in C++ and measures frame time after the frame limiter. Only an explicit call to `_pollRaw()` constructs a Python list of event tuples. The first frame uses 1/60 second and subsequent deltas are capped at 0.1 seconds.
- `src/Gpu.cpp` implements Linux PCI discovery, PRIME selection and restoration of the previous environment. Select a GPU with `setGPU(index)` before `start()`. Use `gpuName()` after startup to check the renderer.

### Supported texture files

| Format | Support |
| --- | --- |
| PNG | Grayscale, RGB, indexed, grayscale with alpha and RGBA, including interlaced images |
| JPEG | Grayscale and RGB/YCbCr, baseline and progressive |
| BMP | Uncompressed 24-bit and 32-bit RGB |
| TGA | 24-bit and 32-bit true color, uncompressed or RLE |

Both `loadModel` and `loadHud` use this list. Convert other Pillow formats such as WebP, TIFF and GIF to PNG before using this build. The engine accepts files up to 256 MiB and textures up to 67,108,864 pixels, subject to the OpenGL device limit per dimension. Invalid models, HUD images and standalone plane textures raise `RuntimeError`. If a valid OBJ has an unreadable optional texture, the engine keeps the model visible without the texture and reports the reason on stderr.

## Build

Use a compiler with C++17 floating-point `std::from_chars`, CMake 3.26+, pkg-config, CPython 3.11 and 3.12 with headers, SDL2, OpenGL, zlib and the TurboJPEG development files. Install the native development packages for your distribution.

- Fedora — `sudo dnf install gcc-c++ cmake pkgconf-pkg-config SDL2-devel mesa-libGL-devel zlib-ng-compat-devel turbojpeg-devel`
- Debian or Ubuntu — `sudo apt install build-essential cmake pkg-config libsdl2-dev libgl-dev zlib1g-dev libturbojpeg0-dev`

From the V0.20 directory, run the following with both Python interpreters available.

```bash
python3.12 -m pip install nanobind==3.1.0
bash Build.sh
python3.12 -I -S smoke.py
```

You can also pass two interpreter paths to `bash Build.sh /path/to/python3.11 /path/to/python3.12`. The builder checks which file each available interpreter loads with Python site packages disabled. Use a graphical session for the rendering test, or run `xvfb-run -a python3.12 -I -S smoke.py --events` with Mesa and Xvfb for the automated input checks.

Local builds use the system TurboJPEG shared library by default. Install its matching runtime alongside the other system libraries. The CI build links libjpeg-turbo 3.2.2 into both modules. To reproduce it, build the codec with `-DCMAKE_POSITION_INDEPENDENT_CODE=ON`, set `CMAKE_PREFIX_PATH` to the prefix containing its headers and static library and run `BLUEENGINE_STATIC_JPEG=ON bash Build.sh` in a clean build directory.

This software is based in part on the work of the Independent JPEG Group. See [third-party notices](Compilations/THIRD_PARTY_NOTICES.txt).
