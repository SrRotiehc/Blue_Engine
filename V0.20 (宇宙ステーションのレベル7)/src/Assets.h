#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace blue {
namespace anim { struct Rig; }

using Bytes = std::vector<std::uint8_t>;

struct Image {
    int width = 0, height = 0;
    Bytes rgba; // top row first, straight alpha
    void allocate(unsigned w, unsigned h, unsigned limit);
    void extendEdges();
};

struct TextureRef {
    std::string key; // resolved path or an embedded image ID within this model
    Bytes encoded;
    Image raw;
};

struct Surface {
    std::array<float, 4> color{1,1,1,1};
    std::shared_ptr<TextureRef> texture, normalMap;
};

struct DrawRange {
    std::uint32_t first = 0, count = 0;
    std::size_t surface = 0;
    bool hasUV = false;
};

struct MeshData {
    std::shared_ptr<anim::Rig> rig;
    static constexpr int stride = 5;
    std::vector<float> vertices; // interleaved XYZ UV
    // One normal per vertex, or zero for a flat face reconstructed by the shader.
    std::vector<std::array<float,3>> normals;
    std::vector<std::uint32_t> indices;
    bool hasUV = false;
    bool tiles = false;
    std::vector<Surface> surfaces;
    std::vector<DrawRange> ranges;
};

// Loaders do not depend on a Python interpreter or a graphics context.
MeshData loadObj(const std::string& path, bool materials = true);
MeshData loadMesh(const std::string& path, bool materials = true);
Image loadImage(const std::string& path, unsigned limit);
Image decodeImage(const Bytes& bytes, unsigned limit);
Image decodePng(const Bytes& bytes, unsigned limit);
Image decodeJpeg(const Bytes& bytes, unsigned limit);
Image decodeContainer(const Bytes& bytes, unsigned limit);

} // namespace blue
