#include "Assets.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <webp/decode.h>
#include <stdexcept>

namespace blue {
using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;

void Image::allocate(unsigned w, unsigned h, unsigned limit) {
    // Check both the device limit and the CPU allocation before any multiplication.
    constexpr unsigned maxPixels = 8192u * 8192u;
    if (!w || !h || w > limit || h > limit || w > maxPixels / h)
        throw std::runtime_error("Invalid or oversized texture dimensions");
    width = static_cast<int>(w);
    height = static_cast<int>(h);
    rgba.resize(std::size_t(w) * h * 4);
}

void Image::extendEdges() {
    // Give transparent texels their neighbors' RGB so GL_LINEAR leaves no dark
    // border. Distance stamps keep a pass independent of pixel traversal order.
    const std::size_t count = rgba.size() / 4;
    bool clear = false, visible = false;
    for (std::size_t i = 3; i < rgba.size() && !(clear && visible); i += 4) {
        clear |= rgba[i] == 0;
        visible |= rgba[i] != 0;
    }
    if (!clear || !visible) return;
    Bytes filled(count);
    for (int pass = 1; pass <= 2; ++pass) {
        bool changed = false;
        for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
            std::size_t i = std::size_t(y) * width + x;
            if (rgba[i*4+3] || filled[i]) continue;
            unsigned sum[3]{}, weight = 0;
            for (int v = std::max(0, y-1); v <= std::min(height-1, y+1); ++v)
                for (int u = std::max(0, x-1); u <= std::min(width-1, x+1); ++u) {
                    std::size_t j = std::size_t(v) * width + u;
                    unsigned w = rgba[4*j+3];
                    if (!w && filled[j] && filled[j] < pass) w = 1;
                    weight += w;
                    for (int c = 0; c < 3; ++c) sum[c] += w * rgba[4*j+c];
                }
            if (!weight) continue;
            for (int c = 0; c < 3; ++c) {
                unsigned q = sum[c] / weight, r = sum[c] % weight;
                // Round ties to even, matching the V0.15 edge colors.
                rgba[4*i+c] = static_cast<Byte>(q + (2*r > weight || (2*r == weight && (q & 1))));
            }
            filled[i] = static_cast<Byte>(pass);
            changed = true;
        }
        if (!changed) break;
    }
}

namespace {
unsigned le16(const Byte* p) { return p[0] | (unsigned(p[1]) << 8); }
unsigned le32(const Byte* p) { return le16(p) | (le16(p+2) << 16); }

Image bitmap(const Bytes& bytes, unsigned limit) {
    auto* p = bytes.data();
    if (bytes.size() < 54 || le32(p+14) < 40 || le16(p+26) != 1 ||
        (le16(p+28) != 24 && le16(p+28) != 32) || le32(p+30) != 0)
        throw std::runtime_error("Expected uncompressed 24- or 32-bit BMP");
    unsigned w = le32(p+18), h = le32(p+22), channels = le16(p+28)/8;
    bool topDown = (h >> 31) != 0;
    if (topDown) h = 0u - h;
    std::size_t offset = le32(p+10);
    std::size_t stride = (std::size_t(w)*channels + 3) & ~std::size_t(3);
    if (offset < 14ull + le32(p+14) || offset > bytes.size() || !stride ||
        h > (bytes.size()-offset)/stride) throw std::runtime_error("Truncated BMP");
    Image result;
    result.allocate(w, h, limit);
    for (unsigned y=0; y<h; ++y) {
        auto* src = p + offset + (topDown ? y : h-1-y)*stride;
        auto* dest = result.rgba.data() + 4*std::size_t(y)*w;
        for (unsigned x=0; x<w; ++x, src+=channels, dest+=4) {
            dest[0]=src[2]; dest[1]=src[1]; dest[2]=src[0]; dest[3]=255;
        }
    }
    return result;
}

Image targa(const Bytes& bytes, unsigned limit) {
    auto* p = bytes.data();
    if (bytes.size() < 18 || p[1] != 0 || (p[2] != 2 && p[2] != 10) ||
        (p[16] != 24 && p[16] != 32) || (p[17] & 0xc0))
        throw std::runtime_error("Unsupported image format");
    unsigned w=le16(p+12), h=le16(p+14), channels=p[16]/8;
    Image result;
    result.allocate(w,h,limit);
    std::size_t cursor=18+p[0], written=0, count=std::size_t(w)*h;
    while (written < count) {
        if (cursor >= bytes.size()) throw std::runtime_error("Truncated TGA");
        unsigned packet = p[2] == 10 ? p[cursor++] : 0;
        bool repeated = packet & 128;
        unsigned run = (packet & 127)+1;
        if (run > count-written || (repeated ? 1u : run)*channels > bytes.size()-cursor)
            throw std::runtime_error("Invalid TGA packet");
        for (unsigned j=0; j<run; ++j,++written) {
            unsigned x=written%w, y=written/w;
            if (p[17]&16) x=w-1-x;
            if (!(p[17]&32)) y=h-1-y;
            auto* dest=result.rgba.data()+4*(std::size_t(y)*w+x);
            const Byte* src=p+cursor+(repeated?0:j*channels);
            dest[0]=src[2]; dest[1]=src[1]; dest[2]=src[0]; dest[3]=channels==4?src[3]:255;
        }
        cursor += (repeated?1u:run)*channels;
    }
    return result;
}
} // namespace

Image decodeImage(const Bytes& bytes, unsigned limit) {
    if (bytes.size() < 2 || bytes.size() > 256u*1024*1024)
        throw std::runtime_error("Invalid image size");
    Image image;
    if (bytes.size() >= 12 && !std::memcmp(bytes.data(),"RIFF",4) &&
        !std::memcmp(bytes.data()+8,"WEBP",4)) {
        WebPBitstreamFeatures info{};
        if (WebPGetFeatures(bytes.data(),bytes.size(),&info) != VP8_STATUS_OK || info.has_animation)
            throw std::runtime_error("Expected a static WebP texture");
        image.allocate(info.width, info.height, limit);
        if (!WebPDecodeRGBAInto(bytes.data(),bytes.size(),image.rgba.data(),image.rgba.size(),image.width*4))
            throw std::runtime_error("Cannot decode WebP");
    } else if (bytes[0] == 137 && bytes[1] == 'P') image = decodePng(bytes, limit);
    else if (bytes[0] == 255 && bytes[1] == 216) image = decodeJpeg(bytes, limit);
    else if (bytes[0] == 'B' && bytes[1] == 'M') image = bitmap(bytes, limit);
    else image = targa(bytes, limit);
    image.extendEdges();
    return image;
}

Image loadImage(const std::string& path, unsigned limit) {
    try {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file) throw std::runtime_error("Cannot open image");
        auto length = file.tellg();
        if (length < 2 || length > 256*1024*1024) throw std::runtime_error("Invalid image size");
        Bytes bytes(static_cast<std::size_t>(length));
        file.seekg(0, std::ios::beg);
        if (!file.read(reinterpret_cast<char*>(bytes.data()), length)) throw std::runtime_error("Read error");
        return decodeImage(bytes, limit);
    } catch (const std::runtime_error& err) {
        throw std::runtime_error(path + ": " + err.what());
    }
}
} // namespace blue
