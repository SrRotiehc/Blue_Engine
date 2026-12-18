"""BlueEngine V0.20 physics playground. A/D move, Space jumps, R resets."""
import BlueEngine as be


def build():
    models = []

    def add(shape, pos, size, color, body="static", tilt=0, **options):
        model = be.loadModel(shape, pos=pos, scale=size, color=color, rotation=(0,0,tilt % 360))
        model.addPhysics(body, **options)
        models.append(model)
        return model

    add("cube", (0,-.24,0), (15,.48,5), (146,174,203))
    add("cube", (0,3.6,-2.7), (15,8,.4), (71,95,134))
    for side in (-1,1):
        add("cube", (side*6,.55,0), (.25,1.1,5), (99,132,176))
    add("cube", (-3.7,1.65,0), (4,.24,2), (62,186,187), tilt=-20, friction=.2)
    add("cube", (4.1,.53,0), (2.4,1.06,2), (87,116,181))
    for i in range(3):
        add("cube", (1.25,1.1+i*1.22,0), .82, (69,153+25*i,205),
            "dynamic", friction=.45)
    add("sphere", (4.15,4.6,0), 1.16, (244,190,67), "dynamic", restitution=.8)
    player = add("sphere", (-4.8,4.15,0), 1.05, (252,103,60),
                 "dynamic", friction=.08, restitution=.24)
    return models, player


def main():
    be.start(960,540,"BlueEngine | Physics",resizable=True)
    try:
        be.camera.pos(0,4.9,13)
        be.camera.pitch(12)
        be.camera.fov(36)
        be.windowColor((34,49,75))
        models, player = build()
        while be.running():
            if be.keyPressed("escape"):
                break
            if be.keyPressed("r") or player.pos()[1] < -5:
                for model in models:
                    model.unload()
                models, player = build()
            direction = int(be.keyDown("d"))-int(be.keyDown("a"))
            player.force((direction*12,0,0))
            if be.keyPressed("space") and player.isGrounded():
                player.applyImpulse((0,7,0))
            for model in models:
                model.render()
            be.flip()
    finally:
        be.quit()


if __name__=="__main__":
    main()
