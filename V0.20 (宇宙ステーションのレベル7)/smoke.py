"""Exercise TheRottenEngine's two Linux binaries in a real SDL/OpenGL context."""
import base64
import ctypes
import hashlib
import struct
import sys
import tempfile
import zlib
from pathlib import Path


def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))


def png():
    header = struct.pack(">IIBBBBB", 8, 8, 8, 6, 0, 0, 0)
    rows = (bytes([0]) + bytes([240, 64, 32, 255]) * 8) * 8
    return (bytes.fromhex("89504e470d0a1a0a") + chunk(b"IHDR", header)
            + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


# A progressive 8x8 JPEG containing the same flat orange sample as the PNG.
JPEG = base64.b64decode(
    "/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAEBAQEBAQEBAQEBAQECAgMCAgICAgQDAwIDBQQFBQUE"
    "BAQFBgcGBQUHBgQEBgkGBwgICAgIBQYJCgkICgcICAj/2wBDAQEBAQICAgQCAgQIBQQFCAgICAgI"
    "CAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAj/wgARCAAIAAgDAREA"
    "AhEBAxEB/8QAFAABAAAAAAAAAAAAAAAAAAAABv/EABUBAQEAAAAAAAAAAAAAAAAAAAgJ/9oADAMB"
    "AAIQAxAAAAEGR62f/8QAFBABAAAAAAAAAAAAAAAAAAAAAP/aAAgBAQABBQJ//8QAFBEBAAAAAAAA"
    "AAAAAAAAAAAAAP/aAAgBAwEBPwF//8QAFBEBAAAAAAAAAAAAAAAAAAAAAP/aAAgBAgEBPwF//8QA"
    "FBABAAAAAAAAAAAAAAAAAAAAAP/aAAgBAQAGPwJ//8QAFBABAAAAAAAAAAAAAAAAAAAAAP/aAAgB"
    "AQABPyF//9oADAMBAAIAAwAAABAf/8QAFBEBAAAAAAAAAAAAAAAAAAAAAP/aAAgBAwEBPxB//8QA"
    "FBEBAAAAAAAAAAAAAAAAAAAAAP/aAAgBAgEBPxB//8QAFBABAAAAAAAAAAAAAAAAAAAAAP/aAAgB"
    "AQABPxB//9k="
)


directory = Path(__file__).resolve().parent / "Compilations"
sys.path.insert(0, str(directory))
import tre
import tre as be

assert tre is be and tre.__name__ == "tre" and tre.__version__ == "0.20"
assert all(cls.__module__ == "tre" for cls in
           (tre.Camera, tre.Model, tre.Hud, tre.Sound, tre.Playback, type(tre.setGPU())))
assert "BlueEngine" not in sys.modules
print("TRE_IMPORT_OK", sys.version.split()[0])

module = Path(be.__file__).resolve()
name = ("tre.cpython-311-x86_64-linux-gnu.so"
        if sys.version_info[:2] == (3, 11) else "tre.abi3.so")
assert module == directory / name, module
print(sys.version, module, hashlib.sha256(module.read_bytes()).hexdigest())
assert be._versions()["engine"] == "V0.20 (宇宙ステーションのレベル7)"
assert "_BlueEngine_loader" not in sys.modules
assert "PIL" not in sys.modules and "numpy" not in sys.modules
be.ver()
gpus = be.setGPU()
assert isinstance(gpus, list) and repr(gpus).startswith("Available GPUs")
assert str(gpus) == repr(gpus)
be.camera.pos((0, 0, 5))
assert not be.running()
be.camera.yaw(360)
assert be.camera.yaw() == 0
for func, value, error in [(be.setGPU, True, TypeError),
                           (be.setGPU, -1, ValueError),
                           (be.keyPressed, "not_a_key", ValueError),
                           (be.mouseBTPressed, False, TypeError),
                           (be.mouseBTPressed, 6, ValueError),
                           (be.camera.yaw, -1, ValueError),
                           (be.camera.fov, 180, ValueError),
                           (be.setFPS, True, TypeError),
                           (be.setFPS, -1, ValueError)]:
    try:
        func(value)
    except error as exc:
        assert str(exc)
    else:
        raise AssertionError((func, value, error))
be.setFPS()
be.setFPS(None)
be.setFPS(0)
gl = ctypes.CDLL("libGL.so.1")


def pixel(x, y):
    rgba = (ctypes.c_ubyte * 4)()
    gl.glReadPixels(x, y, 1, 1, 0x1908, 0x1401, rgba)
    assert gl.glGetError() == 0
    return tuple(rgba[:3])


def check_loaders(be, root):
    # A padded BGR scanline and an RLE TGA run exercise both other decoders.
    bmp = root / "sample.bmp"
    bmp.write_bytes(b"BM" + struct.pack("<IHHI", 58, 0, 0, 54)
                    + struct.pack("<IiiHHIIiiII", 40, 1, 1, 1, 24, 0, 4, 0, 0, 0, 0)
                    + bytes([32, 64, 240, 0]))
    tga = root / "sample.tga"
    tga.write_bytes(bytes([0, 0, 10]) + bytes(9) + struct.pack("<HHBB", 2, 1, 32, 40)
                    + bytes([129, 32, 64, 240, 255]))
    for filename, size in [(bmp, (1, 1)), (tga, (2, 1))]:
        icon = be.loadHud(str(filename))
        assert tuple(icon.imageSize()) == size
        icon.render(pos=(40, 4), size=(8, 8))
        assert pixel(44, 112) == (240, 64, 32)
        icon.unload()
    bad = root / "bad"
    for data in (b"not an image", png()[:-6], JPEG[:24], tga.read_bytes()[:-1], bmp.read_bytes()[:-3]):
        bad.write_bytes(data)
        try:
            be.loadHud(str(bad))
        except RuntimeError:
            pass
        else:
            raise AssertionError("Incomplete image accepted")
    bad.write_text("v 0 0 0\nf 1 0 1\n")
    try:
        be.loadModel(obj=str(bad))
    except RuntimeError as err:
        assert "line 2" in str(err)
    else:
        raise AssertionError("Invalid model accepted")
    print("LOADERS_OK")


def check_events(be):
    sdl = ctypes.CDLL("libSDL2-2.0.so.0")
    sdl.SDL_PushEvent.argtypes = [ctypes.c_void_p]
    sdl.SDL_PushEvent.restype = ctypes.c_int

    def push(kind, offset=0, *values):
        event = ctypes.create_string_buffer(56)  # size of SDL_Event on Linux x86_64
        struct.pack_into("=I", event, 0, kind)
        if values:
            struct.pack_into("=" + "i" * len(values), event, offset, *values)
        assert sdl.SDL_PushEvent(event) == 1

    be.flip()
    # KEYDOWN uses state/repeat at offsets 12/13 and scancode at 16.
    push(0x300, 12, 1, be._scancode("w"))
    push(0x300, 12, 257, be._scancode("r"))  # repeated key
    push(0x401, 16, 3)  # right mouse button
    push(0x403, 16, 2, -4, 0)
    push(0x403, 16, 1, -1, 1)  # flipped wheel
    push(0x400, 28, 4, -5)
    push(0x400, 28, 3, 6)
    be.flip()
    assert be.keyPressed(key="w") and not be.keyPressed("r")
    assert be.mouseBTPressed("Right Button") and be.mouseBTPressed(3)
    assert be.mouseScroll() == (1, -3), be.mouseScroll()
    assert be.mousePos() == (7, 1), be.mousePos()
    be.flip()
    assert not be.keyPressed("w") and not be.mouseBTPressed(3)
    assert be.mouseScroll() == be.mousePos() == (0, 0)
    # Exercise both shortcuts on a fixed window.
    assert be.windowMode() == "windowed" and not be.windowResizable()
    push(0x300, 12, 1, 68)  # F11
    be.flip()
    assert be.windowMode() == "fullscreen"
    push(0x300, 12, 257, 68)
    be.flip()
    assert be.windowMode() == "fullscreen"
    push(0x300, 12, 1, 40, 13, 0x100)  # Alt+Enter
    be.flip()
    assert be.windowMode() == "windowed" and be.windowSize() == (80, 60)
    assert not be.windowResizable()
    be.windowLimits((120, 90), (640, 480))
    be.windowAspect(4/3)
    be.windowSize(320, 200)
    assert be.windowSize() == (320, 240)
    be.windowAspect()
    be.windowLimits()
    be.windowBordered(False)
    assert not be.windowBordered()
    be.windowResizable(True)
    assert be.windowResizable()
    be.windowResizable(False)
    be.windowBordered(True)
    be.windowCenter()
    assert len(be.windowPosition()) == 2
    assert 0 <= be.windowMonitor() < be.monitorCount()
    for func, args in [(be.windowSize, (0, 1)), (be.windowAspect, (-2,)),
                       (be.windowMonitor, (be.monitorCount(),)), (be.windowOpacity, (1.1,)),
                       (be.windowMode, ("exclusive", 1, 1)), (be.windowMode, ("unknown",))]:
        try:
            func(*args)
        except ValueError:
            pass
        else:
            raise AssertionError(args)
        assert be.windowMode() == "windowed"
    be.windowMode("borderless")
    assert be.windowMode() == "borderless"
    be.toggleFullscreen()
    assert be.windowSize() == (320, 240)
    be.toggleFullscreen()
    assert be.windowMode() == "borderless"
    if be.displayModes():
        be.windowMode("exclusive", *be.displayModes()[0])
        assert be.windowMode() == "exclusive"
    be.windowMode("fullscreen")
    be.windowMode("windowed")
    be.flip()
    assert be.windowSize() == (320, 240) and not be.windowResizable()
    sdl.SDL_GetCurrentVideoDriver.restype = ctypes.c_char_p
    if sdl.SDL_GetCurrentVideoDriver() == b"x11":
        sdl.SDL_GL_GetCurrentWindow.restype = ctypes.c_void_p
        sdl.SDL_GetWindowFlags.argtypes = [ctypes.c_void_p]
        window = sdl.SDL_GL_GetCurrentWindow()
        be.windowOpacity(0.75)
        assert abs(be.windowOpacity()-0.75) < 0.01
        be.windowOpacity(1)
        for resizable in (True, False):
            be.windowResizable(resizable)
            for _ in range(10):
                for mode, expected in (("fullscreen", 0x1001), ("borderless", 0),
                                       ("exclusive", 1), ("windowed", 0)):
                    be.windowMode(mode)
                    be.flip()
                    flags = sdl.SDL_GetWindowFlags(window)
                    assert flags & 0x1001 == expected, (mode, hex(flags))
                    if mode == "borderless":
                        assert flags & 16, hex(flags)
                    if mode == "windowed":
                        assert not flags & 16 and bool(flags & 32) == resizable
                        assert be.windowSize() == (320, 240)
        print("X11_WINDOW_FLAGS_OK", sys.version.split()[0])
    print("WINDOW_OK", sys.version.split()[0], be.displayModes()[:1])
    push(0x100)  # SDL_QUIT
    be.flip()
    assert not be.running()
    print("INPUT_OK")


def check_lighting(tmp):
    # Compare actual pixels, including a receiver submitted before the caster.
    gl = ctypes.CDLL("libGL.so.1")
    be.start(160, 120)
    try:
        wall = be.loadModel("plane", scale=7, color=(160, 160, 160))
        box = be.loadModel("cube", pos=(0, 0, 1.2))
        def sample(model, x=80, caster=False):
            model.render()
            if caster:
                box.render()
            be.renderScene()
            result = pixel(x, 60)
            assert gl.glGetError() == 0
            be.flip()
            return result
        default = sample(wall)
        assert max(default) > 50 and default != (160, 160, 160), default
        settings = Path(tmp)/"sun.txt"
        def configure(extra=""):
            settings.write_text("sun_direction = 1 0 1\nshadow_size = 512\nshadow_distance = 8\n"
                                "ambient = 0.12\nspecular = 0\n"+extra)
            be.loadLighting(str(settings))
        configure("indirect = 0\n")
        lit = sample(wall, 55)
        shadow = sample(wall, 55, True)
        assert lit[0] > shadow[0]+40, (lit, shadow)
        assert sample(wall,55,True)==shadow  # reused map
        # Invisible HUD submissions must not break the caster/receiver batch.
        hidden=be.loadHud("square",size=(10,20))
        hidden.opacity(0)
        distant=be.loadHud("circle",pos=(-200,-200),size=(30,40))
        distant.rotation(40)
        for hud in (hidden,distant):
            wall.render()
            hud.render()
            box.render()
            be.renderScene()
            assert pixel(55,60)==shadow
            be.flip()
        # A blocker outside the camera can still affect the light pass.
        box.pos(3.4,0,3.4)
        assert sample(wall,80,True)[0]<lit[0]-40
        assert sample(wall,80)==lit
        box.pos(0,0,1.2)
        assert sample(wall,55,True)==shadow
        box.addAnimation("Move",[dict(time=0,pos=(0,0,0)),dict(time=1,pos=(3,0,0))])
        box.playAnimation("Move",loop=False)
        box.updateAnimation(1)
        assert sample(wall,55,True)==lit
        box.stopAnimation()
        assert sample(wall,55,True)==shadow
        box.castShadow(False)
        assert sample(wall, 55, True) == lit
        box.castShadow(True)
        wall.receiveShadow(False)
        assert sample(wall, 55, True) == lit
        wall.receiveShadow(True)
        configure("shadows = false\nindirect = 0\n")
        assert sample(wall, 55, True) == lit
        # A tangent-space normal tilted away from the sun.
        path = Path(tmp)/"normal.tga"
        path.write_bytes(bytes([0,0,2])+bytes(9)+bytes([1,0,1,0,24,32,170,128,8]))
        tilted = be.loadModel("plane", normalMap=str(path), scale=7, color=(160,160,160))
        mapped = sample(tilted)
        assert mapped[0]+40 < lit[0], (mapped, lit)
        configure("normal_maps = false\nindirect = 0\n")
        assert sample(tilted) == lit
        obj = Path(tmp)/"vertex.obj"
        obj.write_text("v -2 -2 0\nv 2 -2 0\nv 0 2 0\nvn -1 0 0.25\nf 1//1 2//1 3//-1\n")
        assert sample(be.loadModel(str(obj)))[0] < lit[0]-30
        for bad in ("shadow_size = 300", "ambient = nan", "sun_direction = 0 0 0", "unknown = 1"):
            settings.write_text(bad)
            try:
                be.loadLighting(str(settings))
            except ValueError:
                pass
            else:
                raise AssertionError(bad)
            assert sample(tilted) == lit
        # Internal resolution survives all four SDL modes.
        be.setResolution(96, 54)
        tile = be.loadHud("square", pos=(44,23), size=(8,8), color=(21,59,211))
        for mode in ("fullscreen", "borderless", "exclusive", "windowed"):
            be.windowMode(mode)
            wall.render()
            tile.render()
            assert be.resolution() == (96,54) and pixel(48,27)==(21,59,211)
            be.flip()
            assert gl.glGetError()==0
        be.setResolution()
        assert be.resolution()==(160,120)
        # Sunlight bouncing off a red wall adds red to the floor, regardless
        # of submission order. Use the same light settings for both frames.
        floor = be.loadModel("cube",pos=(0,-0.6,0),scale=(20,0.2,20),color=(200,200,200))
        red = be.loadModel("cube",color=(210,22,8))
        be.camera.pos(0,2,4)
        be.camera.pitch(25)
        def reflected(gain, reverse=False):
            settings.write_text(f"indirect = {gain}\nshadow_size=512\nshadow_distance=8\nsun_direction=-1 1 1\n")
            be.loadLighting(str(settings))
            for model in ((red,floor) if reverse else (floor,red)):
                model.render()
            be.renderScene()
            frame = (ctypes.c_ubyte*(160*120*4))()
            gl.glReadPixels(0,0,160,120,0x1908,0x1401,frame)
            assert gl.glGetError()==0
            be.flip()
            return bytes(frame)
        direct = reflected(0)
        bounced = reflected(1)
        assert bounced == reflected(1,True)
        delta = [b-a for a,b in zip(direct[::4],bounced[::4])]
        assert max(delta)>3 and sum(d>1 for d in delta)>10
        print("BOUNCE_OK", sys.version.split()[0], max(delta))
        be.camera.pos(0,0,5)
        be.camera.pitch(0)
        print("LIGHTING_OK", sys.version.split()[0], default, lit, shadow, mapped)
    finally:
        be.quit()


with tempfile.TemporaryDirectory() as tmp:
    if "--events" in sys.argv:
        check_lighting(tmp)
    obj = Path(tmp) / "triangle.obj"
    obj.write_text("v -1 -1 0\nv 1 -1 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0.5 1\nf 1/1 2/2 3/3\n")
    tex = Path(tmp) / "texture.png"
    tex.write_bytes(png())
    jpg = Path(tmp) / "photo.jpg"
    jpg.write_bytes(JPEG)
    tre.start(160, 120)
    be.setLighting(False)  # Reference colors for texture and geometry tests.
    try:
        sdl = ctypes.CDLL("libSDL2-2.0.so.0")
        sdl.SDL_GL_GetCurrentWindow.restype = ctypes.c_void_p
        sdl.SDL_GetWindowTitle.argtypes = [ctypes.c_void_p]
        sdl.SDL_GetWindowTitle.restype = ctypes.c_char_p
        window = sdl.SDL_GL_GetCurrentWindow()
        assert window and sdl.SDL_GetWindowTitle(window) == b"TheRottenEngine"
        be.windowTitle("TRE test")
        assert sdl.SDL_GetWindowTitle(window) == b"TRE test"
        be.ver()
        assert be.running() and be.gpuName()
        assert be.deltaTime() == 1 / 60
        assert be.setGPU() == gpus
        assert not be.mouseBTPressed("LEFT Button")
        assert isinstance(be.keyDown("w"), bool)
        assert len(be.mousePosXY()) == 2
        be.windowColor((0, 0, 0))
        be.setShade((255, 255, 255))
        model = be.loadModel(obj=str(obj), texture=str(tex), scale=(1, 1, 1))
        model.scale(1)
        model.render()
        center = pixel(80, 60)
        assert center[0] > 220 and center[2] < 50, center
        assert pixel(12, 108) == (0, 0, 0)
        hud = be.loadHud(str(tex))
        hud.render(pos=(4, 4), size=(16, 16))
        corner = pixel(12, 108)
        assert corner[0] > 220 and corner[2] < 50, corner
        photo = be.loadHud(str(jpg))
        assert tuple(photo.imageSize()) == (8, 8)
        photo.render(pos=(24, 4))
        rgb = pixel(28, 112)
        assert all(abs(x-y) < 5 for x, y in zip(rgb, (240, 64, 32))), rgb
        check_loaders(be, Path(tmp))
        be.flip()
        assert 0 <= be.deltaTime() <= 0.1
        hud.unload()
        model.unload()
        be.stop()
        assert not be.running()
    finally:
        be.quit()
    assert not be.running()
    be.start(80, 60, "Restart")
    assert be.running() and be.deltaTime() == 1 / 60
    if "--events" in sys.argv:
        be.windowIcon(str(jpg))
        check_events(be)
    be.quit()
    be.quit()
    if "--events" in sys.argv:
        be.start(mode="exclusive")
        assert be.windowMode() == "exclusive"
        be.quit()
        for mode in ("fullscreen", "borderless"):
            be.start(320, 240, mode=mode)
            assert be.windowMode() == mode
            be.toggleFullscreen()
            assert be.windowSize() == (320, 240)
            be.quit()
    assert "PIL" not in sys.modules and "numpy" not in sys.modules
    print("RENDER_OK", sys.version.split()[0], name, center, corner)


if "--events" in sys.argv:
    import runpy
    runpy.run_path(str(Path(__file__).parent/"tests"/"physics.py"),run_name="__main__")
    runpy.run_path(str(Path(__file__).parent/"tests"/"animation.py"),run_name="__main__")
    runpy.run_path(str(Path(__file__).parent/"tests"/"rendering.py"),run_name="__main__")
    runpy.run_path(str(Path(__file__).parent/"tests"/"regressions.py"),run_name="__main__")
