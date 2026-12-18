"""Exercise the real SDL callback without speakers or Python audio packages."""
from array import array
from itertools import groupby
from pathlib import Path
from tempfile import TemporaryDirectory
import os
import struct
import sys
import time
import wave

os.environ["SDL_AUDIODRIVER"] = "disk"
os.environ["SDL_DISKAUDIODELAY"] = "1"
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Compilations"))
import BlueEngine as be


def expect(error, func, *args):
    try:
        func(*args)
    except error as exc:
        assert str(exc)
    else:
        raise AssertionError((func, args))


def wait_until(test):
    deadline = time.monotonic() + 5
    while not test():
        assert time.monotonic() < deadline, "Audio callback timed out"
        time.sleep(0.002)


def output(root, name):
    path = root / (name + ".raw")
    os.environ["SDL_DISKAUDIOFILE"] = str(path)
    return path


def advance(path):
    # Wait for several real output buffers, independently of the host speed.
    size = path.stat().st_size if path.exists() else 0
    wait_until(lambda: path.exists() and path.stat().st_size >= size + 32768)


def wav(root, name, frames, channels=2):
    path = root / name
    with wave.open(str(path), "wb") as file:
        file.setparams((channels, 2, 48000, 0, "NONE", ""))
        file.writeframes(frames)
    return be.loadSound(str(path))


def check_levels(root):
    sound = wav(root, "音.wav", struct.pack("<hh", 16384, -8192) * 997)
    assert abs(sound.duration() - 997 / 48000) < 1e-8
    path = output(root, "levels")
    first = be.playSound(sound, volume=0.5, loop=True)
    advance(path)
    be.setSoundVolume(first, 0.25)
    advance(path)
    be.pauseSound(first)
    assert not be.isSoundPlaying(first) and be.isSoundPaused(sound)
    advance(path)
    be.resumeSound(sound)
    advance(path)
    second = be.playSound(sound, 0.5, True)
    advance(path)
    be.setMasterVolume(0.5)
    assert be.getMasterVolume() == 0.5
    advance(path)
    be.pauseSound(second)
    assert be.isSoundPlaying(sound) and be.isSoundPaused(sound)
    advance(path)
    be.setSoundVolume(sound, 0)
    advance(path)
    be.stopSound(sound)
    assert not be.isSoundPaused(second) and not be.isSoundPlaying(first)
    be.quit()
    pcm = array("f", path.read_bytes())
    assert pcm and all(r == -0.5 * l for l, r in zip(pcm[::2], pcm[1::2]))
    levels = [gain for gain, _ in groupby(pcm[::2])]
    if levels[0] == 0:
        levels.pop(0)
    assert levels == [0.25, 0.125, 0, 0.125, 0.375, 0.1875, 0.0625, 0], levels
    print("AUDIO_LEVELS_OK", levels)


def check_cursor(root):
    path = output(root, "cursor")
    sound = wav(root, "cursor.wav", struct.pack("<997h", *range(1, 998)), 1)
    play = be.playSound(sound, loop=True)
    advance(path)
    be.pauseSound(play)
    advance(path)
    be.resumeSound(play)
    advance(path)
    be.quit()
    pcm = array("f", path.read_bytes())
    assert pcm[::2] == pcm[1::2]
    sequence = [round(v * 32768) for v in pcm[::2] if v != 0]
    assert len(sequence) > 2048
    assert all(v == 1 + i % 997 for i, v in enumerate(sequence))


def check_controls(root):
    path = output(root, "controls")
    sound = wav(root, "fx.wav", struct.pack("<hh", 16384, 16384) * 480)
    for volume in [-0.1, 1.01, float("nan"), float("inf")]:
        expect(ValueError, be.playSound, sound, volume)
        expect(ValueError, be.setSoundVolume, sound, volume)
        expect(ValueError, be.setMasterVolume, volume)
    assert be.getMasterVolume() == 1
    once = be.playSound(sound)
    wait_until(lambda: not be.isSoundPlaying(once))
    assert not be.isSoundPaused(once)
    voices = [be.playSound(sound, loop=True) for _ in range(64)]
    be.stopSound(once)
    assert all(be.isSoundPlaying(v) for v in voices)
    expect(RuntimeError, be.playSound, sound)
    advance(path)
    be.stopAllSounds()
    assert not any(be.isSoundPlaying(v) for v in voices)
    be.playSound(sound, loop=True)
    sound.unload()
    sound.unload()
    assert not be.isSoundPlaying(sound)
    expect(RuntimeError, be.playSound, sound)
    be.quit()
    samples = array("f", path.read_bytes())
    assert max(samples) == 1 and samples.count(0.5) >= 960
    output(root, "restart")
    active = be.playSound(be.loadSound(str(root / "fx.wav")), loop=True)
    be.stopSound(voices[0])
    assert be.isSoundPlaying(active)
    be.quit()
    be.quit()
    assert not be.isSoundPlaying(active)
    for prefix in (b"RIFF", b"FORM", b"OggS", b"ID3", b"fLaC", b"bad"):
        (root / "bad").write_bytes(prefix + bytes(64))
        expect(RuntimeError, be.loadSound, str(root / "bad"))
    expect(RuntimeError, be.loadSound, str(root / "missing"))
    expect(ValueError, be.loadSound, "")


def check_codecs(root, fixtures):
    for ext in ("wav", "aiff", "flac", "mp3", "ogg"):
        path = output(root, ext)
        sound = be.loadSound(str(fixtures / ("tone." + ext)))
        assert abs(sound.duration() - 0.5) < 0.04, (ext, sound.duration())
        play = be.playSound(sound)
        wait_until(lambda: not be.isSoundPlaying(play))
        be.quit()
        left = array("f", path.read_bytes())[::2]
        assert 0.05 < max(left) < 0.2
        cycles = sum(a < 0 <= b for a, b in zip(left, left[1:]))
        assert 205 <= cycles <= 240, (ext, cycles)
        print("CODEC_OK", ext, sound.duration(), cycles)


with TemporaryDirectory() as tmp:
    root = Path(tmp)
    try:
        check_levels(root)
        check_cursor(root)
        check_controls(root)
        if len(sys.argv) == 2:
            check_codecs(root, Path(sys.argv[1]))
    finally:
        be.quit()
print("AUDIO_OK", sys.version.split()[0])
