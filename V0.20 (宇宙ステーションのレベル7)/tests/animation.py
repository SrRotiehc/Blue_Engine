"""Public playback, deformable meshes and two-joint glTF integration tests."""
import base64
import ctypes
import json
import math
from pathlib import Path
import struct
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"Compilations"))
import BlueEngine as be


def make_skin(path):
    raw = bytearray()
    views, streams = [], []

    def accessor(values, kind, width, byte=False, **extra):
        raw.extend(b"\0" * (-len(raw) % 4))
        blob = struct.pack("<"+("B" if byte else "f")*len(values), *values)
        views.append(dict(buffer=0, byteOffset=len(raw), byteLength=len(blob)))
        raw.extend(blob)
        streams.append(dict(bufferView=len(views)-1, componentType=5121 if byte else 5126,
                            count=len(values)//width, type=kind, **extra))
        return len(streams)-1

    attributes = dict(
        POSITION=accessor([0,0,0, .5,0,0, 1,1,0], "VEC3", 3, min=[0,0,0], max=[1,1,0]),
        JOINTS_0=accessor([0,0,0,0, 1,0,0,0, 1,0,0,0], "VEC4", 4, True),
        WEIGHTS_0=accessor([1,0,0,0, 1,0,0,0, .75,.25,0,0], "VEC4", 4))
    identity = [1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1]
    second = identity.copy()
    second[12] = -.5
    bind = accessor(identity+second, "MAT4", 16)
    times = accessor([0,1], "SCALAR", 1, min=[0], max=[1])
    a = math.sqrt(.5)
    rotation = accessor([0,0,0,1, 0,0,a,a], "VEC4", 4)
    lift = accessor([0,0,0, 0,1,0], "VEC3", 3)

    def clip(name, node, field, output):
        return dict(name=name, samplers=[dict(input=times, output=output)],
                    channels=[dict(sampler=0, target=dict(node=node, path=field))])

    asset = dict(asset=dict(version="2.0"), scene=0, scenes=[dict(nodes=[0,2])],
                 nodes=[dict(name="Root", children=[1]), dict(name="Arm", translation=[.5,0,0]),
                        dict(name="Skin", mesh=0, skin=0)],
                 meshes=[dict(primitives=[dict(attributes=attributes)])],
                 skins=[dict(joints=[0,1], inverseBindMatrices=bind, skeleton=0)],
                 animations=[clip("Turn",1,"rotation",rotation), clip("Lift",0,"translation",lift)],
                 bufferViews=views, accessors=streams,
                 buffers=[dict(byteLength=len(raw), uri="data:application/octet-stream;base64,"+
                               base64.b64encode(raw).decode())])
    path.write_text(json.dumps(asset))


def close(a,b):
    assert math.dist(a,b) < 2e-5, (a,b)


def reject(fn,*args,**kwargs):
    try:
        fn(*args,**kwargs)
    except (TypeError, ValueError, RuntimeError, IndexError):
        return
    raise AssertionError(fn)


def imported(path):
    make_skin(path)
    actor = be.loadModel(str(path))
    other = be.loadModel(str(path))
    assert actor.animations()==["Turn","Lift"],actor.animations()
    assert actor.nodeParent("Arm")=="Root" and {"Arm","Root"}<=set(actor.bones())
    actor.playAnimation("Turn", loop=False)
    actor.updateAnimation(1)
    assert not actor.isAnimationPlaying() and actor.animationTime()==1
    close(actor.vertices(True)[2],(-.125,.625,0))
    close(other.vertices(True)[2],(1,1,0))
    actor.playAnimation("Lift",fade=.5)
    close(actor.vertices(True)[2],(-.125,.625,0))
    actor.updateAnimation(.25)
    close(actor.nodePosition("Arm"),(.5,.125,0))
    before = actor.vertices(True)[2]
    actor.playAnimation("Turn",fade=.4)
    close(before,actor.vertices(True)[2])
    actor.animationTime(.5)
    actor.pauseAnimation()
    actor.setNode("Root",pos=(0,1,0))
    close(actor.nodePosition("Arm"),(.5,1,0))
    reject(actor.setNodeParent,"Root","Arm")
    reject(actor.setNodeParent,"@model","Arm")
    actor.setNodeParent("Arm","Skin")
    close(actor.nodePosition("Arm"),(.5,0,0))
    assert actor.nodeParent("Arm")=="Skin" and other.nodeParent("Arm")=="Root"
    actor.resetHierarchy()
    close(actor.nodePosition("Arm"),(.5,1,0))
    actor.resetNode("Root")
    close(actor.nodePosition("Arm"),(.5,0,0))
    actor.setVertex(1,(.6,0,0))
    close(actor.vertices(True)[1],(.5+.1/math.sqrt(2),.1/math.sqrt(2),0))
    actor.resetMesh()
    actor.stopAnimation()
    close(actor.vertices(True)[2],(1,1,0))
    reject(actor.setMesh,actor.vertices(),[(0,1,2)])
    actor.addAnimation("Custom",[dict(time=0,pos=(0,0,0)),dict(time=1,pos=(0,1,0))],node="Root")
    actor.addAnimation("Custom",[dict(time=0,rotation=(0,0,0)),dict(time=1,rotation=(0,0,90))],node="Arm")
    actor.playAnimation("Custom",loop=False)
    actor.updateAnimation(1)
    close(actor.vertices(True)[2],(-.125,1.625,0))
    actor.render()
    be.flip()
    return actor


def procedural():
    cube=be.loadModel("cube",lit=False)
    other=be.loadModel("cube")
    source=cube.vertices()
    cube.addPhysics("static")
    other.pos(1.25,0,0)
    other.addPhysics("static")
    assert not cube.collidesWith(other)
    cube.setVertices([(2*x,y,z) for x,y,z in source])
    assert cube.collidesWith(other) and source==other.vertices()
    cube.resetMesh()
    assert not cube.collidesWith(other)
    cube.setMesh([(-1,0,0),(1,0,0),(0,1,0)],[(0,1,2)],uv=[(0,0),(1,0),(.5,1)])
    assert len(cube.vertices())==3 and len(cube.triangles())==1
    reject(cube.setMesh,cube.vertices(),[(0,1,3)])
    reject(cube.setVertex,0,(math.inf,0,0))
    reject(cube.setVertices,[(0,0,0)])
    cube.render()
    cube.resetMesh()
    assert source==cube.vertices()
    cube.render()
    be.flip()
    keys=[dict(time=0,pos=(-1,0,0)),dict(time=1,pos=(1,0,0))]
    reject(cube.addAnimation,"Bad",keys[::-1])
    reject(cube.playAnimation,"Missing")
    reject(cube.setNode,"Missing")
    cube.addAnimation("Slide",keys)
    reject(cube.addAnimation,"Slide",keys)
    reject(cube.playAnimation,"Slide",speed=0)
    reject(cube.playAnimation,"Slide",fade=math.nan)
    assert cube.animationLength("Slide")==1
    cube.playAnimation("Slide",speed=2)
    cube.updateAnimation(.625)
    cube.playAnimation("Slide",speed=2)
    assert cube.animationTime()==.25 and cube.animationSpeed()==2
    assert cube.pos()==(0,0,0) and cube.currentAnimation()=="Slide"
    be.flip()
    assert cube.animationTime()==.25
    cube.animationSpeed(1)
    cube.pauseAnimation()
    cube.updateAnimation(.1)
    assert cube.animationTime()==.25
    cube.resumeAnimation()
    time.sleep(.01)
    be.flip()
    assert cube.animationTime()>.25
    cube.animationAuto(False)
    cube.animationTime(0)
    cube.color((245,45,15))
    cube.render()
    cube.animationTime(1)
    cube.color((15,45,245))
    cube.render()
    be.renderScene()
    gl=ctypes.CDLL("libGL.so.1")
    rgba=(ctypes.c_ubyte*(192*128*4))()
    gl.glReadPixels(0,0,192,128,0x1908,0x1401,rgba)
    assert gl.glGetError()==0
    # Both snapshots of a single instance must survive in the deferred pass.
    row=bytes(rgba[192*64*4:192*65*4])
    assert max(row[:96*4:4])>200 and max(row[96*4+2::4])>200
    be.flip()
    assert cube.animationTime()==1
    cube.stopAnimation()
    assert not cube.currentAnimation()
    close(cube.vertices(True)[0],source[0])
    cube.playAnimation("Slide")
    cube.unload()
    reject(cube.vertices)
    be.flip()


if __name__=="__main__":
    be.start(192,128)
    try:
        be.setFPS(0)
        be.windowColor((0,0,0))
        be.camera.pos(0,0,5)
        be.camera.pitch(0)
        be.camera.yaw(0)
        be.camera.fov(60)
        be.setLighting(True)
        with tempfile.TemporaryDirectory() as folder:
            actor=imported(Path(folder)/"animation.gltf")
        example=Path(__file__).resolve().parents[1]/"Scout.gltf"
        robot=be.loadModel(str(example))
        assert robot.animations()==["Idle","Walk","Wave"]
        robot.playAnimation("Walk")
        robot.updateAnimation(.2)
        antenna=robot.nodePosition("Beacon")
        robot.setNode("Antenna",scale=(1,2,1))
        assert math.dist(antenna,robot.nodePosition("Beacon"))>.3
        robot.resetNode()
        close(antenna,robot.nodePosition("Beacon"))
        robot.unload()
        procedural()
        actor.playAnimation("Turn")
    finally:
        be.quit()
    reject(actor.animations)
    print("ANIMATION_OK",sys.version.split()[0])
