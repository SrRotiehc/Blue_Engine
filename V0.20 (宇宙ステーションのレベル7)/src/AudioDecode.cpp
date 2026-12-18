#include "Audio.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <mutex>
#include <stdexcept>

#define DR_WAV_NO_STDIO
#define DR_WAV_IMPLEMENTATION
#include <dr_wav.h>
#define DR_FLAC_NO_STDIO
#define DR_FLAC_IMPLEMENTATION
#include <dr_flac.h>
#define DR_MP3_NO_STDIO
#define DR_MP3_IMPLEMENTATION
#include <dr_mp3.h>
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_NO_INTEGER_CONVERSION
#include <stb_vorbis.c>

namespace blue::audio {
namespace {
constexpr std::size_t maxBytes = 128u << 20;
constexpr std::size_t maxSamples = (256u << 20) / sizeof(float);

// Never size a buffer from an untrusted frame count in a file header.
template<class Reader>
Sound decode(unsigned rate, unsigned channels, Reader read) {
    if (channels != 1 && channels != 2)
        throw std::runtime_error("Expected mono or stereo audio");
    if (rate < 1000 || rate > 384000)
        throw std::runtime_error("Unsupported sample rate");
    auto clip = std::make_shared<Clip>();
    clip->rate = rate;
    clip->channels = channels;
    constexpr std::size_t chunk = 4096;
    std::array<float, chunk * 2> block;
    while (auto frames = read(block.data(), chunk)) {
        const std::size_t count = frames * channels;
        if (frames > chunk || count > maxSamples - clip->samples.size())
            throw std::runtime_error("Decoded sound exceeds 256 MiB");
        for (std::size_t i = 0; i < count; ++i) {
            if (!std::isfinite(block[i])) throw std::runtime_error("Non-finite audio sample");
            block[i] = std::clamp(block[i], -1.0f, 1.0f);
        }
        clip->samples.insert(clip->samples.end(), block.begin(), block.begin() + count);
    }
    if (clip->samples.empty()) throw std::runtime_error("Sound contains no playable frames");
    return {std::move(clip)};
}

Sound decodeFile(const unsigned char* data, std::size_t size) {
    auto starts = [&](const char* s) { return std::memcmp(data, s, 4) == 0; };
    if (starts("RIFF") || starts("RIFX") || starts("RF64") || starts("FORM")) {
        drwav wav;
        if (!drwav_init_memory(&wav, data, size, nullptr))
            throw std::runtime_error("Invalid WAV or AIFF file");
        std::unique_ptr<drwav, decltype(&drwav_uninit)> guard(&wav, drwav_uninit);
        return decode(wav.sampleRate, wav.channels, [&](float* out, unsigned n) {
            return drwav_read_pcm_frames_f32(&wav, n, out);
        });
    }
    if (starts("fLaC")) {
        // The first open initializes dr_flac's process-wide CPU feature flags.
        static std::mutex flacOpen;
        std::unique_lock<std::mutex> lock(flacOpen);
        std::unique_ptr<drflac, decltype(&drflac_close)> flac(
            drflac_open_memory(data, size, nullptr), drflac_close);
        lock.unlock();
        if (!flac) throw std::runtime_error("Invalid FLAC file");
        return decode(flac->sampleRate, flac->channels, [&](float* out, unsigned n) {
            return drflac_read_pcm_frames_f32(flac.get(), n, out);
        });
    }
    if (starts("OggS")) {
        // Concurrent loads release the GIL. stb_vorbis initializes a shared CRC table.
        static std::mutex vorbisMutex;
        std::lock_guard<std::mutex> lock(vorbisMutex);
        std::unique_ptr<stb_vorbis, decltype(&stb_vorbis_close)> vorbis(
            stb_vorbis_open_memory(data, static_cast<int>(size), nullptr, nullptr), stb_vorbis_close);
        if (!vorbis) throw std::runtime_error("Expected an Ogg Vorbis stream");
        const auto info = stb_vorbis_get_info(vorbis.get());
        return decode(info.sample_rate, info.channels, [&](float* out, unsigned n) -> unsigned {
            int got = stb_vorbis_get_samples_float_interleaved(
                vorbis.get(), info.channels, out, n * info.channels);
            if (got < 0 || stb_vorbis_get_error(vorbis.get()) != VORBIS__no_error)
                throw std::runtime_error("Invalid Vorbis data");
            return static_cast<unsigned>(got);
        });
    }
    if (std::memcmp(data, "ID3", 3) == 0 || (data[0] == 0xff && (data[1] & 0xe0) == 0xe0)) {
        drmp3 mp3;
        if (!drmp3_init_memory(&mp3, data, size, nullptr))
            throw std::runtime_error("Invalid MP3 file");
        std::unique_ptr<drmp3, decltype(&drmp3_uninit)> guard(&mp3, drmp3_uninit);
        return decode(mp3.sampleRate, mp3.channels, [&](float* out, unsigned n) {
            return drmp3_read_pcm_frames_f32(&mp3, n, out);
        });
    }
    throw std::runtime_error("Expected WAV, AIFF, MP3, FLAC or Ogg Vorbis audio");
}
} // namespace

Sound loadSound(const std::string& path) {
    if (path.empty() || path.find('\0') != std::string::npos)
        throw std::invalid_argument("A sound needs a valid file path");
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("Cannot open sound: " + path);
    const std::streamoff size = file.tellg();
    if (size < 12 || size > static_cast<std::streamoff>(maxBytes))
        throw std::runtime_error("Invalid or oversized audio file (128 MiB limit): " + path);
    std::vector<unsigned char> data(static_cast<std::size_t>(size));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(data.data()), size))
        throw std::runtime_error("Cannot read sound: " + path);
    try {
        return decodeFile(data.data(), data.size());
    } catch (const std::runtime_error& e) {
        throw std::runtime_error(std::string(e.what()) + ": " + path);
    }
}
} // namespace blue::audio
