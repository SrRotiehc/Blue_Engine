// Tests for the native loaders. No Python, SDL or display required.
#include "../src/Assets.h"
#include <zlib.h>
#include <cassert>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
using Bytes = std::vector<std::uint8_t>;

static void writeFile(const std::string& file, const std::string& bytes) {
    std::ofstream out(file, std::ios::binary);
    out.write(bytes.data(), bytes.size());
    assert(out);
}

template<typename F> void rejects(F fn) {
    try { fn(); } catch (const std::runtime_error&) { return; }
    throw std::logic_error("Invalid input accepted");
}

static void append32(Bytes& out, unsigned value) {
    for (int shift = 24; shift >= 0; shift -= 8) out.push_back(value >> shift);
}
static void chunk(Bytes& out, const char* name, const Bytes& data) {
    append32(out, data.size());
    auto start = out.size();
    out.insert(out.end(), name, name + 4);
    out.insert(out.end(), data.begin(), data.end());
    append32(out, crc32(0, out.data() + start, 4 + data.size()));
}
static Bytes png(unsigned w, unsigned h, int depth, int type, const Bytes& rows, bool interlace=false) {
    Bytes out{137,80,78,71,13,10,26,10}, header;
    append32(header,w);
    append32(header,h);
    header.push_back(depth); header.push_back(type);
    header.insert(header.end(),{0,0,static_cast<std::uint8_t>(interlace)});
    chunk(out, "IHDR", header);
    if (type == 3) {
        chunk(out, "PLTE", {1,2,3, 9,8,7});
        chunk(out, "tRNS", {255,0});
    }
    uLongf size = compressBound(rows.size());
    Bytes compressed(size);
    int result = compress(compressed.data(), &size, rows.data(), rows.size());
    if (result != Z_OK) throw std::runtime_error("Fixture compression failed");
    compressed.resize(size);
    chunk(out, "IDAT", Bytes(compressed.begin(), compressed.begin()+2));
    chunk(out, "IDAT", Bytes(compressed.begin()+2, compressed.end()));
    chunk(out, "IEND", {});
    return out;
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string path = std::string(argv[1]) + "/fixture.obj";
    const std::string base = "v +0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nvt 0 0\nvt 2 1\n";
    writeFile(path, base + "f -4/1 -3/1 -2/-1 -1//1 # quad\nf 1/2/1 2/1 3/2\n");
    auto mesh = blue::loadObj(path);
    assert(mesh.hasUV && mesh.tiles && mesh.vertices.size() == 25);
    assert(mesh.indices == std::vector<std::uint32_t>({0,1,2, 0,2,3, 4,1,2}));
    writeFile(path, base + "f 1 2 3\n");
    mesh = blue::loadObj(path);
    assert(!mesh.hasUV && !mesh.tiles && mesh.vertices.size() == 15);
    for (const auto* face : {"f 1 2", "f 1 2 0", "f 1 2 5", "f 1 2 -5", "f 1 2 3/9", "v nan 1 2", "f 1 x 3"}) {
        writeFile(path, base + face);
        rejects([&] { blue::loadObj(path); });
    }
    writeFile(path, base + "vn 0 0 1\nvn 1 0 0\nf 1//1 2//1 3//1\nf 1//-1 2//2 3//2\n");
    mesh = blue::loadObj(path);
    assert(mesh.normals.size()==6 && mesh.normals[0][2]==1 && mesh.normals[3][0]==1);
    writeFile(path, base + "vn 0 0 1\nf 1//1 2//1 3//2\n");
    rejects([&] { blue::loadObj(path); });
    blue::Image edges;
    edges.allocate(6, 1, 32);
    edges.rgba = {210,30,0,255, 0,0,0,0, 0,0,120,85, 0,0,0,0, 0,0,0,0, 1,2,3,0};
    edges.extendEdges();
    assert(edges.rgba == Bytes({210,30,0,255, 158,22,30,0, 0,0,120,85, 0,0,120,0, 0,0,120,0, 1,2,3,0}));
    // Cross both row and 32-pixel mask boundaries. Only the first two
    // rings may inherit RGB. The source alpha must stay intact.
    for (int x : {0,1,30,31,32,33,63,64}) {
        blue::Image ring;
        ring.allocate(65,7,128);
        ring.rgba[(3*65+x)*4]=79;
        ring.rgba[(3*65+x)*4+3]=102;
        ring.extendEdges();
        for (int y=0;y<7;++y) for (int u=0;u<65;++u) {
            int d=std::max(std::abs(y-3),std::abs(u-x));
            assert(ring.rgba[(y*65+u)*4]==(d<=2 ? 79 : 0));
            assert(ring.rgba[(y*65+u)*4+3]==(d==0 ? 102 : 0));
        }
    }
    auto palette = png(2,1,1,3,{0,64});
    writeFile(path, std::string(palette.begin(), palette.end()));
    auto texture = blue::loadImage(path, 8);
    assert(texture.rgba == Bytes({1,2,3,255,1,2,3,0}));
    auto image = blue::decodePng(palette, 8);
    assert(image.rgba == Bytes({1,2,3,255,9,8,7,0}));
    assert(blue::decodePng(png(1,1,16,4,{0,0x12,0x34,0xfe,0xdc}), 8).rgba == Bytes({18,18,18,254}));
    assert(blue::decodePng(png(1,1,8,2,{0,7,6,5}), 8).rgba == Bytes({7,6,5,255}));
    auto adam = blue::decodePng(png(2,2,8,0,{0,10,0,20,0,30,40}, true), 8);
    assert(adam.rgba == Bytes({10,10,10,255,20,20,20,255,30,30,30,255,40,40,40,255}));
    auto filters = blue::decodePng(png(2,5,8,0,{0,10,20, 1,10,10, 2,0,0, 3,5,5, 4,0,0}), 8);
    for (int i=0; i<5; ++i) assert(filters.rgba[8*i]==10 && filters.rgba[8*i+4]==20);
    rejects([&] { blue::decodePng(palette,1); });
    rejects([&] { blue::decodePng(png(1,1,8,0,{5,42}),8); });
    rejects([&] { blue::decodePng(png(2,1,8,0,{0,1}),8); });
    rejects([&] { blue::decodePng(png(1,1,8,0,{0,1,2}),8); });
    for (std::size_t n=0; n<palette.size(); ++n)
        rejects([&] { blue::decodePng(Bytes(palette.begin(),palette.begin()+n),8); });
    palette[16] ^= 1;
    rejects([&] { blue::decodePng(palette,8); });
    // Partial BC blocks must not write past the right or bottom edge.
    auto put = [](Bytes& bytes, std::size_t offset, unsigned v) {
        for (int i=0; i<4; ++i) bytes.at(offset+i) = (v >> (8*i)) & 255;
    };
    for (auto id : {71,74,77,80,83,95,96,98}) {
        const unsigned length = (id==71 || id==80) ? 8 : 16;
        Bytes dds(148 + 2*length);
        put(dds,0,0x20534444); put(dds,4,124); put(dds,12,3); put(dds,16,5);
        put(dds,76,32); put(dds,80,4); put(dds,84,0x30315844); put(dds,128,id);
        put(dds,132,3); put(dds,140,1);
        for (std::size_t n=148;n<dds.size();++n) dds[n]=std::uint8_t(13*n);
        auto pixels=blue::decodeImage(dds,16);
        assert(pixels.width==5 && pixels.height==3 && pixels.rgba.size()==5*3*4);
        dds.pop_back();
        rejects([&] { blue::decodeImage(dds,16); });
    }
    Bytes ktx{171,75,84,88,32,50,48,187,13,10,26,10};
    ktx.resize(108);
    put(ktx,12,37); put(ktx,16,1); put(ktx,20,1); put(ktx,24,1);
    put(ktx,36,1); put(ktx,40,1); put(ktx,80,104); put(ktx,88,4); put(ktx,96,4);
    assert(blue::decodeImage(ktx,16).rgba.size()==4);
    for (auto offset : {20,24,28,32,36,40,44,56,60,80,84,88,92,96,100}) {
        auto invalid=ktx;
        put(invalid,offset,0xffffffffu);
        rejects([&] { blue::decodeImage(invalid,16); });
    }
    std::cout << "NATIVE_ASSETS_OK\n";
}
