"""Check built-in shapes and legacy file paths in a real OpenGL context."""
import ctypes
import math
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
    for name in ("square", "circle", "capsule", "ring"):
        hud = be.loadHud(name, color=red, transparent=False)
        assert isinstance(hud, be.Hud)
        w = 128 if name == "capsule" else 64
        assert hud.imageSize() == hud.size() == (w, 64)
        hud.render(pos=(20, 20), size=(80, 80))
        assert pixel(60, 60) == (black if name == "ring" else red), name
        assert pixel(22, 22) == (red if name == "square" else black), name
        assert pixel(60, 27) == red, name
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


def check_points(hud, expected):
    actual = hud.points()
    assert len(actual) == len(expected)
    assert all(math.dist(p, q) < 1e-6 for p, q in zip(actual, expected)), (actual, expected)


def hud_rotation(root):
    # A single square covers both the old rectangle and diamond use cases.
    tile = be.loadHud("square", pos=(80, 50), size=(80, 80), rotation=45, color=red)
    assert tile.pivot() == (0.5, 0.5) and tile.rotation() == 45
    tile.render()
    assert pixel(82, 52) == black and pixel(120, 40) == red
    assert any(0 < pixel(x, 60)[0] < 255 for x in range(86, 112))
    be.flip()
    tile.rotate(-45)
    tile.render()
    assert tile.rotation() == 0 and pixel(82, 52) == red and pixel(120, 40) == black
    be.flip()
    tile.render(pos=(70, 80), size=(100, 20))
    assert pixel(80, 90) == red and pixel(120, 50) == black
    be.flip()
    tile.rotate(810)
    tile.render()
    assert tile.rotation() == 90 and pixel(80, 90) == black and pixel(120, 50) == red
    be.flip()
    tile.rotation(360)
    assert tile.rotation() == 0
    tile.rotate(90, pivot=(0, 0.5))
    tile.render()
    assert pixel(70, 30) == red and pixel(120, 90) == black
    be.flip()
    for bad in ((-1, 0), (0, 1.01), (float("nan"), 0)):
        rejects(ValueError, tile.rotate, 40, pivot=bad)
        rejects(ValueError, tile.render, pos=(9, 9), rotation=180, pivot=bad)
        rejects(ValueError, be.loadHud, "square", pivot=bad)
    rejects(ValueError, tile.rotation, 361, pivot=(1, 0.5))
    rejects(ValueError, tile.rotate, float("inf"))
    assert tile.pos() == (70, 80) and tile.rotation() == 90 and tile.pivot() == (0, 0.5)

    # Check the same transform on curved shapes and an image with distinct halves.
    for name in ("circle", "ring", "capsule"):
        shape = be.loadHud(name, pos=(70, 74), size=(100, 32), color=blue)
        shape.render(rotation=90)
        assert pixel(120, 48) == blue and pixel(78, 90) == black, name
        be.flip()
    image = be.loadHud(str(root / "circle.tga"), pos=(70, 70), size=(100, 40))
    image.rotation(90)
    image.render()
    assert pixel(107) == red and pixel(133) == blue
    be.flip()

    # Screen coordinates returned to Python must match the rendered pixels.
    poly = be.loadHud("polygon", points=[(60, 135), (130, 135), (60, 165)], pivot=(0, 0))
    poly.rotate(90)
    check_points(poly, [(60, 135), (60, 65), (90, 135)])
    poly.render()
    assert pixel(65, 100) == white and pixel(80, 150) == black
    be.flip()
    line = be.loadHud("line", points=[(70, 115), (100, 155)], thickness=6, color=green)
    line.render(rotation=90, pivot=(0, 0.5))
    check_points(line, [(70, 115), (110, 85)])
    assert pixel(90, 100) == green and pixel(85, 135) == black
    be.flip()
    line.pivot((1, 0.5))
    check_points(line, [(60, 185), (100, 155)])
    line.rotation(0, pivot=(0.5, 0.5))
    check_points(line, [(70, 115), (100, 155)])
    print("HUD_ROTATION_OK", sys.version.split()[0])


def custom_huds(root):
    for name in ("ellipse", "triangle", "rectangle", "rect", "diamond"):
        rejects(RuntimeError, be.loadHud, name)
        path = root / (name + ".tga")
        path.write_bytes((root / "circle.tga").read_bytes())
        be.loadHud(str(path)).render(size=(40, 40))
        assert pixel(2, 3) == red and pixel(2, 36) == blue
        be.flip()

    rejects(ValueError, be.loadHud, "polygon")
    for bad in ([], [(1, 2), (4, 3)], [(1, 2)]*4,
                [(1, 2), (3, 4), (5, 6)], [(1, 0), (2, 4), (1, 0)],
                [(1, 2), (5, float("inf")), (7, 90)]):
        rejects(ValueError, be.loadHud, "polygon", points=bad)
    points = [(20, 20), (150, 40), (60, 130)]
    for order in (points, tuple(reversed(points))):
        poly = be.loadHud("polygon", points=order, color=red)
        assert poly.pos() == (20, 20) and poly.size() == (130, 110)
        check_points(poly, order)
        poly.render()
        assert pixel(65, 55) == red and pixel(32, 30) == red
        assert pixel(25, 100) == black and pixel(130, 105) == black
        be.flip()
    poly.move(5, 3)
    check_points(poly, [(x+5, y+3) for x, y in order])
    poly.points(((0, 0), (80, 0), (0, 80)))
    poly.render(pos=(70, 30), size=(60, 80), rotation=90, color=blue)
    check_points(poly, [(60, 100), (60, 40), (140, 100)])
    assert pixel(70, 90) == blue and pixel(130, 50) == black
    be.flip()
    poly.render(points=points, color=green)
    check_points(poly, points)
    assert pixel(65, 55) == green and poly.rotation() == 0
    rejects(ValueError, poly.render, points=points[::-1], thickness=5, color=blue)
    check_points(poly, points)
    assert poly.color() == green
    be.flip()

    line = be.loadHud("line")
    assert line.size() == (128, 2) and line.thickness() == 2
    rejects(ValueError, be.loadHud, "line", points=points)
    rejects(ValueError, be.loadHud, "line", points=((3, 4), (3, 4)))
    for width in (0, -1, float("nan"), float("inf")):
        rejects(ValueError, line.thickness, width)
    ends = ((20, 30), (200, 30))
    line = be.loadHud("line", points=ends, thickness=6, color=red)
    line.render()
    check_points(line, ends)
    assert [y for y in range(20, 40) if pixel(45, y) == red] == list(range(27, 33))
    assert pixel(19, 30) == black and pixel(200, 30) == black
    be.flip()
    line.thickness(10)
    check_points(line, ends)
    line.points(((40, 140), (40, 20)))
    line.render()
    assert pixel(44, 80) == red and pixel(45, 80) == black
    be.flip()
    line.render(points=((30, 40), (130, 140)), thickness=4, color=blue)
    assert pixel(50, 60) == blue and pixel(100, 110) == blue
    assert pixel(50, 66) == black and pixel(20, 30) == black
    line.move(10, -5)
    check_points(line, ((40, 35), (140, 135)))
    be.flip()

    capsule = be.loadHud("capsule", pos=(20, 20), size=(160, 40), color=green)
    rejects(ValueError, capsule.points, points)
    rejects(ValueError, capsule.thickness, 4)
    capsule.render()
    assert pixel(22, 22) == black and pixel(21, 40) == green
    assert pixel(40, 21) == green and pixel(157, 21) == green
    assert pixel(175, 23) == black and pixel(100, 40) == green
    be.flip()
    capsule.render(size=(40, 140), opacity=0.5)
    assert pixel(21, 21) == black and pixel(40, 155)[1] in (127, 128)
    assert pixel(21, 45)[1] in (127, 128)
    be.flip()
    capsule.render(size=(120, 40), rotation=90, pos=(60, 70), opacity=1)
    assert pixel(120, 35) == green and pixel(70, 90) == black
    be.flip()
    for obj in (line, poly, capsule):
        obj.unload()
        obj.render()
        assert pixel() == black
        be.flip()
    print("HUD_POINTS_OK", sys.version.split()[0])


be.setFPS(0)
with TemporaryDirectory() as tmp:
    be.start(240, 180)
    be.setLighting(False)  # Reference colors for texture and geometry tests.
    try:
        old_model = models(Path(tmp))
        old_hud = huds(Path(tmp))
        custom_huds(Path(tmp))
        hud_rotation(Path(tmp))
    finally:
        be.quit()
    be.start(240, 180)
    be.setLighting(False)  # Reference colors for texture and geometry tests.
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
