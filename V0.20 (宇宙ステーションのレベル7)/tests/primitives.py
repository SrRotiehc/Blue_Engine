"""Check built-in shapes and legacy file paths in a real OpenGL context."""
import ctypes
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Compilations"))
import BlueEngine as be

gl = ctypes.CDLL("libGL.so.1")
black, white = (0, 0, 0), (255, 255, 255)
red, green, blue = (255, 0, 0), (0, 255, 0), (0, 0, 255)


def pixel(x=120, y=90):
    rgba = (ctypes.c_ubyte * 4)()
    gl.glReadPixels(x, 179-y, 1, 1, 0x1908, 0x1401, rgba)
    assert gl.glGetError() == 0
    return tuple(rgba[:3])


def rejects(error, func, *args, **kwargs):
    try:
        func(*args, **kwargs)
    except error:
        return
    raise AssertionError((func, args, kwargs))


def models(root):
    for name in ("cube", "plane", "sphere", "circle", "triangle", "cone", "cylinder",
                 "pyramid", "capsule", "torus", "box", "quad", "square"):
        m = be.loadModel(name)
        assert isinstance(m, be.Model)
        m.render()
        assert pixel() == white and pixel(15, 15) == black, name
        be.flip()
        m.unload()
    ring = be.loadModel("torus", rotation=(90, 0, 0), scale=2)
    ring.render()
    assert pixel() == black and pixel(143) == white
    be.flip()
    left = be.loadModel("cube", pos=(-1, 0, 0), color=red)
    right = be.loadModel("CuBe", pos=(1, 0, 0), color=green)
    left.render()
    right.render()
    assert pixel(89) == red and pixel(151) == green
    be.flip()
    left.unload()
    left.unload()
    right.color(blue)
    right.move(x=-1)
    right.scale(2)
    right.rotate(y=90)
    right.render()
    assert pixel(154) == blue and right.color() == blue
    be.flip()
    # Top-left TGA, red upper half, blue lower half, aspect ratio 2:1.
    image = root / "circle.tga"
    image.write_bytes(bytes([0, 0, 2]) + bytes(9) + struct.pack("<HHBB", 16, 8, 24, 32)
                      + bytes(blue) * 64 + bytes(red) * 64)
    cube = be.loadModel("cube", texture=str(image), scale=2)
    for _ in range(4):
        cube.render()
        assert pixel(120, 70) == red and pixel(120, 110) == blue
        be.flip()
        cube.rotate(y=90)
    for obj, edge in [("", red), ("plane", black)]:
        plane = be.loadModel(obj, str(image), scale=2)
        plane.render()
        assert pixel(165, 70) == edge
        be.flip()
    be.loadModel(transparent=True).render()
    assert pixel() == black
    be.flip()
    be.loadModel("plane", transparent=True).render()
    assert pixel() == white
    be.flip()
    for filename in ("cube.obj", "cube"):
        path = root / filename
        path.write_text("v 1 -1 0\nv 2 -1 0\nv 1.5 1 0\nf 1 2 3\n")
        be.loadModel(str(path), color=green).render()
        assert pixel() == black and pixel(167) == green
        be.flip()
    rejects(RuntimeError, be.loadModel, "cube", texture=str(root / "missing.png"))
    rejects(ValueError, be.loadModel, "cube", color=(256, 0, 0))
    return right


def huds(root):
    for name in ("square", "rectangle", "rect", "circle", "ellipse", "triangle", "diamond", "ring"):
        hud = be.loadHud(name, color=red, transparent=False)
        assert isinstance(hud, be.Hud)
        w = 128 if name in ("rectangle", "rect", "ellipse") else 64
        assert hud.imageSize() == hud.size() == (w, 64)
        hud.render(pos=(20, 20), size=(80, 80))
        assert pixel(60, 60) == (black if name == "ring" else red), name
        assert pixel(22, 22) == (red if name in ("square", "rectangle", "rect") else black), name
        assert pixel(60, 27) == red, name
        if name == "triangle":
            assert pixel(35, 35) == black and pixel(35, 92) == red
        if name == "circle":
            assert pixel(32, 32) == red and pixel(30, 30) == black
            # At least one pixel along the curve gets partial coverage.
            assert any(0 < pixel(x, 30)[0] < 255 for x in range(24, 42))
        be.flip()
        hud.unload()
        hud.render()
        assert pixel(60, 60) == black
        be.flip()

    be.setWireframe(True)
    hud = be.loadHud("CIRCLE", pos=(80, 50), size=(80, 80))
    hud.color(green)
    hud.render(opacity=0.5)
    assert pixel()[1] in (127, 128)
    assert pixel(82, 52) == black
    be.setWireframe(False)
    be.flip()
    hud.render(size=(100, 20), pos=(70, 80), rotation=90, color=blue, opacity=1)
    assert pixel(120, 60) == blue and pixel(150) == black
    rejects(ValueError, hud.render, pos=(1, 2), color=(0, 0, -1))
    assert hud.pos() == (70, 80) and hud.color() == blue
    be.flip()
    be.loadModel("cube", scale=2, color=blue).render()
    be.loadHud("ring", pos=(90, 60), size=(60, 60), color=red).render()
    assert pixel() == blue and pixel(145) == red and pixel(92, 62) == blue
    be.flip()
    be.loadHud(str(root / "circle.tga")).render(size=(40, 40))
    assert pixel(2, 3) == red and pixel(2, 36) == blue
    be.flip()
    rejects(ValueError, be.loadHud, "square", color=(0, float("nan"), 255))
    return hud


be.setFPS(0)
with TemporaryDirectory() as tmp:
    be.start(240, 180)
    try:
        old_model = models(Path(tmp))
        old_hud = huds(Path(tmp))
    finally:
        be.quit()
    be.start(240, 180)
    try:
        old_model.render()
        old_hud.render()
        assert pixel() == black
        be.loadModel("cube").render()
        assert pixel() == white
        be.loadHud("circle", pos=(88, 58), color=green).render()
        assert pixel() == green
    finally:
        be.quit()
print("PRIMITIVES_OK", sys.version.split()[0])
