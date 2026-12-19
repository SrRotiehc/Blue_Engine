// Stress shared PCM ownership under a running SDL callback with sanitizers.
#include "../src/Audio.h"
#include <cassert>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace blue::audio;

int main(int argc, char** argv) {
    assert(argc == 2);
    const std::string dir = std::string(argv[1]) + "/";
    auto load = [&](std::string ext) {
        auto sound = loadSound(dir + "tone." + ext);
        assert(sound.duration() > 0.46 && sound.duration() < 0.54);
        return sound;
    };
    std::weak_ptr<const Clip> retained;
    Playback voice{};
    {
        auto sound = load("wav");
        retained = sound.clip;
        voice = playSound(sound, 0.5, true);
    }
    assert(!retained.expired() && isSoundPlaying(voice));

    auto decode = [&] {
        for (int i = 0; i < 3; ++i)
            for (const auto* ext : {"flac", "ogg", "mp3", "aiff"}) load(ext);
    };
    std::thread first(decode), second(decode);
    auto effect = load("wav");
    for (int i = 0; i < 20000; ++i) {
        auto play = playSound(effect, 1, true);
        pauseSound(play);
        setSoundVolume(effect, 0.25);
        resumeSound(effect);
        stopSound(play);
    }
    first.join();
    second.join();
    assert(isSoundPlaying(voice));
    stopSound(voice);
    assert(retained.expired());
    retained = effect.clip;
    playSound(effect, 1, true);
    effect.unload();
    assert(retained.expired());
    shutdown();
    std::cout << "NATIVE_AUDIO_OK\n";
}
