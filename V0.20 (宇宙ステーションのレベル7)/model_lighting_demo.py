"""Compare two animated copies of Scout. L, C and R affect only the right one."""
from pathlib import Path

import tre as be
from animation_demo import stage


def main():
    be.start(960, 540, "TRE | Model lighting", resizable=True)
    try:
        be.camera.pos(0, 2.85, 7.1)
        be.camera.pitch(10)
        be.camera.fov(33)
        be.windowColor((26, 39, 57))
        parts = stage()
        asset = str(Path(__file__).with_name("Scout.gltf"))
        left = be.loadModel(asset, pos=(-1.08, 0, 0), scale=.9, rotation=(0, 340, 0))
        right = be.loadModel(asset, pos=(1.08, 0, 0), scale=.9, rotation=(0, 340, 0),
                             lit=False, castShadow=False, receiveShadow=False)
        for robot in (left, right):
            robot.playAnimation("Wave")

        lit = cast = receive = False

        def show_status():
            def state(on):
                return "on" if on else "off"

            be.windowTitle(f"Right Scout   |   L  Lighting {state(lit)}   |   "
                           f"C  Cast {state(cast)}   |   R  Receive {state(receive)}   |   Esc  Exit")

        show_status()
        while be.running():
            if be.keyPressed("escape"):
                break
            if be.keyPressed("l"):
                lit = not lit
                right.lighting(lit)
                show_status()
            if be.keyPressed("c"):
                cast = not cast
                right.castShadow(cast)
                show_status()
            if be.keyPressed("r"):
                receive = not receive
                right.receiveShadow(receive)
                show_status()
            for obj in parts:
                obj.render()
            left.render()
            right.render()
            be.flip()
    finally:
        be.quit()


if __name__ == "__main__":
    main()
