"""Exercise BlueEngine's two Linux binaries in a real SDL/OpenGL context."""
import ctypes
import hashlib
import sys
import tempfile
from pathlib import Path

import base64
import struct
import zlib


def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))


def png():
    header = struct.pack(">IIBBBBB", 8, 8, 8, 6, 0, 0, 0)
    rows = (bytes([0]) + bytes([240, 64, 32, 255]) * 8) * 8
    return (bytes.fromhex("89504e470d0a1a0a") + chunk(b"IHDR", header)
            + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


# A progressive 8x8 JPEG containing the same flat orange sample as the PNG.
JPEG = base64.b64decode(
    "/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAEBAQEBAQEBAQEBAQECAgMCAgICAgQDAwIDBQQFBQUE"
    "BAQFBgcGBQUHBgQEBgkGBwgICAgIBQYJCgkICgcICAj/2wBDAQEBAQICAgQCAgQIBQQFCAgICAgI"
    "CAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAj/wgARCAAIAAgDAREA"
    "AhEBAxEB/8QAFAABAAAAAAAAAAAAAAAAAAAABv/EABUBAQEAAAAAAAAAAAAAAAAAAAgJ/9oADAMB"
    "AAIQAxAAAAEGR62f/8QAFBABAAAAAAAAAAAAAAAAAAAAAP/aAAgBAQABBQJ//8QAFBEBAAAAAAAA"
    "AAAAAAAAAAAAAP/aAAgBAwEBPwF//8QAFBEBAAAAAAAAAAAAAAAAAAAAAP/aAAgBAgEBPwF//8QA"
    "FBABAAAAAAAAAAAAAAAAAAAAAP/aAAgBAQAGPwJ//8QAFBABAAAAAAAAAAAAAAAAAAAAAP/aAAgB"
    "AQABPyF//9oADAMBAAIAAwAAABAf/8QAFBEBAAAAAAAAAAAAAAAAAAAAAP/aAAgBAwEBPxB//8QA"
    "FBEBAAAAAAAAAAAAAAAAAAAAAP/aAAgBAgEBPxB//8QAFBABAAAAAAAAAAAAAAAAAAAAAP/aAAgB"
    "AQABPxB//9k="
)


directory = Path(__file__).resolve().parent / "Compilations"
sys.path.insert(0, str(directory))
import BlueEngine as be

module = Path(be.__file__).resolve()
name = ("BlueEngine.cpython-311-x86_64-linux-gnu.so"
        if sys.version_info[:2] == (3, 11) else "BlueEngine.abi3.so")
assert module == directory / name, module
print(sys.version, module, hashlib.sha256(module.read_bytes()).hexdigest())
assert be._versions()["engine"] == "V0.20 (宇宙ステーションのレベル7)"
assert "_BlueEngine_loader" not in sys.modules
assert "PIL" not in sys.modules and "numpy" not in sys.modules
be.ver()
gpus = be.setGPU()
assert isinstance(gpus, list) and repr(gpus).startswith("Available GPUs")
assert str(gpus) == repr(gpus)
be.camera.pos((0, 0, 5))
be.camera.yaw(360)
assert be.camera.yaw() == 0
for func, value, error in [(be.setGPU, True, TypeError),
                           (be.setGPU, -1, ValueError),
                           (be.keyPressed, "not_a_key", ValueError),
                           (be.mouseBTPressed, False, TypeError),
                           (be.mouseBTPressed, 6, ValueError),
                           (be.camera.yaw, -1, ValueError),
                           (be.camera.fov, 180, ValueError),
                           (be.setFPS, True, TypeError),
                           (be.setFPS, -1, ValueError)]:
    try:
        func(value)
    except error as exc:
        assert str(exc)
    else:
        raise AssertionError((func, value, error))
be.setFPS()
be.setFPS(None)
be.setFPS(0)
gl = ctypes.CDLL("libGL.so.1")


def pixel(x, y):
    rgba = (ctypes.c_ubyte * 4)()
    gl.glReadPixels(x, y, 1, 1, 0x1908, 0x1401, rgba)
    assert gl.glGetError() == 0
    return tuple(rgba[:3])


with tempfile.TemporaryDirectory() as tmp:
    obj = Path(tmp) / "triangle.obj"
    obj.write_text("v -1 -1 0\nv 1 -1 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0.5 1\nf 1/1 2/2 3/3\n")
    tex = Path(tmp) / "texture.png"
    tex.write_bytes(png())
    jpg = Path(tmp) / "photo.jpg"
    jpg.write_bytes(JPEG)
    be.start(160, 120, "BlueEngine test")
    try:
        be.ver()
        assert be.running() and be.gpuName()
        assert be.deltaTime() == 1 / 60
        assert be.setGPU() == gpus
        assert not be.mouseBTPressed("LEFT Button")
        assert isinstance(be.keyDown("w"), bool)
        assert len(be.mousePosXY()) == 2
        be.windowColor((0, 0, 0))
        be.setShade((255, 255, 255))
        model = be.loadModel(obj=str(obj), texture=str(tex), scale=(1, 1, 1))
        model.scale(1)
        model.render()
        center = pixel(80, 60)
        assert center[0] > 220 and center[2] < 50, center
        assert pixel(12, 108) == (0, 0, 0)
        hud = be.loadHud(str(tex))
        hud.render(pos=(4, 4), size=(16, 16))
        corner = pixel(12, 108)
        assert corner[0] > 220 and corner[2] < 50, corner
        photo = be.loadHud(str(jpg))
        assert tuple(photo.imageSize()) == (8, 8)
        photo.render(pos=(24, 4))
        rgb = pixel(28, 112)
        assert all(abs(x-y) < 5 for x, y in zip(rgb, (240, 64, 32))), rgb
        be.flip()
        assert 0 <= be.deltaTime() <= 0.1
        hud.unload()
        model.unload()
        be.stop()
        assert not be.running()
    finally:
        be.quit()
    assert not be.running()
    be.start(80, 60, "Restart")
    assert be.running() and be.deltaTime() == 1 / 60
    be.quit()
    be.quit()
    assert "PIL" not in sys.modules and "numpy" not in sys.modules
    print("RENDER_OK", sys.version.split()[0], name, center, corner)
