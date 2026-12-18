#include "Assets.h"
#include "AssetPath.h"
#include <assimp/DefaultIOSystem.h>
#include <assimp/Importer.hpp>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <cmath>
#include <cctype>
#include <limits>
#include <stdexcept>
#include <unordered_map>

namespace blue {
namespace {

// Pass absolute paths to Assimp. Sidecar buffers are local, read-only files.
class AssetFiles final : public Assimp::IOSystem {
    fs::path root;
    Assimp::DefaultIOSystem disk;
public:
    explicit AssetFiles(fs::path folder) : root(std::move(folder)) {}
    bool Exists(const char* path) const override {
        return path && !localAsset(root, root, path).empty();
    }
    char getOsSeparator() const override { return '/'; }
    Assimp::IOStream* Open(const char* path, const char* mode) override {
        if (!path || !mode || (*mode != 'r') || std::string(mode).find('+') != std::string::npos) return nullptr;
        auto file = localAsset(root, root, path);
        return file.empty() ? nullptr : disk.Open(file.c_str(), mode);
    }
    void Close(Assimp::IOStream* file) override { disk.Close(file); }
};

std::string decodePath(std::string value) {
    std::string out;
    for (std::size_t i=0; i<value.size(); ++i) {
        if (value[i]=='%' && i+2<value.size() &&
            std::isxdigit(static_cast<unsigned char>(value[i+1])) &&
            std::isxdigit(static_cast<unsigned char>(value[i+2]))) {
            out.push_back(static_cast<char>(std::stoi(value.substr(i+1, 2), nullptr, 16)));
            i+=2;
        } else out.push_back(value[i]);
    }
    return out;
}

struct SceneReader {
    const aiScene& scene;
    fs::path root;
    bool useMaterials;
    bool gltf;
    MeshData mesh;
    std::vector<unsigned> channels;
    std::vector<bool> seen;
    std::unordered_map<const aiTexture*, std::shared_ptr<TextureRef>> images;

    SceneReader(const aiScene& scene, fs::path folder, bool materials, bool gltf)
        : scene(scene), root(std::move(folder)), useMaterials(materials), gltf(gltf),
          channels(scene.mNumMaterials), seen(scene.mNumMaterials) {
        mesh.surfaces.resize(scene.mNumMaterials);
    }

    std::shared_ptr<TextureRef> texture(const aiString& name) {
        std::string file = name.C_Str();
        if (file.empty()) return {};
        auto ref = std::make_shared<TextureRef>();
        if (const aiTexture* embedded = scene.GetEmbeddedTexture(file.c_str())) {
            if (auto it=images.find(embedded); it!=images.end()) return it->second;
            if (!embedded->pcData || !embedded->mWidth) return {};
            ref->key = "*embedded:" + std::to_string(images.size());
            if (!embedded->mHeight) {
                // For encoded images mWidth is the byte length of the blob.
                if (embedded->mWidth > 256u*1024*1024) throw std::runtime_error("Embedded texture too large");
                auto* first = reinterpret_cast<const std::uint8_t*>(embedded->pcData);
                ref->encoded.assign(first, first+embedded->mWidth);
            } else {
                ref->raw.allocate(embedded->mWidth, embedded->mHeight, 65536);
                for (std::size_t i=0; i<ref->raw.rgba.size()/4; ++i) {
                    auto& src = embedded->pcData[i];
                    auto* dst = ref->raw.rgba.data()+4*i;
                    dst[0]=src.r; dst[1]=src.g; dst[2]=src.b; dst[3]=src.a;
                }
                ref->raw.extendEdges();
            }
            images.emplace(embedded, ref);
        } else {
            if (file[0]=='*') return {};
            auto decoded = decodePath(file);
            ref->key = localAsset(root, root, file);
            if (ref->key.empty()) ref->key = localAsset(root, root, decoded);
            if (ref->key.empty()) {
                // Some exporters save the original workstation's absolute filename.
                std::replace(decoded.begin(), decoded.end(), '\\', '/');
                ref->key = localAsset(root, root, fs::path(decoded).filename().string());
            }
            if (ref->key.empty()) return {};
        }
        return ref;
    }

    unsigned material(unsigned i) {
        if (i >= scene.mNumMaterials) throw std::runtime_error("Invalid material index");
        if (seen[i]) return channels[i];
        seen[i] = true;
        auto& surface = mesh.surfaces[i];
        const auto& source = *scene.mMaterials[i];
        aiString name;
        bool mapped = source.GetTexture(aiTextureType_BASE_COLOR,0,&name,nullptr,&channels[i]) == AI_SUCCESS ||
                      source.GetTexture(aiTextureType_DIFFUSE,0,&name,nullptr,&channels[i]) == AI_SUCCESS;
        if (useMaterials) {
            if (mapped) surface.texture = texture(name);
            unsigned normalUV=0;
            if (source.GetTexture(aiTextureType_NORMALS,0,&name,nullptr,&normalUV)==AI_SUCCESS &&
                (!mapped || channels[i]==normalUV)) {
                surface.normalMap=texture(name);
                channels[i]=normalUV;
            }
            aiColor4D c(1.f,1.f,1.f,1.f);
            if (source.Get(AI_MATKEY_BASE_COLOR, c) != AI_SUCCESS)
                source.Get(AI_MATKEY_COLOR_DIFFUSE, c);
            if (!gltf) source.Get(AI_MATKEY_OPACITY, c.a);
            for (int k=0; k<4; ++k)
                surface.color[k] = std::isfinite(c[k]) ? std::clamp(float(c[k]),0.f,1.f) : 1.f;
        }
        return channels[i];
    }

    void append(const aiMesh& part, const aiMatrix4x4& world) {
        if (!(part.mPrimitiveTypes & aiPrimitiveType_TRIANGLE) || !part.HasPositions() || !part.HasFaces()) return;
        unsigned uv = material(part.mMaterialIndex);
        if (uv >= AI_MAX_NUMBER_OF_TEXTURECOORDS || !part.HasTextureCoords(uv)) uv = 0;
        bool mapped = part.HasTextureCoords(uv);
        mesh.hasUV |= mapped;
        auto base = mesh.vertices.size()/MeshData::stride;
        if (base + part.mNumVertices > 16u*1024*1024 ||
            mesh.indices.size() + std::size_t(part.mNumFaces)*3 > 64u*1024*1024)
            throw std::runtime_error("Model exceeds the static geometry budget");
        aiMatrix3x3 normalMatrix(world);
        bool useNormals = part.HasNormals() && std::abs(normalMatrix.Determinant())>1e-12f;
        if (useNormals) normalMatrix.Inverse().Transpose();
        for (unsigned i=0; i<part.mNumVertices; ++i) {
            std::array<float,3> normal{};
            if (useNormals) {
                auto n = normalMatrix * part.mNormals[i];
                auto length = n.Length();
                if (std::isfinite(length) && length>1e-10f)
                    normal = {n.x/length,n.y/length,n.z/length};
            }
            mesh.normals.push_back(normal);
            auto pos = world * part.mVertices[i];
            // Assimp normalizes UV origins to bottom left, including glTF.
            float u = mapped ? part.mTextureCoords[uv][i].x : 0.f;
            float v = mapped ? part.mTextureCoords[uv][i].y : 0.f;
            if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z) ||
                !std::isfinite(u) || !std::isfinite(v))
                throw std::runtime_error("Invalid vertex or texture coordinate");
            mesh.vertices.insert(mesh.vertices.end(), {float(pos.x),float(pos.y),float(pos.z),u,v});
            mesh.tiles |= u < -0.0001f || u > 1.0001f || v < -0.0001f || v > 1.0001f;
        }
        auto first = static_cast<std::uint32_t>(mesh.indices.size());
        for (unsigned i=0; i<part.mNumFaces; ++i) {
            const auto& face=part.mFaces[i];
            if (face.mNumIndices != 3) continue;
            for (int j=0; j<3; ++j) {
                auto index=face.mIndices[j];
                if (index>=part.mNumVertices) throw std::runtime_error("Invalid triangle index");
                mesh.indices.push_back(static_cast<std::uint32_t>(base+index));
            }
        }
        auto count = static_cast<std::uint32_t>(mesh.indices.size())-first;
        if (count) mesh.ranges.push_back({first, count, part.mMaterialIndex, mapped});
    }

    void visit(const aiNode& node, const aiMatrix4x4& parent, unsigned depth=0) {
        if (depth>512) throw std::runtime_error("Scene hierarchy is too deep");
        const auto world = parent * node.mTransformation;
        for (unsigned i=0; i<node.mNumMeshes; ++i) {
            auto index=node.mMeshes[i];
            if (index>=scene.mNumMeshes) throw std::runtime_error("Invalid scene mesh");
            append(*scene.mMeshes[index], world);
        }
        for (unsigned i=0; i<node.mNumChildren; ++i) visit(*node.mChildren[i], world, depth+1);
    }
};
} // namespace

MeshData loadMesh(const std::string& path, bool materials) {
    auto ext = fs::path(path).extension().string();
    for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (ext == ".obj" || ext.empty()) return loadObj(path, materials);
    bool gltf = ext == ".gltf" || ext == ".glb";
    if (!gltf && ext != ".fbx" && ext != ".dae" && ext != ".3ds" && ext != ".stl" && ext != ".ply")
        throw std::runtime_error("Unsupported model format: " + ext);
    auto file = fs::canonical(path);
    Assimp::Importer importer;
    importer.SetIOHandler(new AssetFiles(file.parent_path()));
    const auto* scene = importer.ReadFile(file.string(),
        aiProcess_Triangulate | aiProcess_SortByPType | aiProcess_ValidateDataStructure);
    if (!scene || !scene->mRootNode)
        throw std::runtime_error("Cannot load " + path + ": " + importer.GetErrorString());
    SceneReader reader(*scene, file.parent_path(), materials, gltf);
    reader.visit(*scene->mRootNode, aiMatrix4x4{});
    if (reader.mesh.indices.empty()) throw std::runtime_error("No triangles in " + path);
    return std::move(reader.mesh);
}
} // namespace blue
