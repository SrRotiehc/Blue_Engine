#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace blue::audio {

// Native-rate PCM is shared by all active plays of the same sound.
struct Clip {
    unsigned rate, channels;
    std::vector<float> samples;
    std::size_t frames() const { return samples.size() / channels; }
};
using Samples = std::shared_ptr<const Clip>;
struct Sound {
    Samples clip;
    double duration() const;
    void unload();
};
struct Playback {
    std::uint64_t id;
};

// A sound addresses every play of that asset. A playback addresses just one.
struct Target {
    const Clip* clip = nullptr;
    std::uint64_t id = 0;
    Target(const Sound& s) : clip(s.clip.get()) {}
    Target(const Playback& p) : id(p.id) {}
};

Sound loadSound(const std::string& path);
Playback playSound(const Sound& sound, double volume, bool loop);
void pauseSound(Target target);
void resumeSound(Target target);
void stopSound(Target target);
void setSoundVolume(Target target, double volume);
bool isSoundPlaying(Target target);
bool isSoundPaused(Target target);
void setMasterVolume(double volume);
double getMasterVolume();
void stopAllSounds();
void collectFinished();
void shutdown();

} // namespace blue::audio
