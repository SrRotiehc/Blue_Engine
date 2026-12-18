"""Scout. 1/2/3 switch clips, Space pauses, E changes the antenna, R resets."""
from pathlib import Path
import BlueEngine as be


def stage():
    parts = []

    def add(shape, pos, scale, color, **options):
        parts.append(be.loadModel(shape, pos=pos, scale=scale, color=color, **options))
        return parts[-1]

    ink = (28, 43, 64)
    slate = (48, 66, 93)
    glow = (80, 223, 232)
    add("cube", (0,-.35,0), (24,.2,20), slate)
    add("cube", (0,3,-4.4), (22,8,.4), ink)
    for x in range(-7,8,2):
        add("cube", (x,2.1,-4.13), (1.966,5.1,.14), (42,61,86))
    for y in (.2,.38):
        add("cube", (0,y,-4), (20,.055,.04), glow if y<.3 else slate, lit=False)
    for side in (-1,1):
        for x in (3.4,5.4):
            add("cube", (side*x,2.2,-3.7), (.25,5.0,.54), ink)
            add("cube", (side*x,2.8,-3.41), (.075,2.5,.05), (157,203,227), lit=False)
        for i in range(3):
            add("cube", (side*(2.95+.22*i),-.24,-.25), (.103,.03,1.3), (255,165,64),
                rotation=(0,side*25%360,0))
    add("cylinder", (0,-.15,0), (4.7,.19,4.7), ink)
    add("cylinder", (0,-.06,0), (4.62,.055,4.62), glow, lit=False)
    add("cylinder", (0,-.026,0), (4.47,.052,4.47), (150,179,202))
    add("cylinder", (0,.002,0), (4.15,.008,4.15), (184,205,219))
    return parts


def main():
    be.start(960,540,"Scout | 1 Idle   2 Walk   3 Wave   Space Pause   E Antenna   R Reset",resizable=True)
    try:
        be.camera.pos(0,2.85,7.1)
        be.camera.pitch(9)
        be.camera.fov(34)
        be.windowColor((26,39,57))
        parts=stage()
        scout=be.loadModel(str(Path(__file__).with_name("Scout.gltf")),rotation=(0,340,0))
        scout.playAnimation("Idle")
        extended=False
        while be.running():
            if be.keyPressed("escape"):
                break
            for key,clip in (("1","Idle"),("2","Walk"),("3","Wave")):
                if be.keyPressed(key):
                    scout.playAnimation(clip,fade=.26)
            if be.keyPressed("space"):
                if scout.isAnimationPlaying():
                    scout.pauseAnimation()
                else:
                    scout.resumeAnimation()
            if be.keyPressed("e"):
                extended=not extended
                if extended:
                    scout.setNode("Antenna",rotation=(0,0,-25),scale=(1.25,1.75,1.25))
                else:
                    scout.resetNode("Antenna")
            if be.keyPressed("r"):
                extended=False
                scout.resetNode()
                scout.playAnimation("Idle",restart=True,fade=.2)
            for model in parts:
                model.render()
            scout.render()
            be.flip()
    finally:
        be.quit()


if __name__=="__main__":
    main()
