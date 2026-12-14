// glTF 2.0 loading (.glb / .gltf) into CPU-side ModelData, using fastgltf.
// Nothing here touches the GPU; Renderer uploads the result.
#include "render/Model.h"

#include "core/Log.h"
#include "core/Profile.h"
#include "render/Texture.h"

#include <fastgltf/core.hpp>
#include <fastgltf/glm_element_traits.hpp>
#include <fastgltf/tools.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <unordered_map>
#include <variant>

namespace sd::gltf {

namespace {

// glTF colour factors are linear; engine Material colours are sRGB.
float linearToSrgb(float c) {
    c = std::max(c, 0.0f);
    return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}

mat4 toGlm(const fastgltf::math::nmat4x4& m) {
    mat4 out(1.0f);
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) out[c][r] = static_cast<float>(m.col(c)[r]);
    return out;
}

// Bytes of a buffer that fastgltf loaded into memory (GLB chunk, data URI, or
// external .bin with LoadExternalBuffers). Empty if the data is not in memory.
std::span<const std::byte> bufferBytes(const fastgltf::Buffer& buffer) {
    return std::visit(
        [](const auto& src) -> std::span<const std::byte> {
            using T = std::decay_t<decltype(src)>;
            if constexpr (std::is_same_v<T, fastgltf::sources::Array> ||
                          std::is_same_v<T, fastgltf::sources::Vector> ||
                          std::is_same_v<T, fastgltf::sources::ByteView>)
                return {src.bytes.data(), src.bytes.size()};
            else
                return {};
        },
        buffer.data);
}

std::optional<std::vector<u8>> readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return std::nullopt;
    std::streamsize size = file.tellg();
    if (size < 0) return std::nullopt;
    std::vector<u8> bytes(static_cast<size_t>(size));
    file.seekg(0);
    if (size > 0 && !file.read(reinterpret_cast<char*>(bytes.data()), size)) return std::nullopt;
    return bytes;
}

// Decode a glTF image from whichever source holds its encoded bytes.
std::optional<Image> decodeImage(const fastgltf::Asset& asset, const fastgltf::Image& image,
                                 const std::filesystem::path& directory) {
    auto decodeSpan = [](std::span<const std::byte> bytes) -> std::optional<Image> {
        if (bytes.empty()) return std::nullopt;
        return Image::decode(reinterpret_cast<const u8*>(bytes.data()), bytes.size());
    };
    return std::visit(
        [&](const auto& src) -> std::optional<Image> {
            using T = std::decay_t<decltype(src)>;
            if constexpr (std::is_same_v<T, fastgltf::sources::BufferView>) {
                const auto& view = asset.bufferViews[src.bufferViewIndex];
                auto bytes = bufferBytes(asset.buffers[view.bufferIndex]);
                if (view.byteOffset + view.byteLength > bytes.size()) return std::nullopt;
                return decodeSpan(bytes.subspan(view.byteOffset, view.byteLength));
            } else if constexpr (std::is_same_v<T, fastgltf::sources::URI>) {
                if (!src.uri->isLocalPath()) return std::nullopt;
                auto bytes = readFile(directory / src.uri->fspath());
                if (!bytes || src.fileByteOffset > bytes->size()) return std::nullopt;
                return Image::decode(bytes->data() + src.fileByteOffset,
                                     bytes->size() - src.fileByteOffset);
            } else if constexpr (std::is_same_v<T, fastgltf::sources::Array> ||
                                 std::is_same_v<T, fastgltf::sources::Vector> ||
                                 std::is_same_v<T, fastgltf::sources::ByteView>) {
                return decodeSpan({src.bytes.data(), src.bytes.size()});
            } else {
                return std::nullopt;
            }
        },
        image.data);
}

// Area-weighted smooth normals for meshes that have none.
void computeNormals(MeshData& mesh) {
    for (Vertex& v : mesh.vertices) v.normal = vec3(0.0f);
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        Vertex& a = mesh.vertices[mesh.indices[i]];
        Vertex& b = mesh.vertices[mesh.indices[i + 1]];
        Vertex& c = mesh.vertices[mesh.indices[i + 2]];
        vec3 n = glm::cross(b.position - a.position, c.position - a.position); // CCW front
        a.normal += n;
        b.normal += n;
        c.normal += n;
    }
    for (Vertex& v : mesh.vertices) {
        float len = glm::length(v.normal);
        v.normal = len > 1e-12f ? v.normal / len : vec3(0.0f, 1.0f, 0.0f);
    }
}

Material convertMaterial(const fastgltf::Material& m) {
    Material out;
    const auto& f = m.pbrData.baseColorFactor;
    float alpha = m.alphaMode == fastgltf::AlphaMode::Blend ? static_cast<float>(f[3]) : 1.0f;
    out.color = vec4(linearToSrgb(static_cast<float>(f[0])), linearToSrgb(static_cast<float>(f[1])),
                     linearToSrgb(static_cast<float>(f[2])), alpha);
    for (int i = 0; i < 3; ++i) out.emissive[i] = linearToSrgb(static_cast<float>(m.emissiveFactor[i]));
    out.emissiveIntensity = static_cast<float>(m.emissiveStrength);
    out.metallic = static_cast<float>(m.pbrData.metallicFactor);
    out.roughness = static_cast<float>(m.pbrData.roughnessFactor);
    if (m.normalTexture) out.normalScale = static_cast<float>(m.normalTexture->scale);
    if (m.occlusionTexture) out.occlusionStrength = static_cast<float>(m.occlusionTexture->strength);
    out.unlit = m.unlit;
    return out;
}

class Loader {
public:
    Loader(const fastgltf::Asset& asset, std::filesystem::path directory)
        : m_asset(asset), m_directory(std::move(directory)) {}

    void addNode(const fastgltf::Node& node, const mat4& world) {
        if (!node.meshIndex) return;
        const fastgltf::Mesh& mesh = m_asset.meshes[*node.meshIndex];
        for (size_t p = 0; p < mesh.primitives.size(); ++p) {
            ModelData::Part part;
            part.name = node.name.empty() ? std::string(mesh.name) : std::string(node.name);
            part.transform = world;
            if (!loadPrimitive(mesh.primitives[p], part)) {
                SD_WARN("glTF: skipping primitive {} of mesh '{}'", p, mesh.name);
                continue;
            }
            m_out.parts.push_back(std::move(part));
        }
    }

    ModelData take() { return std::move(m_out); }

private:
    bool loadPrimitive(const fastgltf::Primitive& prim, ModelData::Part& part) {
        if (prim.type != fastgltf::PrimitiveType::Triangles) {
            SD_WARN("glTF: only triangle primitives are supported");
            return false;
        }
        auto posIt = prim.findAttribute("POSITION");
        if (posIt == prim.attributes.end()) {
            SD_WARN("glTF: primitive has no POSITION attribute");
            return false;
        }
        const auto& posAccessor = m_asset.accessors[posIt->accessorIndex];
        if (posAccessor.type != fastgltf::AccessorType::Vec3) return false;

        MeshData& mesh = part.mesh;
        mesh.vertices.resize(posAccessor.count, Vertex{vec3(0.0f), vec3(0.0f), vec2(0.0f)});
        fastgltf::iterateAccessorWithIndex<vec3>(
            m_asset, posAccessor, [&](vec3 p, size_t i) { mesh.vertices[i].position = p; });

        bool hasNormals = false;
        auto normIt = prim.findAttribute("NORMAL");
        if (normIt != prim.attributes.end()) {
            const auto& acc = m_asset.accessors[normIt->accessorIndex];
            if (acc.type == fastgltf::AccessorType::Vec3 && acc.count == posAccessor.count) {
                fastgltf::iterateAccessorWithIndex<vec3>(
                    m_asset, acc, [&](vec3 n, size_t i) { mesh.vertices[i].normal = n; });
                hasNormals = true;
            }
        }

        auto uvIt = prim.findAttribute("TEXCOORD_0");
        if (uvIt != prim.attributes.end()) {
            const auto& acc = m_asset.accessors[uvIt->accessorIndex];
            if (acc.type == fastgltf::AccessorType::Vec2 && acc.count == posAccessor.count)
                fastgltf::iterateAccessorWithIndex<vec2>(
                    m_asset, acc, [&](vec2 uv, size_t i) { mesh.vertices[i].uv = uv; });
        }

        if (prim.indicesAccessor) {
            const auto& acc = m_asset.accessors[*prim.indicesAccessor];
            mesh.indices.resize(acc.count);
            // Converts u8 / u16 / u32 component types to u32.
            fastgltf::iterateAccessorWithIndex<u32>(
                m_asset, acc, [&](u32 idx, size_t i) { mesh.indices[i] = idx; });
            for (u32 idx : mesh.indices) {
                if (idx >= mesh.vertices.size()) {
                    SD_WARN("glTF: index {} out of range", idx);
                    return false;
                }
            }
        } else {
            mesh.indices.resize(mesh.vertices.size());
            for (size_t i = 0; i < mesh.indices.size(); ++i) mesh.indices[i] = static_cast<u32>(i);
        }
        mesh.indices.resize(mesh.indices.size() / 3 * 3); // drop a dangling partial triangle

        if (!hasNormals) computeNormals(mesh);

        if (prim.materialIndex) {
            const auto& mat = m_asset.materials[*prim.materialIndex];
            part.material = convertMaterial(mat);
            if (mat.pbrData.baseColorTexture)
                part.albedoImage = imageForTexture(mat.pbrData.baseColorTexture->textureIndex);
            if (mat.pbrData.metallicRoughnessTexture)
                part.metallicRoughnessImage = imageForTexture(mat.pbrData.metallicRoughnessTexture->textureIndex);
            if (mat.normalTexture) part.normalImage = imageForTexture(mat.normalTexture->textureIndex);
            if (mat.occlusionTexture) part.occlusionImage = imageForTexture(mat.occlusionTexture->textureIndex);
            if (mat.emissiveTexture) part.emissiveImage = imageForTexture(mat.emissiveTexture->textureIndex);
        }
        return true;
    }

    // Decodes each glTF image at most once; returns the ModelData::images index or -1.
    int imageForTexture(size_t textureIndex) {
        if (textureIndex >= m_asset.textures.size()) return -1;
        const auto& texture = m_asset.textures[textureIndex];
        if (!texture.imageIndex) {
            SD_WARN("glTF: texture {} has no PNG/JPEG image", textureIndex);
            return -1;
        }
        size_t imageIndex = *texture.imageIndex;
        if (auto it = m_imageMap.find(imageIndex); it != m_imageMap.end()) return it->second;

        int result = -1;
        if (auto image = decodeImage(m_asset, m_asset.images[imageIndex], m_directory)) {
            result = static_cast<int>(m_out.images.size());
            m_out.images.push_back(std::move(*image));
        } else {
            SD_WARN("glTF: failed to decode image {} ('{}')", imageIndex,
                    m_asset.images[imageIndex].name);
        }
        m_imageMap[imageIndex] = result;
        return result;
    }

    const fastgltf::Asset& m_asset;
    std::filesystem::path m_directory;
    ModelData m_out;
    std::unordered_map<size_t, int> m_imageMap; // glTF image -> ModelData::images index
};

} // namespace

std::optional<ModelData> parse(const std::vector<u8>& bytes, const std::string& directory) {
    SD_PROFILE_SCOPE("glTF parse");
    if (bytes.empty()) { // fastgltf asserts on a null data pointer
        SD_WARN("glTF: no data");
        return std::nullopt;
    }
    auto data = fastgltf::GltfDataBuffer::FromBytes(reinterpret_cast<const std::byte*>(bytes.data()),
                                                    bytes.size());
    if (data.error() != fastgltf::Error::None) {
        SD_WARN("glTF: cannot read data: {}", fastgltf::getErrorMessage(data.error()));
        return std::nullopt;
    }

    // Extensions we understand (others that are merely "used" are ignored;
    // unknown "required" ones make loadGltf fail).
    fastgltf::Parser parser(fastgltf::Extensions::KHR_texture_transform |
                            fastgltf::Extensions::KHR_materials_emissive_strength |
                            fastgltf::Extensions::KHR_materials_unlit);
    std::filesystem::path dir = directory.empty() ? std::filesystem::path(".") : std::filesystem::path(directory);
    auto asset = parser.loadGltf(data.get(), dir, fastgltf::Options::LoadExternalBuffers);
    if (asset.error() != fastgltf::Error::None) {
        SD_WARN("glTF: parse failed: {} ({})", fastgltf::getErrorName(asset.error()),
                fastgltf::getErrorMessage(asset.error()));
        return std::nullopt;
    }
    const fastgltf::Asset& gltf = asset.get();

    Loader loader(gltf, dir);
    // Recursive walk computing node world transforms.
    auto visit = [&](size_t nodeIndex, const mat4& parent, auto& self) -> void {
        if (nodeIndex >= gltf.nodes.size()) return;
        const auto& node = gltf.nodes[nodeIndex];
        mat4 world = parent * toGlm(fastgltf::getLocalTransformMatrix(node));
        loader.addNode(node, world);
        for (size_t child : node.children) self(child, world, self);
    };

    if (!gltf.scenes.empty()) {
        size_t sceneIndex = gltf.defaultScene.value_or(0);
        if (sceneIndex >= gltf.scenes.size()) sceneIndex = 0;
        for (size_t root : gltf.scenes[sceneIndex].nodeIndices) visit(root, mat4(1.0f), visit);
    } else {
        // No scene: treat every node that is nobody's child as a root.
        std::vector<bool> isChild(gltf.nodes.size(), false);
        for (const auto& node : gltf.nodes)
            for (size_t c : node.children)
                if (c < isChild.size()) isChild[c] = true;
        for (size_t i = 0; i < gltf.nodes.size(); ++i)
            if (!isChild[i]) visit(i, mat4(1.0f), visit);
    }
    return loader.take();
}

std::optional<ModelData> parseFile(const std::string& fullPath) {
    auto bytes = readFile(fullPath);
    if (!bytes) {
        SD_WARN("glTF: cannot open '{}'", fullPath);
        return std::nullopt;
    }
    return parse(*bytes, std::filesystem::path(fullPath).parent_path().string());
}

} // namespace sd::gltf
