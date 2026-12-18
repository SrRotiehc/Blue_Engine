// CPU decoding keeps the upload path identical on OpenGL 3.3 drivers without
// S3TC or BPTC. Read the largest 2D level only, never a cube face or array.
#include "Assets.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#define BCDECDEF static inline
#define BCDEC_IMPLEMENTATION
#include "vendor/bcdec.h"

namespace blue {
namespace {
using Byte = std::uint8_t;
enum class Format { R, RG, RGB, BGR, RGBA, BGRA, RGBX, BGRX, BC1, BC2, BC3, BC4, BC5, BC6U, BC6S, BC7 };

struct Level {
    unsigned width, height;
    Format format;
    std::size_t offset, length, pitch = 0;
    bool flipX = false, flipY = false;
};

void check(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}

unsigned u32(const Bytes& data, std::size_t i) {
    check(i <= data.size() && data.size()-i >= 4, "Truncated texture header");
    return unsigned(data[i]) | (unsigned(data[i+1])<<8) | (unsigned(data[i+2])<<16) | (unsigned(data[i+3])<<24);
}
std::uint64_t u64(const Bytes& data, std::size_t i) {
    return u32(data,i) | (std::uint64_t(u32(data,i+4))<<32);
}
constexpr unsigned code(const char* tag) {
    return unsigned(tag[0]) | (unsigned(tag[1])<<8) | (unsigned(tag[2])<<16) | (unsigned(tag[3])<<24);
}

Format dxgi(unsigned id) {
    switch (id) {
        case 61: return Format::R;
        case 49: return Format::RG;
        case 28: case 29: return Format::RGBA;
        case 87: case 91: return Format::BGRA;
        case 88: case 93: return Format::BGRX;
        case 71: case 72: return Format::BC1;
        case 74: case 75: return Format::BC2;
        case 77: case 78: return Format::BC3;
        case 80: return Format::BC4;
        case 83: return Format::BC5;
        case 95: return Format::BC6U;
        case 96: return Format::BC6S;
        case 98: case 99: return Format::BC7;
        default: throw std::runtime_error("Unsupported DDS DXGI format");
    }
}

Level dds(const Bytes& data) {
    check(data.size()>=128 && u32(data,4)==124 && u32(data,76)==32, "Invalid DDS header");
    check(!(u32(data,112) & 0x20fe00) && u32(data,24)<=1, "Expected a 2D DDS texture");
    Level level{u32(data,16),u32(data,12),Format::RGBA,128,data.size()-128};
    if (u32(data,80)&4) {
        switch (u32(data,84)) {
            case code("DXT1"): level.format=Format::BC1; break;
            case code("DXT3"): level.format=Format::BC2; break;
            case code("DXT5"): level.format=Format::BC3; break;
            case code("ATI1"): case code("BC4U"): level.format=Format::BC4; break;
            case code("ATI2"): case code("BC5U"): level.format=Format::BC5; break;
            case code("DX10"):
                check(data.size()>=148 && u32(data,132)==3 && !(u32(data,136)&4) &&
                      u32(data,140)==1, "Expected one 2D DDS DX10 texture");
                level.offset=148;
                level.length=data.size()-148;
                level.format=dxgi(u32(data,128));
                break;
            default: throw std::runtime_error("Unsupported DDS FourCC");
        }
    } else {
        auto bits=u32(data,88), r=u32(data,92), g=u32(data,96), b=u32(data,100), a=u32(data,104);
        if (bits==8 && r==255) level.format=Format::R;
        else {
            check((bits==24 || bits==32) && g==0xff00 && ((r==255 && b==0xff0000) ||
                  (b==255 && r==0xff0000)) && (!a || a==0xff000000), "Unsupported DDS channel layout");
            if (bits==24) level.format=r==255 ? Format::RGB : Format::BGR;
            else if (a) level.format=r==255 ? Format::RGBA : Format::BGRA;
            else level.format=r==255 ? Format::RGBX : Format::BGRX;
        }
    }
    if (u32(data,8)&8) level.pitch=u32(data,20);
    return level;
}

Format vulkan(unsigned id) {
    switch (id) {
        case 9: return Format::R;
        case 16: return Format::RG;
        case 23: case 29: return Format::RGB;
        case 30: case 36: return Format::BGR;
        case 37: case 43: return Format::RGBA;
        case 44: case 50: return Format::BGRA;
        case 131: case 132: case 133: case 134: return Format::BC1;
        case 135: case 136: return Format::BC2;
        case 137: case 138: return Format::BC3;
        case 139: return Format::BC4;
        case 141: return Format::BC5;
        case 143: return Format::BC6U;
        case 144: return Format::BC6S;
        case 145: case 146: return Format::BC7;
        default: throw std::runtime_error("Unsupported KTX2 format (Basis Universal is not supported)");
    }
}

Format glFormat(const Bytes& data) {
    if (u32(data,16)==0x1401 && u32(data,20)==1) { // GL_UNSIGNED_BYTE
        switch (u32(data,24)) {
            case 0x1903: return Format::R;
            case 0x8227: return Format::RG;
            case 0x1907: return Format::RGB;
            case 0x80e0: return Format::BGR;
            case 0x1908: return Format::RGBA;
            case 0x80e1: return Format::BGRA;
        }
    } else if (!u32(data,16) && !u32(data,24)) {
        switch (u32(data,28)) {
            case 0x83f0: case 0x83f1: case 0x8c4c: case 0x8c4d: return Format::BC1;
            case 0x83f2: case 0x8c4e: return Format::BC2;
            case 0x83f3: case 0x8c4f: return Format::BC3;
            case 0x8dbb: return Format::BC4;
            case 0x8dbd: return Format::BC5;
            case 0x8e8f: return Format::BC6U;
            case 0x8e8e: return Format::BC6S;
            case 0x8e8c: case 0x8e8d: return Format::BC7;
        }
    }
    throw std::runtime_error("Unsupported KTX pixel format");
}

void orientation(Level& level, const Bytes& data, std::size_t pos, std::size_t bytes) {
    check(pos<=data.size() && bytes<=data.size()-pos, "Truncated KTX metadata");
    const auto end=pos+bytes;
    while (pos<end) {
        std::size_t count=u32(data,pos);
        pos+=4;
        check(pos<=end && count<=end-pos, "Invalid KTX metadata length");
        constexpr char key[]="KTXorientation";
        if (count>sizeof(key) && !std::memcmp(data.data()+pos,key,sizeof(key))) {
            auto* value=reinterpret_cast<const char*>(data.data()+pos+sizeof(key));
            std::string axes(value,count-sizeof(key));
            level.flipX=axes[0]=='l' || axes.find("S=l")!=std::string::npos;
            level.flipY=(axes.size()>1 && axes[1]=='u') || axes.find("T=u")!=std::string::npos;
        }
        pos+=(count+3)&~std::size_t(3);
    }
}

Level ktx(const Bytes& bytes) {
    check(bytes.size()>=68, "Truncated KTX header");
    if (!std::memcmp(bytes.data(),"\xabKTX 20\xbb\r\n\x1a\n",12)) {
        check(bytes.size()>=104 && u32(bytes,28)==0 && u32(bytes,32)==0 &&
              u32(bytes,36)==1 && u32(bytes,40)<=32, "Expected a 2D KTX2 texture");
        check(u32(bytes,44)==0,"KTX2 supercompression is not supported");
        Level level{u32(bytes,20),u32(bytes,24),vulkan(u32(bytes,12)),u64(bytes,80),u64(bytes,88)};
        check(level.offset >= 80+24*std::max(1u,u32(bytes,40)) && u64(bytes,96)==level.length,
              "Invalid KTX2 level index");
        orientation(level, bytes, u32(bytes,56), u32(bytes,60));
        return level;
    }
    check(!std::memcmp(bytes.data(),"\xabKTX 11\xbb\r\n\x1a\n",12) && u32(bytes,12)==0x04030201 &&
          u32(bytes,44)==0 && u32(bytes,48)==0 && u32(bytes,52)==1, "Expected a little-endian 2D KTX texture");
    std::size_t meta=u32(bytes,60);
    Level level{u32(bytes,36),u32(bytes,40),glFormat(bytes),68+meta,u32(bytes,64+meta)};
    orientation(level, bytes, 64, meta);
    return level;
}

void expandBlock(Format format, const Byte* data, Byte* rgba) {
    alignas(8) Byte channels[32]{};
    switch (format) {
        case Format::BC1: bcdec_bc1(data,rgba,16); break;
        case Format::BC2: bcdec_bc2(data,rgba,16); break;
        case Format::BC3: bcdec_bc3(data,rgba,16); break;
        case Format::BC4: case Format::BC5: {
            bool redOnly=format==Format::BC4;
            if (redOnly) bcdec_bc4(data,channels,4);
            else bcdec_bc5(data,channels,8);
            for (int i=0; i<16; ++i) {
                rgba[4*i] = redOnly ? channels[i] : channels[2*i];
                rgba[4*i+1] = redOnly ? channels[i] : channels[2*i+1];
                rgba[4*i+2] = redOnly ? channels[i] : 0;
                rgba[4*i+3] = 255;
            }
            break;
        }
        case Format::BC6U: case Format::BC6S: {
            float pixels[48];
            bcdec_bc6h_float(data,pixels,12,format==Format::BC6S);
            for (int i=0; i<16; ++i) {
                for (int c=0; c<3; ++c) {
                    float v=pixels[3*i+c];
                    rgba[4*i+c]=std::isfinite(v) ? Byte(std::clamp(v,0.f,1.f)*255.f+0.5f) : 0;
                }
                rgba[4*i+3]=255;
            }
            break;
        }
        case Format::BC7: bcdec_bc7(data,rgba,16); break;
        default: throw std::runtime_error("Invalid compressed format");
    }
}
} // namespace

Image decodeContainer(const Bytes& bytes, unsigned limit) {
    bool isDDS = u32(bytes,0)==code("DDS ");
    auto level = isDDS ? dds(bytes) : ktx(bytes);
    check(level.offset<=bytes.size() && level.length<=bytes.size()-level.offset, "Truncated texture");
    std::size_t w=level.width, h=level.height;
    check(w && h && w<=limit && h<=limit && w<=67108864u/h, "Invalid texture dimensions");
    const auto* data=bytes.data()+level.offset;
    auto fmt=level.format;
    Image image;
    if (fmt>=Format::BC1) {
        unsigned size=fmt==Format::BC1 || fmt==Format::BC4 ? 8 : 16;
        check(((w+3)/4)*((h+3)/4)*size<=level.length, "Truncated compressed image");
        image.allocate(w,h,limit);
        for (std::size_t y=0; y<h; y+=4) for (std::size_t x=0; x<w; x+=4) {
            alignas(8) Byte block[64]{}, source[16]{};
            std::memcpy(source,data,size);
            expandBlock(fmt,source,block);
            data+=size;
            for (unsigned j=0; j<4 && y+j<h; ++j)
                std::memcpy(image.rgba.data()+4*((y+j)*w+x),block+16*j,4*std::min<std::size_t>(4,w-x));
        }
    } else {
        int channels=fmt==Format::R ? 1 : fmt==Format::RG ? 2 : fmt==Format::RGB || fmt==Format::BGR ? 3 : 4;
        bool blueFirst=fmt==Format::BGR || fmt==Format::BGRA || fmt==Format::BGRX;
        auto row=w*channels;
        auto pitch=level.pitch ? level.pitch : row;
        if (!isDDS && bytes[5]=='1') pitch=(row+3)&~std::size_t(3);
        check(pitch>=row && row<=level.length && (h-1)<=(level.length-row)/pitch,"Truncated image rows");
        image.allocate(w,h,limit);
        for (std::size_t y=0; y<h; ++y) for (std::size_t x=0; x<w; ++x) {
            auto* p=data+y*pitch+x*channels;
            auto* out=image.rgba.data()+4*(y*w+x);
            out[0]=p[blueFirst?2:0];
            out[1]=channels>1?p[1]:p[0];
            out[2]=channels==1?p[0]:channels==2?0:p[blueFirst?0:2];
            out[3]=fmt==Format::RGBA || fmt==Format::BGRA ? p[3] : 255;
        }
    }
    if (level.flipX || level.flipY) {
        for (std::size_t i=0; i<w*h; ++i) {
            auto j=(level.flipY ? h-1-i/w : i/w)*w+(level.flipX ? w-1-i%w : i%w);
            if (i<j) for (int c=0;c<4;++c) std::swap(image.rgba[i*4+c],image.rgba[j*4+c]);
        }
    }
    return image;
}
} // namespace blue
