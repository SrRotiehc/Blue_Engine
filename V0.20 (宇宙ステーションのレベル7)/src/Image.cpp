#include "Assets.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <cmath>
#include <sstream>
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
    // Preserve alpha and fill only two rings of transparent texels. A frozen
    // occupancy mask per pass makes the result independent of traversal order.
    bool clear=false,visible=false;
    for (std::size_t i=3;i<rgba.size() && !(clear && visible);i+=4) {
        clear|=rgba[i]==0;
        visible|=rgba[i]!=0;
    }
    if (!clear || !visible) return;
    using Word=std::uint32_t;
    const int groups=(width+31)/32,stride=groups+2;
    const std::size_t size=std::size_t(height+2)*stride;
    std::vector<Word> mask(size),expanded(size);
    for (int y=0;y<height;++y) {
        const auto* src=rgba.data()+std::size_t(y)*width*4;
        Word* row=mask.data()+(y+1)*stride+1;
        for (int x=0;x<width;++x) row[x/32]|=Word(src[4*x+3]!=0)<<(x%32);
    }
    for (int pass=0;pass<2;++pass) {
        for (int y=0;y<height;++y) {
            auto vertical=[&](int j){ return mask[j-stride]|mask[j]|mask[j+stride]; };
            for (int g=0;g<groups;++g) {
                int j=(y+1)*stride+1+g;
                Word bits=vertical(j);
                Word grown=bits|(bits<<1)|(bits>>1)|(vertical(j-1)>>31)|(vertical(j+1)<<31);
                if (g==groups-1 && width%32) grown&=(Word(1)<<(width%32))-1;
                if (!pass) expanded[j]=grown;
                Word pending=grown & ~mask[j];
                for (int x=32*g;pending;++x,pending>>=1) {
                    if (!(pending&1)) continue;
                    unsigned sum[3]{},weight=0;
                    for (int v=std::max(0,y-1);v<=std::min(height-1,y+1);++v)
                        for (int u=std::max(0,x-1);u<=std::min(width-1,x+1);++u) {
                            const auto* p=rgba.data()+4*(std::size_t(v)*width+u);
                            unsigned w=p[3];
                            if (pass && !w) w=(mask[(v+1)*stride+1+u/32]>>(u%32))&1;
                            weight+=w;
                            for (int c=0;c<3;++c) sum[c]+=w*p[c];
                        }
                    // Every pending pixel borders at least one occupied texel.
                    auto* dst=rgba.data()+4*(std::size_t(y)*width+x);
                    for (int c=0;c<3;++c) {
                        unsigned q=sum[c]/weight,r=sum[c]%weight;
                        dst[c]=static_cast<Byte>(q+(2*r>weight || (2*r==weight && (q&1))));
                    }
                }
            }
        }
        if (!pass) mask.swap(expanded);
    }
}

namespace {
unsigned le16(const Byte* p) { return p[0] | (unsigned(p[1]) << 8); }
unsigned le32(const Byte* p) { return le16(p) | (le16(p+2) << 16); }

// Radiance RGBE to the engine's existing display-referred RGBA8 storage.
// Support flat pixels and modern per-channel RLE. No environment lighting.
Image radiance(const Bytes& bytes, unsigned limit) {
    std::size_t pos = 0;
    auto line = [&]() {
        auto start = pos;
        while (pos < bytes.size() && bytes[pos]!='\n' && pos-start<4096) ++pos;
        if (pos>=bytes.size() || bytes[pos]!='\n') throw std::runtime_error("Bad Radiance header");
        std::string result(reinterpret_cast<const char*>(bytes.data()+start),pos-start);
        ++pos;
        if (!result.empty() && result.back()=='\r') result.pop_back();
        return result;
    };
    auto magic = line();
    if (magic!="#?RADIANCE" && magic!="#?RGBE") throw std::runtime_error("Invalid Radiance magic");
    bool rgbe = false;
    for (auto item=line(); !item.empty(); item=line()) rgbe |= item=="FORMAT=32-bit_rle_rgbe";
    std::istringstream resolution(line());
    std::string yAxis,xAxis;
    unsigned w=0,h=0;
    if (!rgbe || !(resolution >> yAxis >> h >> xAxis >> w) ||
        (yAxis!="-Y" && yAxis!="+Y") || (xAxis!="+X" && xAxis!="-X"))
        throw std::runtime_error("Expected Y-major Radiance RGBE");
    Image image;
    image.allocate(w,h,limit);
    Bytes row(w*4);
    auto read = [&]() -> Byte {
        if (pos==bytes.size()) throw std::runtime_error("Truncated RGBE data");
        return bytes[pos++];
    };
    for (unsigned j=0; j<h; ++j) {
        if (w>=8 && w<=32767 && bytes.size()-pos>=4 && bytes[pos]==2 && bytes[pos+1]==2 &&
            (bytes[pos+2]&128)==0) {
            unsigned width=256u*bytes[pos+2]+bytes[pos+3];
            if (width!=w) throw std::runtime_error("Invalid RGBE scanline width");
            pos += 4;
            for (unsigned c=0; c<4; ++c) {
                unsigned i=0;
                while (i<w) {
                    unsigned packet=read();
                    unsigned n=packet>128 ? packet-128 : packet;
                    if (!n || n>w-i) throw std::runtime_error("Invalid RGBE run");
                    Byte repeated=packet>128 ? read() : 0;
                    for (unsigned k=0; k<n; ++k,++i) row[4*i+c]=packet>128 ? repeated : read();
                }
            }
        } else {
            if (bytes.size()-pos<row.size()) throw std::runtime_error("Truncated RGBE row");
            std::memcpy(row.data(),bytes.data()+pos,row.size());
            pos+=row.size();
        }
        unsigned y=yAxis=="-Y" ? j : h-1-j;
        for (unsigned i=0;i<w;++i) {
            unsigned x=xAxis=="+X" ? i : w-1-i;
            Byte* dst=image.rgba.data()+4*(std::size_t(y)*w+x);
            int exponent=row[4*i+3];
            for (int c=0; c<3; ++c) {
                float v = exponent ? std::ldexp(float(row[4*i+c]),exponent-136) : 0.f;
                v = std::min(1.f,v);
                float srgb = v<=0.0031308f ? 12.92f*v : 1.055f*std::pow(v,1.f/2.4f)-0.055f;
                dst[c]=static_cast<Byte>(srgb*255.f+0.5f);
            }
            dst[3]=255;
        }
    }
    return image;
}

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
    if (bytes.size() >= 4 && (!std::memcmp(bytes.data(),"DDS ",4) ||
                              !std::memcmp(bytes.data(),"\xabKTX",4))) {
        image = decodeContainer(bytes, limit);
    } else if (bytes.size() >= 12 && !std::memcmp(bytes.data(),"RIFF",4) &&
        !std::memcmp(bytes.data()+8,"WEBP",4)) {
        WebPBitstreamFeatures info{};
        if (WebPGetFeatures(bytes.data(),bytes.size(),&info) != VP8_STATUS_OK || info.has_animation)
            throw std::runtime_error("Expected a static WebP texture");
        image.allocate(info.width, info.height, limit);
        if (!WebPDecodeRGBAInto(bytes.data(),bytes.size(),image.rgba.data(),image.rgba.size(),image.width*4))
            throw std::runtime_error("Cannot decode WebP");
    } else if (bytes[0] == '#' && bytes[1] == '?') image = radiance(bytes,limit);
    else if (bytes[0] == 137 && bytes[1] == 'P') image = decodePng(bytes, limit);
    else if (bytes[0] == 255 && bytes[1] == 216) image = decodeJpeg(bytes, limit);
    else if (bytes[0] == 'B' && bytes[1] == 'M') image = bitmap(bytes, limit);
    else image = targa(bytes, limit);
    image.extendEdges();
    return image;
}

Image loadImage(const std::string& path, unsigned limit) {
    if (path.find('\0')!=std::string::npos)
        throw std::invalid_argument("Image path contains a null character");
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
