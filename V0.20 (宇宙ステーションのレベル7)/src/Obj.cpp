#include "Assets.h"
#include "AssetPath.h"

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
std::string text(View value) {
    auto first = value.find_first_not_of(" \t\r");
    if (first == View::npos) return {};
    value = value.substr(first, value.find_last_not_of(" \t\r") - first + 1);
    if (value.size() > 1 && value.front() == '"' && value.back() == '"')
        value = value.substr(1, value.size()-2);
    return std::string(value);
}

struct Materials {
    fs::path root;
    std::unordered_map<std::string, std::size_t> names;
    std::vector<Surface> surfaces{Surface{}};

    std::size_t id(const std::string& name) {
        if (name.empty()) return 0;
        auto [it, added] = names.try_emplace(name, surfaces.size());
        if (added) surfaces.emplace_back();
        return it->second;
    }

    void read(const std::string& name) {
        auto file = localAsset(root, root, name);
        if (file.empty()) return; // missing optional MTL leaves the geometry usable
        std::ifstream in(file);
        std::string line;
        std::size_t current = 0;
        while (std::getline(in, line)) {
            View rest = View(line).substr(0, line.find('#'));
            auto tag = word(rest);
            if (tag == "newmtl") { current = id(text(rest)); continue; }
            if (!current) continue;
            auto& surface = surfaces[current];
            try {
                if (tag == "Kd") {
                    std::array<float,3> rgb{};
                    for (float& c : rgb) c = std::clamp(number<float>(word(rest)), 0.f, 1.f);
                    std::copy(rgb.begin(), rgb.end(), surface.color.begin());
                } else if (tag == "d" || tag == "Tr") {
                    float alpha = std::clamp(number<float>(word(rest)), 0.f, 1.f);
                    surface.color[3] = tag == "d" ? alpha : 1.f-alpha;
                } else if (tag == "map_Kd" || tag == "norm" || tag == "map_Kn") {
                    // Skip standard map options while retaining spaces in filenames.
                    while (true) {
                        auto prev = rest;
                        auto opt = word(rest);
                        if (opt.empty() || opt.front() != '-') { rest = prev; break; }
                        if (opt == "-o" || opt == "-s" || opt == "-t") {
                            for (int i=0; i<3; ++i) {
                                auto before = rest;
                                try { number<float>(word(rest)); }
                                catch (const std::runtime_error&) { rest = before; break; }
                            }
                        } else {
                            word(rest);
                            if (opt == "-mm") word(rest);
                        }
                    }
                    auto path = localAsset(root, fs::path(file).parent_path(), text(rest));
                    if (path.empty()) path = localAsset(root, root, text(rest));
                    if (!path.empty()) {
                        auto& slot = tag == "map_Kd" ? surface.texture : surface.normalMap;
                        slot = std::make_shared<TextureRef>();
                        slot->key = path;
                    }
                }
            } catch (const std::runtime_error&) {
                // Ignore a malformed optional material property, not the geometry.
            }
        }
    }
};

} // namespace

MeshData loadObj(const std::string& path, bool materials) {
    std::ifstream file(path);
    if (!file) throw std::runtime_error("Cannot open model: " + path);
    MeshData mesh;
    Materials library;
    if (materials) library.root = fs::canonical(path).parent_path();
    std::size_t active = 0;
    bool faceUV = false;
    std::vector<std::array<float, 3>> positions;
    std::vector<std::array<float, 2>> uvs;
    std::vector<std::array<float,3>> normals;
    using Key = std::array<std::uint32_t,3>;
    struct Hash {
        std::size_t operator()(const Key& k) const {
            return (std::size_t(k[0])*73856093u) ^ (k[1]*19349663u) ^ (k[2]*83492791u);
        }
    };
    std::unordered_map<Key,std::uint32_t,Hash> unique;
    constexpr auto noUV = std::numeric_limits<std::uint32_t>::max();
    // Position and texture indices can be independent, including across UV seams.
    auto vertex = [&](View item) {
        auto slash = item.find('/');
        auto p = indexOf(item.substr(0, slash), positions.size());
        auto t = noUV, normal = noUV;
        if (slash != View::npos) {
            item.remove_prefix(slash + 1);
            auto split = item.find('/');
            auto tex = item.substr(0,split);
            if (split!=View::npos && split+1<item.size() && !normals.empty())
                normal=indexOf(item.substr(split+1),normals.size());
            if (!tex.empty()) t = indexOf(tex, uvs.size());
        }
        faceUV |= t != noUV;
        Key key{p,t,normal};
        auto [it, added] = unique.try_emplace(key, static_cast<std::uint32_t>(unique.size()));
        if (added) {
            auto [x, y, z] = positions[p];
            auto [u, v] = t == noUV ? std::array<float, 2>{} : uvs[t];
            mesh.vertices.insert(mesh.vertices.end(), {x, y, z, u, v});
            mesh.normals.push_back(normal == noUV ? std::array<float,3>{} : normals[normal]);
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
            } else if (tag == "vn") {
                if (normals.size() >= noUV) throw std::runtime_error("too many normals");
                normals.push_back({number<float>(word(rest)),number<float>(word(rest)),number<float>(word(rest))});
            } else if (tag == "vt") {
                if (uvs.size() >= noUV) throw std::runtime_error("too many texture coordinates");
                uvs.push_back({number<float>(word(rest)), number<float>(word(rest))});
            } else if (materials && tag == "mtllib") {
                if (!localAsset(library.root, library.root, text(rest)).empty())
                    library.read(text(rest));
                else while (true) {
                    auto name = word(rest);
                    if (name.empty()) break;
                    library.read(text(name));
                }
            } else if (materials && tag == "usemtl") {
                active = library.id(text(rest));
            } else if (tag == "f") {
                faceUV = false;
                auto firstIndex = static_cast<std::uint32_t>(mesh.indices.size());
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
                if (mesh.ranges.empty() || mesh.ranges.back().surface != active ||
                    mesh.ranges.back().hasUV != faceUV)
                    mesh.ranges.push_back({firstIndex, 0, active, faceUV});
                mesh.ranges.back().count += static_cast<std::uint32_t>(mesh.indices.size()) - firstIndex;
            }
        }
        if (file.bad()) throw std::runtime_error("read error");
        if (mesh.indices.empty()) throw std::runtime_error("model has no triangles");
    } catch (const std::runtime_error& e) {
        throw std::runtime_error(path + ", line " + std::to_string(n) + ": " + e.what());
    }
    mesh.surfaces = std::move(library.surfaces);
    return mesh;
}
} // namespace blue
