#include "Assets.h"
#include <turbojpeg.h>
#include <memory>
#include <stdexcept>

namespace blue {
// The codec writes straight into the same texture storage as PNG, BMP and TGA.
Image decodeJpeg(const std::vector<std::uint8_t>& bytes, unsigned limit) {
    std::unique_ptr<void, decltype(&tjDestroy)> decoder(tjInitDecompress(), &tjDestroy);
    if (!decoder) throw std::runtime_error("Cannot initialize JPEG decoder");
    int w = 0, h = 0, subsampling = 0, colorSpace = 0;
    if (tjDecompressHeader3(decoder.get(), bytes.data(), bytes.size(), &w, &h, &subsampling, &colorSpace) != 0)
        throw std::runtime_error(tjGetErrorStr2(decoder.get()));
    Image image;
    image.allocate(w, h, limit);
    if (tjDecompress2(decoder.get(), bytes.data(), bytes.size(), image.rgba.data(),
                      w, 0, h, TJPF_RGBA, TJFLAG_STOPONWARNING) != 0)
        throw std::runtime_error(tjGetErrorStr2(decoder.get()));
    return image;
}
} // namespace blue
