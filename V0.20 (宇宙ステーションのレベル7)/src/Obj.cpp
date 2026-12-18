#include "Assets.h"

#include <array>
#include <charconv>
#include <cmath>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <unordered_map>

namespace blue {
namespace {
using View = std::string_view;

// OBJ uses a dot for decimals regardless of the game's locale.
View word(View& line) {
    auto start = line.find_first_not_of(" \t\r");
    if (start == View::npos) return {};
    line.remove_prefix(start);
    auto token = line.substr(0, line.find_first_of(" \t\r"));
    line.remove_prefix(token.size());
    return token;
}

template<class T> T number(View token) {
    if (!token.empty() && token.front() == '+') {
        token.remove_prefix(1);
        if (!token.empty() && token.front() == '-') throw std::runtime_error("invalid sign");
    }
    if (token.empty()) throw std::runtime_error("missing number");
    T value{};
    auto end = token.data() + token.size();
    auto result = std::from_chars(token.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(value))
        throw std::runtime_error("invalid number");
    return value;
}

std::uint32_t indexOf(View text, std::size_t count) {
    auto i = number<std::int64_t>(text);
    if (i == 0 || i > static_cast<std::int64_t>(count) || i < -static_cast<std::int64_t>(count))
        throw std::runtime_error("OBJ index out of range");
    return static_cast<std::uint32_t>(i > 0 ? i - 1 : static_cast<std::int64_t>(count) + i);
}
} // namespace

MeshData loadObj(const std::string& path) {
    std::ifstream file(path);
    if (!file) throw std::runtime_error("Cannot open model: " + path);
    MeshData mesh;
    std::vector<std::array<float, 3>> positions;
    std::vector<std::array<float, 2>> uvs;
    std::unordered_map<std::uint64_t, std::uint32_t> unique;
    constexpr auto noUV = std::numeric_limits<std::uint32_t>::max();
    // Position and texture indices can be independent, including across UV seams.
    auto vertex = [&](View item) {
        auto slash = item.find('/');
        auto p = indexOf(item.substr(0, slash), positions.size());
        auto t = noUV;
        if (slash != View::npos) {
            item.remove_prefix(slash + 1);
            auto tex = item.substr(0, item.find('/')); // ignore normal indices
            if (!tex.empty()) t = indexOf(tex, uvs.size());
        }
        std::uint64_t key = (std::uint64_t(p) << 32) | t;
        auto [it, added] = unique.try_emplace(key, static_cast<std::uint32_t>(unique.size()));
        if (added) {
            auto [x, y, z] = positions[p];
            auto [u, v] = t == noUV ? std::array<float, 2>{} : uvs[t];
            mesh.vertices.insert(mesh.vertices.end(), {x, y, z, u, v});
            mesh.hasUV |= t != noUV;
            mesh.tiles |= u < -0.0001f || u > 1.0001f || v < -0.0001f || v > 1.0001f;
        }
        return it->second;
    };

    std::string line;
    std::size_t n = 0;
    try {
        while (std::getline(file, line)) {
            ++n;
            View rest = View(line).substr(0, line.find('#'));
            auto tag = word(rest);
            if (tag == "v") {
                if (positions.size() >= noUV) throw std::runtime_error("too many vertices");
                positions.push_back({number<float>(word(rest)), number<float>(word(rest)),
                                     number<float>(word(rest))});
            } else if (tag == "vt") {
                if (uvs.size() >= noUV) throw std::runtime_error("too many texture coordinates");
                uvs.push_back({number<float>(word(rest)), number<float>(word(rest))});
            } else if (tag == "f") {
                // Emit a triangle fan as we parse each corner. No temporary face array.
                auto first = vertex(word(rest));
                auto prev = vertex(word(rest));
                auto token = word(rest);
                if (token.empty()) throw std::runtime_error("face has fewer than 3 vertices");
                do {
                    if (mesh.indices.size() > std::numeric_limits<int>::max() - 3u)
                        throw std::runtime_error("too many indices for OpenGL");
                    auto current = vertex(token);
                    mesh.indices.insert(mesh.indices.end(), {first, prev, current});
                    prev = current;
                    token = word(rest);
                } while (!token.empty());
            }
        }
        if (file.bad()) throw std::runtime_error("read error");
        if (mesh.indices.empty()) throw std::runtime_error("model has no triangles");
    } catch (const std::runtime_error& e) {
        throw std::runtime_error(path + ", line " + std::to_string(n) + ": " + e.what());
    }
    return mesh;
}
} // namespace blue
