"""Integration checks for the public physics API. Also run by smoke.py."""
from pathlib import Path
import gc
import math
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"Compilations"))
import BlueEngine as be


def close(a, b, eps=1e-5):
    assert abs(a-b) < eps, (a,b)


def rejects(exc, f, *args, **kwargs):
    try:
        f(*args, **kwargs)
    except exc:
        return
    raise AssertionError(f)


def check():
    be.setFPS(0)
    be.start(192, 128)
    try:
        be.setPhysicsAuto(False)
        assert be.getGravity() == (0, -9.81, 0)
        rejects(ValueError, be.stepPhysics, -1)
        rejects(ValueError, be.stepPhysics, math.nan)
        rejects(ValueError, be.setGravity, (0, math.inf, 0))
        cube = be.loadModel("cube", pos=(0,2,0))
        be.stepPhysics(1)
        assert not cube.hasPhysics() and cube.pos()==(0,2,0)
        rejects(RuntimeError, cube.velocity)
        for opts in [dict(mass=0),dict(restitution=2),dict(body="bad"),dict(collider="bad"),
                     dict(size=(1,-1,1)),dict(offset=(0,math.inf,0))]:
            rejects(ValueError, cube.addPhysics, **opts)
        assert not cube.hasPhysics()
        cube.addPhysics(mass=2, gravity=False)
        rejects(RuntimeError, cube.addPhysics)
        cube.applyImpulse((4,0,0))
        assert cube.velocity()==(2,0,0)
        cube.force((0,4,0))
        be.stepPhysics(.5)
        close(cube.pos()[0],1)
        close(cube.pos()[1],2.25)
        cube.force((0,0,0))
        assert cube.force()==(0,0,0)
        cube.velocity(0,0,0)
        cube.pos(0,2,0)
        cube.gravity(True)
        assert cube.gravity()
        floor = be.loadModel("cube",pos=(0,-.5,0),scale=(12,1,12))
        floor.addPhysics("static")
        rejects(ValueError, floor.velocity, (1,0,0))
        rejects(ValueError, floor.applyImpulse, (1,0,0))
        be.stepPhysics(1)
        close(cube.pos()[1], .5)
        assert cube.isGrounded() and cube.collidesWith(floor)
        cube.velocity((2,0,0))
        be.stepPhysics(.5)
        close(cube.velocity()[0],0)
        cube.collision(False)
        assert not cube.collision() and not cube.collidesWith(floor)
        be.stepPhysics(.4)
        assert cube.pos()[1]<0
        cube.removePhysics()
        cube.removePhysics()
        assert not cube.hasPhysics()
        ball = be.loadModel("sphere",pos=(0,2,0))
        ball.addPhysics(restitution=.8)
        be.stepPhysics(.6)
        assert ball.velocity()[1]>3 and not ball.isGrounded()
        floor.unload()
        assert not floor.hasPhysics()
        rejects(RuntimeError, floor.addPhysics)
        be.setGravity((0,0,0))
        ball.pos(0,0,0)
        ball.velocity(0,0,0)
        trigger = be.loadModel("cube",pos=(0,0,0))
        trigger.addPhysics("kinematic",sensor=True)
        trigger.velocity((2,0,0))
        assert trigger.collidesWith(ball)
        be.stepPhysics(.75)
        assert not trigger.collidesWith(ball)
        close(trigger.pos()[0],1.5)
        assert ball.pos()==(0,0,0)
        trigger.removePhysics()
        trigger.addPhysics("static",size=(2,1,1),offset=(-1,0,0))
        assert trigger.collidesWith(ball)
        trigger.rotation(0,0,180)
        assert not trigger.collidesWith(ball)
        trigger.unload()
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/"off_center.obj"
            path.write_text("v 1 0 -1\nv 3 0 0\nv 1 0 1\nf 1 2 3\n")
            obj=be.loadModel(str(path))
            obj.addPhysics("static")
            assert not ball.collidesWith(obj)
            obj.pos(-2,0,0)
            assert ball.collidesWith(obj)
            del obj
        gc.collect()
        for _ in range(50):
            be.loadModel("cube").addPhysics("static")
        be.stepPhysics(.1)
        assert ball.pos()==(0,0,0)
        be.setPhysicsAuto(True)
        ball.velocity(1,0,0)
        be.stepPhysics(.1)
        time.sleep(.021)
        ball.render()
        be.flip()
        close(ball.pos()[0],.1)  # A manual step suppresses auto advance at this flip.
        time.sleep(.021)
        be.flip()
        assert ball.pos()[0]>.1
        be.setPhysicsAuto(False)
        x=ball.pos()[0]
        time.sleep(.021)
        be.flip()
        close(ball.pos()[0],x)
    finally:
        be.quit()
    assert not ball.hasPhysics()
    be.start(192,128)
    try:
        assert be.getGravity()==(0,-9.81,0)
        be.stepPhysics(1)
    finally:
        be.quit()
    print("PHYSICS_OK",sys.version.split()[0])


if __name__=="__main__":
    check()
