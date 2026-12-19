"""TheRottenEngine V0.20 -- built-in meshes, no external art or Python packages."""
import math
import tre as be


def scene():
    models = []
    def add(shape, x,y,z, scale, color, rotation=(0,0,0)):
        models.append(be.loadModel(shape, pos=(x,y,z), scale=scale, color=color, rotation=rotation))

    # A studio, with a tiled base and a stepped wall.
    add("cube",0,-0.18,0,(48,.3,38),(177,190,210))
    for i in range(-6,7):
        for j in range(-4,4):
            add("cube",2*i,-.06,2*j,(1.985,.12,1.985),(201,211,223))
    add("cube",0,4,-5,(30,8,.3),(118,145,183))
    for i in range(13):
        add("cube",-6+i,1.4,-4.72,(.97,2.8,.22),(145,166,194))
    add("cube",0,2.88,-4.68,(15,.14,.36),(171,183,202))
    add("cube",0,3.04,-4.83,(15,.07,.19),(90,241,249))
    # Each object sits on a circular stone pedestal.
    for x,z,r,h in ((-2.6,.1,2.25,.33),(.05,-.65,2.65,.68),(2.72,.3,2.08,.23)):
        add("cylinder",x,.06,z,(r*.9,.12,r*.9),(48,63,96))
        add("cylinder",x,h*.5+.09,z,(r,h,r),(204,211,220))
    add("sphere",-2.6,1.29,.1,1.74,(245,110,50))
    add("torus",.05,1.902,-.65,2.42,(45,162,186),(66,26,0))
    add("cube",2.72,1.025,.3,1.41,(78,99,203),(0,32,0))
    add("sphere",2.72,2.065,.3,.67,(245,177,58))
    add("capsule",-.56,.25,1.85,1,(39,137,155),(0,330,90))
    add("sphere",.55,.32,2.0,.64,(229,95,69))
    return models


def main():
    be.start(1280,720,"TheRottenEngine V0.20 | Lighting",resizable=True)
    try:
        be.setResolution(1280,720)
        be.camera.pos(0,4.15,9)
        be.camera.pitch(17)
        be.camera.fov(42)
        objects=scene()
        enabled=True
        while be.running():
            if be.keyPressed("l"):
                enabled=not enabled
                be.setLighting(enabled)
            if be.keyPressed("r"):
                be.loadLighting("lighting.txt")
                enabled=True
            if be.keyPressed("escape"):
                break
            for model in objects:
                model.render()
            be.flip()
    finally:
        be.quit()


if __name__=="__main__":
    main()
