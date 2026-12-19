"""Scout and the moving floor. Keys 1, 2 and 3 toggle the three rendering paths."""
import math
from pathlib import Path

import BlueEngine as be


def main():
    be.start(960, 540, "BlueEngine | 1 Skinning   2 Instancing   3 HUD   Esc Quit")
    try:
        be.windowColor((15, 24, 43))
        be.camera.pos(0, 3.6, 7.8)
        be.camera.pitch(16)
        be.camera.fov(39)
        scout = be.loadModel(str(Path(__file__).with_name("Scout.gltf")))
        scout.playAnimation("Wave")
        platform = be.loadModel("cylinder", pos=(0,-.12,0), scale=(3.5,.24,3.5),
                                color=(159,204,223))
        tile = be.loadModel("cube", scale=(.57, .6, .57))
        grid = [(.62*x, .62*z, math.hypot(x,z))
                for z in range(-10, 6) for x in range(-12, 13) if x*x+z*z > 10]
        palette = [(35, 68, 112), (49, 93, 140), (60, 125, 175), (43, 85, 138)]
        colors = [palette[int(r) % len(palette)] for _, _, r in grid]
        bar = be.loadHud("capsule", size=(8,24))
        flags = [True]*3
        switches = [be.setGpuSkinning, be.setInstancing, be.setHudBatching]
        be.setHudBatching(True)
        t = 0
        elapsed = 1
        while be.running():
            if be.keyPressed("escape"):
                break
            for i, switch in enumerate(switches):
                if be.keyPressed(str(i+1)):
                    flags[i] = not flags[i]
                    switch(flags[i])
                    elapsed = 1
            t += be.deltaTime()
            elapsed += be.deltaTime()
            tile.renderInstances([(x, -.6+.22*math.sin(1.3*r-3*t), z)
                                  for x, z, r in grid], colors=colors)
            platform.render()
            scout.render()
            for i in range(72):
                height = 9 + 16*(1+math.sin(.35*i-3*t))
                bar.render(pos=(50+i*12, 511-height), size=(7,height),
                           color=(93,220,210) if flags[i//24] else (255,147,76))
            be.flip()
            if elapsed > .4:
                elapsed = 0
                stats = be.renderStats()
                state = ["on" if flag else "off" for flag in flags]
                be.windowTitle(f"1 Skin {state[0]} ({stats['poseBytes']} B)  |  "
                               f"2 Instancing {state[1]} ({stats['draws3D']} 3D draws)  |  "
                               f"3 HUD {state[2]} ({stats['hudDraws']} draws)  |  Esc Quit")
    finally:
        be.quit()


if __name__ == "__main__":
    main()
