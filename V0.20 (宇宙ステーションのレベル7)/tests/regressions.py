"""Per-model lighting, lifetime, input validation and accelerated contact."""
import ctypes
import math
from pathlib import Path
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "Compilations"))
import BlueEngine as be

gl = ctypes.CDLL("libGL.so.1")


def reject(call, *args, **kwargs):
    try:
        call(*args, **kwargs)
    except ValueError:
        return
    raise AssertionError((call, args, kwargs))


def illumination(settings):
    settings.write_text("sun_intensity=0\nambient=0\nspecular=0\nindirect=0\nshadow_size=256\n")
    be.loadLighting(str(settings))
    color = (200, 80, 40)
    left = be.loadModel("cube", pos=(-1,0,0), lit=False, castShadow=False,
                        receiveShadow=False, color=color)
    right = be.loadModel("cube", pos=(1,0,0), color=color, castShadow=False)
    same = be.loadModel("cube", color=color, castShadow=False)

    def samples():
        be.renderScene()
        pixels = []
        for x in (58, 96, 134):
            rgba = (ctypes.c_ubyte * 4)()
            gl.glReadPixels(x, 64, 1, 1, 0x1908, 0x1401, rgba)
            pixels.append(tuple(rgba[:3]))
        assert gl.glGetError() == 0
        be.flip()
        return pixels

    black = (0, 0, 0)
    left.render()
    same.render()
    right.render()
    assert samples() == [color, black, black]
    assert be.renderStats()["instancedDraws"] == 1

    left.lighting(True)
    right.lighting(False)
    left.render()
    same.render()
    right.render()
    assert samples() == [black, black, color]

    # A queued draw keeps its settings even if the same object changes later.
    same.render()
    same.lighting(False)
    same.renderInstances([(-1,0,0), (1,0,0)])
    same.lighting(True)
    assert samples() == [color, black, color]
    assert be.renderStats()["instancedDraws"] == 1
    print("MODEL_LIGHTING_OK")


def lifecycle():
    for obj in [be.loadModel("cube"), be.loadHud("square")]:
        obj.unload()
        for size, color in [((192, 128), (23, 151, 17)), ((128, 96), (8, 50, 97))]:
            be.windowColor(color)
            be.setResolution(*size)
            obj.render()
            rgba = (ctypes.c_ubyte * 4)()
            gl.glReadPixels(64, 48, 1, 1, 0x1908, 0x1401, rgba)
            assert gl.glGetError() == 0 and tuple(rgba[:3]) == color
        be.setResolution()
    be.windowColor((0,0,0))
    model = be.loadModel("cube")
    model.render()
    model.unload()
    model.render()
    try:
        be.setResolution(128, 96)
    except RuntimeError:
        pass
    else:
        raise AssertionError("Unloading must not discard queued draws")
    be.renderScene()
    assert be.renderStats()["draws3D"] > 0
    be.flip()


def inputs(folder):
    nan, inf = math.nan, math.inf
    obj = be.loadModel("cube")
    hud = be.loadHud("square")
    obj.addPhysics(gravity=False)
    for v in (nan, inf, -inf):
        reject(be.camera.pos, (1, v, 0))
        reject(be.loadModel, "cube", pos=(0, 0, v))
        reject(obj.pos, v, 0, 0)
        reject(obj.move, 1, 0, v)
        reject(obj.scale, 2, v, 1)
        reject(obj.scale, (3, 1, v))
        reject(hud.move, 5, v)
        reject(hud.size, (20,v))
        reject(hud.size, v, 20)
        reject(hud.opacity, v)
        reject(hud.render, pos=(3,4), opacity=v)
        reject(be.loadHud, "circle", pos=(0,v))
    assert obj.pos() == (0,0,0) and obj.scale() == (1,1,1)
    assert be.camera.pos() == (0,0,3)
    assert hud.pos() == (0,0) and hud.opacity() == 1
    be.stepPhysics(1/120)
    obj.unload()
    reject(be.camera.fov, 179.99999999)
    reject(be.camera.fov, 1e-48)
    assert be.camera.fov() == 60
    reject(be.setFPS, 1e-300)
    path = folder/"sample.obj"
    path.write_text("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n")
    reject(be.loadModel, str(path)+"\0extra.obj")
    reject(be.loadLighting, str(folder/"lights.txt")+"\0extra")
    reject(be.loadHud, str(folder/"fake.tga")+"\0extra")


def acceleration():
    floor = be.loadModel("cube", scale=(1,.01,1))
    floor.addPhysics("static")
    for kind in ("cube", "sphere"):
        body = be.loadModel(kind, pos=(0,.04,0), scale=.02)
        body.addPhysics(gravity=False)
        body.force((0,-2304,0))
        be.stepPhysics(1/120)
        assert math.isclose(body.pos()[1], .015, abs_tol=1e-6), body.pos()
        assert body.isGrounded() and body.velocity() == (0,0,0)
        body.unload()


if __name__ == "__main__":
    assert not be.running()
    be.setFPS(0)
    be.start(192, 128)
    try:
        be.setPhysicsAuto(False)
        be.windowColor((0,0,0))
        be.camera.pos(0,0,3)
        be.camera.pitch(0)
        be.camera.yaw(0)
        be.camera.fov(60)
        with tempfile.TemporaryDirectory() as d:
            illumination(Path(d)/"lights.txt")
            lifecycle()
            inputs(Path(d))
            acceleration()
    finally:
        be.quit()
    assert not be.running()
    print("REGRESSIONS_OK", sys.version.split()[0])
