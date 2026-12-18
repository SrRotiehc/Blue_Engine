"""Exercise BlueEngine's two Linux binaries in a real SDL/OpenGL context."""
import ctypes
import hashlib
import sys
import tempfile
from pathlib import Path

from PIL import Image

directory = Path(__file__).resolve().parent / "Compilations"
sys.path.insert(0, str(directory))
import BlueEngine as be

module = Path(be.__file__).resolve()
name = ("BlueEngine.cpython-311-x86_64-linux-gnu.so"
        if sys.version_info[:2] == (3, 11) else "BlueEngine.abi3.so")
assert module == directory / name, module
print(sys.version, module, hashlib.sha256(module.read_bytes()).hexdigest())
be.camera.pos((0, 0, 5))
be.camera.yaw(360)
assert be.camera.yaw() == 0
for func, value, error in [(be.camera.yaw, -1, ValueError),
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
    Image.new("RGBA", (8, 8), (240, 64, 32, 255)).save(tex)
    be.start(160, 120, "BlueEngine test")
    try:
        be.ver()
        assert be.running() and be.gpuName()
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
        be.flip()
        assert 0 <= be.deltaTime() <= 0.1
        hud.unload()
        model.unload()
    finally:
        be.quit()
    assert not be.running()
    print("RENDER_OK", sys.version.split()[0], name, center, corner)
