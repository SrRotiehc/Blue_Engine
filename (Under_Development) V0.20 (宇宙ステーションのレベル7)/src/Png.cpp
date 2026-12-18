#include "Assets.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <zlib.h>

namespace blue {
namespace {
using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;

unsigned be16(const Byte* p) { return unsigned(p[0]) * 256 + p[1]; }
unsigned be32(const Byte* p) { return be16(p) * 65536u + be16(p + 2); }

void require(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(std::string("Invalid PNG: ") + reason);
}

// Inflate a single zlib stream across all IDAT chunks. Keep two scanlines,
// even for interlaced textures. The full unfiltered image is never duplicated.
class Rows {
    z_stream z{};
    bool ended = false;
public:
    explicit Rows(Bytes& compressed) {
        z.next_in = compressed.data();
        z.avail_in = static_cast<uInt>(compressed.size());
        require(inflateInit(&z) == Z_OK, "cannot start decompression");
    }
    Rows(const Rows&) = delete;
    ~Rows() { inflateEnd(&z); }

    void read(Bytes& row) {
        z.next_out = row.data();
        z.avail_out = static_cast<uInt>(row.size());
        while (z.avail_out) {
            require(!ended, "missing row data");
            int result = inflate(&z, Z_NO_FLUSH);
            ended = result == Z_STREAM_END;
            require(ended || result == Z_OK, "corrupt compressed data");
        }
    }
    void finish() {
        if (!ended) {
            Byte extra{};
            z.next_out = &extra;
            z.avail_out = 1;
            require(inflate(&z, Z_FINISH) == Z_STREAM_END && z.avail_out == 1, "wrong stream size");
        }
        require(z.avail_in == 0, "trailing compressed data");
    }
};

int paeth(int left, int up, int diagonal) {
    int a = std::abs(up - diagonal), b = std::abs(left - diagonal);
    int c = std::abs(left + up - 2 * diagonal);
    return a <= b && a <= c ? left : b <= c ? up : diagonal;
}

void unfilter(Bytes& row, const Bytes& prev, unsigned stride) {
    unsigned filter = row[0];
    require(filter <= 4, "unknown filter");
    if (!filter) return;
    for (std::size_t i = 1; i < row.size(); ++i) {
        int left = i > stride ? row[i - stride] : 0;
        int up = prev[i];
        int diagonal = i > stride ? prev[i - stride] : 0;
        int predictor = filter == 1 ? left : filter == 2 ? up :
                        filter == 3 ? (left + up) / 2 : paeth(left, up, diagonal);
        row[i] = static_cast<Byte>(row[i] + predictor);
    }
}

struct Format {
    unsigned type, depth, channels;
    Bytes palette, alpha;

    unsigned sample(const Byte* data, unsigned i) const {
        if (depth == 8) return data[i];
        if (depth == 16) return be16(data + 2 * i);
        unsigned shift = 8 - depth - ((i * depth) & 7);
        return (data[i * depth / 8] >> shift) & ((1u << depth) - 1);
    }
    Byte scale(unsigned v) const {
        if (depth == 16) return static_cast<Byte>(v >> 8);
        return static_cast<Byte>(v * 255 / ((1u << depth) - 1));
    }
    void unpack(const Byte* row, unsigned x, Byte* out) const {
        if (type == 6 && depth == 8) {
            std::memcpy(out, row + x * 4, 4);
            return;
        }
        unsigned i = x * channels;
        unsigned a = sample(row, i);
        out[3] = 255;
        if (type == 3) {
            require(3 * a + 2 < palette.size(), "bad palette index");
            std::memcpy(out, palette.data() + 3 * a, 3);
            if (a < alpha.size()) out[3] = alpha[a];
        } else if (type == 0 || type == 4) {
            out[0] = out[1] = out[2] = scale(a);
            if (type == 4) out[3] = scale(sample(row, i + 1));
            else if (!alpha.empty() && a == be16(alpha.data())) out[3] = 0;
        } else {
            unsigned b = sample(row, i + 1), c = sample(row, i + 2);
            out[0] = scale(a); out[1] = scale(b); out[2] = scale(c);
            if (type == 6) out[3] = scale(sample(row, i + 3));
            else if (!alpha.empty() && a == be16(alpha.data()) && b == be16(alpha.data() + 2)
                     && c == be16(alpha.data() + 4)) out[3] = 0;
        }
    }
};
} // namespace

Image decodePng(const Bytes& bytes, unsigned limit) {
    require(bytes.size() >= 33 && !std::memcmp(bytes.data(), "\211PNG\r\n\032\n", 8), "signature");
    Format fmt{};
    unsigned width = 0, height = 0;
    bool interlaced = false, done = false, dataSeen = false, dataEnded = false;
    Bytes compressed;
    for (std::size_t pos = 8; pos + 12 <= bytes.size();) {
        const Byte* tag = bytes.data() + pos + 4;
        const Byte* data = tag + 4;
        unsigned len = be32(tag - 4);
        require(len <= bytes.size() - pos - 12, "truncated chunk");
        require(crc32(0, tag, len + 4) == be32(data + len), "chunk checksum");
        auto is = [&](const char* name) { return !std::memcmp(tag, name, 4); };
        if (dataSeen && !is("IDAT")) dataEnded = true;
        if (pos == 8) {
            require(is("IHDR") && len == 13, "missing header");
            width = be32(data); height = be32(data + 4);
            fmt.depth = data[8]; fmt.type = data[9];
            require(data[10] == 0 && data[11] == 0 && data[12] <= 1, "encoding");
            interlaced = data[12] != 0;
            switch (fmt.type) {
                case 0: case 3: fmt.channels = 1; break;
                case 2: fmt.channels = 3; break;
                case 4: fmt.channels = 2; break;
                case 6: fmt.channels = 4; break;
                default: require(false, "color type");
            }
            require(fmt.depth == 8 || (fmt.depth == 16 && fmt.type != 3) ||
                    (fmt.channels == 1 && (fmt.depth == 1 || fmt.depth == 2 || fmt.depth == 4)), "bit depth");
        } else if (is("PLTE")) {
            require(!dataSeen && fmt.palette.empty() && len && len <= 768 && len % 3 == 0, "palette");
            fmt.palette.assign(data, data + len);
        } else if (is("tRNS")) {
            require(!dataSeen && fmt.alpha.empty() && ((fmt.type == 0 && len == 2) ||
                    (fmt.type == 2 && len == 6) || (fmt.type == 3 && len && len <= fmt.palette.size()/3)), "transparency");
            fmt.alpha.assign(data, data + len);
        } else if (is("IDAT")) {
            require(!dataEnded && (fmt.type != 3 || !fmt.palette.empty()), "image data order");
            dataSeen = true;
            compressed.insert(compressed.end(), data, data + len);
        } else if (is("IEND")) {
            require(len == 0, "end chunk");
            done = true;
            break;
        } else {
            require((tag[0] & 32) != 0, "unknown critical chunk");
        }
        pos += 12 + len;
    }
    require(done && !compressed.empty(), "missing image data or end chunk");
    Image image;
    image.allocate(width, height, limit);
    Rows stream(compressed);
    const unsigned bits = fmt.channels * fmt.depth;
    auto pass = [&](unsigned startX, unsigned startY, unsigned dx, unsigned dy) {
        if (width <= startX || height <= startY) return;
        unsigned count = (width - startX + dx - 1) / dx;
        Bytes row(1 + (count * bits + 7) / 8), prev(row.size());
        for (unsigned y = startY; y < height; y += dy) {
            stream.read(row);
            unfilter(row, prev, (bits + 7) / 8);
            auto dest = image.rgba.data() + 4 * (std::size_t(y) * width + startX);
            if (fmt.type == 6 && fmt.depth == 8 && dx == 1)
                std::memcpy(dest, row.data() + 1, count * 4);
            else
                for (unsigned x = 0; x < count; ++x)
                    fmt.unpack(row.data() + 1, x, dest + x * dx * 4);
            row.swap(prev);
        }
    };
    if (interlaced) { // Adam7, with a fresh previous row in each pass
        pass(0, 0, 8, 8); pass(4, 0, 8, 8); pass(0, 4, 4, 8);
        pass(2, 0, 4, 4); pass(0, 2, 2, 4); pass(1, 0, 2, 2); pass(0, 1, 1, 2);
    } else pass(0, 0, 1, 1);
    stream.finish();
    return image;
}
} // namespace blue
