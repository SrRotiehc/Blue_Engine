#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace blue {

struct MeshData {
    static constexpr int stride = 5;
    std::vector<float> vertices; // interleaved XYZ UV
    std::vector<std::uint32_t> indices;
    bool hasUV = false;
    bool tiles = false;
};

struct Image {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba; // top row first, straight alpha

    void allocate(unsigned w, unsigned h, unsigned limit);
    void extendEdges();
};

// Loaders do not depend on a Python interpreter or a graphics context.
MeshData loadObj(const std::string& path);
Image loadImage(const std::string& path, unsigned limit);
Image decodePng(const std::vector<std::uint8_t>& bytes, unsigned limit);
Image decodeJpeg(const std::vector<std::uint8_t>& bytes, unsigned limit);

} // namespace blue
