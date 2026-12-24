// glTF 2.0 loading (.glb / .gltf) into CPU-side ModelData, using fastgltf.
// Nothing here touches the GPU; Renderer uploads the result.
#include "render/Model.h"

#include "core/Log.h"
#include "core/Profile.h"
#include "render/Texture.h"

#include <fastgltf/core.hpp>
#include <fastgltf/glm_element_traits.hpp>
#include <fastgltf/tools.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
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

// The accessor, or null if it doesn't exist or points outside the file's data. fastgltf reads
// through accessors without looking, so every one used goes through here first.
const fastgltf::Accessor* usableAccessor(const fastgltf::Asset& gltf, size_t index) {
    if (index >= gltf.accessors.size()) return nullptr;
    const fastgltf::Accessor& acc = gltf.accessors[index];
    // `count` elements of `size` bytes, `stride` apart, from byteOffset within a buffer view.
    const auto fits = [&](size_t viewIndex, size_t byteOffset, size_t count, size_t size, size_t stride) {
        if (viewIndex >= gltf.bufferViews.size()) return false;
        const fastgltf::BufferView& view = gltf.bufferViews[viewIndex];
        if (view.bufferIndex >= gltf.buffers.size()) return false;
        const size_t bytes = bufferBytes(gltf.buffers[view.bufferIndex]).size();
        if (view.byteOffset > bytes || view.byteLength > bytes - view.byteOffset) return false;
        if (count == 0) return true;
        if (size == 0 || byteOffset > view.byteLength || size > view.byteLength - byteOffset) return false;
        return stride == 0 || (count - 1) <= (view.byteLength - byteOffset - size) / stride;
    };
    const size_t size = fastgltf::getElementByteSize(acc.type, acc.componentType);
    if (size == 0) return nullptr;
    if (acc.bufferViewIndex) {
        const size_t view = *acc.bufferViewIndex;
        const size_t stride = view < gltf.bufferViews.size() ? gltf.bufferViews[view].byteStride.value_or(size) : size;
        if (!fits(view, acc.byteOffset, acc.count, size, stride)) return nullptr;
    } else if (acc.count > (size_t{1} << 26)) {
        return nullptr; // all zeros, so nothing in the file backs the size it claims
    }
    if (acc.sparse) {
        const fastgltf::SparseAccessor& sp = *acc.sparse;
        const size_t indexSize = fastgltf::getComponentByteSize(sp.indexComponentType);
        if (sp.count > acc.count || !fits(sp.indicesBufferView, sp.indicesByteOffset, sp.count, indexSize, indexSize) ||
            !fits(sp.valuesBufferView, sp.valuesByteOffset, sp.count, size, size))
            return nullptr;
    }
    return &acc;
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
                                 const std::filesystem::path& directory, Images images, bool srgb) {
    const auto decode = [&](const u8* data, size_t size) { return images == Images::Shared ? Image::forCard(data, size, srgb) : Image::decode(data, size); };
    auto decodeSpan = [&](std::span<const std::byte> bytes) -> std::optional<Image> {
        if (bytes.empty()) return std::nullopt;
        return decode(reinterpret_cast<const u8*>(bytes.data()), bytes.size());
    };
    return std::visit(
        [&](const auto& src) -> std::optional<Image> {
            using T = std::decay_t<decltype(src)>;
            if constexpr (std::is_same_v<T, fastgltf::sources::BufferView>) {
                if (src.bufferViewIndex >= asset.bufferViews.size()) return std::nullopt;
                const auto& view = asset.bufferViews[src.bufferViewIndex];
                if (view.bufferIndex >= asset.buffers.size()) return std::nullopt;
                auto bytes = bufferBytes(asset.buffers[view.bufferIndex]);
                if (view.byteOffset > bytes.size() || view.byteLength > bytes.size() - view.byteOffset) return std::nullopt;
                return decodeSpan(bytes.subspan(view.byteOffset, view.byteLength));
            } else if constexpr (std::is_same_v<T, fastgltf::sources::URI>) {
                if (!src.uri->isLocalPath()) return std::nullopt;
                auto bytes = readFile(directory / src.uri->fspath());
                if (!bytes || src.fileByteOffset > bytes->size()) return std::nullopt;
                return decode(bytes->data() + src.fileByteOffset, bytes->size() - src.fileByteOffset);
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
    if (m.transmission && m.transmission->transmissionFactor > 0.5f) {
        out.glass = true;
        out.ior = static_cast<float>(m.ior);
        if (alpha > 0.999f) out.color.a = 0.25f; // how it is blended without ray tracing
    }
    return out;
}

Transform nodeLocalTransform(const fastgltf::Node& node) {
    if (const auto* trs = std::get_if<fastgltf::TRS>(&node.transform)) {
        Transform t;
        t.position = vec3(trs->translation.x(), trs->translation.y(), trs->translation.z());
        t.rotation = glm::normalize(quat(static_cast<float>(trs->rotation.w()), static_cast<float>(trs->rotation.x()),
                                         static_cast<float>(trs->rotation.y()), static_cast<float>(trs->rotation.z())));
        t.scale = vec3(trs->scale.x(), trs->scale.y(), trs->scale.z());
        return t;
    }
    return Transform::fromMatrix(toGlm(fastgltf::getLocalTransformMatrix(node)));
}

bool nearlyEqual(const mat4& a, const mat4& b) {
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            if (std::abs(a[c][r] - b[c][r]) > 1e-5f) return false;
    return true;
}

// What the mesh and animation loading need to know about the skeleton.
struct SkinTables {
    // For each glTF skin: its joint list as indices into ModelData::skeleton.
    std::vector<std::vector<u16>> skinJoints;
    // For each glTF node: the skeleton joints it drives (empty for non-joints; more than
    // one only when two skins bind the same node with different inverse bind matrices).
    std::vector<std::vector<int>> nodeJoints;
};

// One skeleton for the whole file: every node that is a joint of any skin, parents first.
// Nodes that are not joints but sit above or between joints are folded into
// Joint::preTransform (at their rest transform).
void buildSkeleton(const fastgltf::Asset& gltf, Skeleton& skeleton, SkinTables& tables) {
    const size_t nodeCount = gltf.nodes.size();
    tables.skinJoints.assign(gltf.skins.size(), {});
    tables.nodeJoints.assign(nodeCount, {});

    std::vector<int> parentNode(nodeCount, -1);
    for (size_t i = 0; i < nodeCount; ++i)
        for (size_t c : gltf.nodes[i].children)
            if (c < nodeCount && c != i) parentNode[c] = static_cast<int>(i);
    std::vector<bool> isJoint(nodeCount, false);
    size_t jointNodes = 0;
    for (const auto& skin : gltf.skins)
        for (size_t n : skin.joints)
            if (n < nodeCount && !isJoint[n]) {
                isJoint[n] = true;
                ++jointNodes;
            }
    if (jointNodes == 0) return;
    if (jointNodes > 4096) {
        SD_WARN("glTF: {} joints is more than the supported 4096; skinning is ignored", jointNodes);
        return;
    }

    // Depth-first from the hierarchy roots, so a joint's parent always gets a smaller index.
    // `depth` guards against cycles in a malformed file.
    std::vector<int> nodeJoint(nodeCount, -1);
    auto visit = [&](size_t node, int parentJoint, const mat4& pre, size_t depth, auto& self) -> void {
        if (depth > nodeCount) return;
        const fastgltf::Node& n = gltf.nodes[node];
        int nextParent = parentJoint;
        mat4 nextPre = pre;
        if (isJoint[node]) {
            if (nodeJoint[node] >= 0) return;
            Joint joint;
            joint.name = std::string(n.name);
            joint.parent = parentJoint;
            joint.rest = nodeLocalTransform(n);
            joint.preTransform = pre;
            nodeJoint[node] = static_cast<int>(skeleton.joints.size());
            skeleton.joints.push_back(std::move(joint));
            nextParent = nodeJoint[node];
            nextPre = mat4(1.0f);
        } else {
            nextPre = pre * toGlm(fastgltf::getLocalTransformMatrix(n));
        }
        for (size_t c : n.children)
            if (c < nodeCount) self(c, nextParent, nextPre, depth + 1, self);
    };
    for (size_t i = 0; i < nodeCount; ++i)
        if (parentNode[i] < 0) visit(i, -1, mat4(1.0f), 0, visit);

    for (size_t i = 0; i < nodeCount; ++i)
        if (nodeJoint[i] >= 0) tables.nodeJoints[i].push_back(nodeJoint[i]);

    // Inverse bind matrices belong to the skin, not the node. When a second skin binds a
    // node differently, that node gets another joint (same parent, same animation).
    std::vector<bool> bound(skeleton.joints.size(), false);
    for (size_t s = 0; s < gltf.skins.size(); ++s) {
        const auto& skin = gltf.skins[s];
        std::vector<mat4> inverseBind(skin.joints.size(), mat4(1.0f));
        if (skin.inverseBindMatrices) {
            const fastgltf::Accessor* acc = usableAccessor(gltf, *skin.inverseBindMatrices);
            if (acc && acc->type == fastgltf::AccessorType::Mat4 && acc->count >= skin.joints.size())
                fastgltf::iterateAccessorWithIndex<mat4>(gltf, *acc, [&](const mat4& m, size_t i) {
                    if (i < inverseBind.size()) inverseBind[i] = m;
                });
            else
                SD_WARN("glTF: skin '{}' has unusable inverse bind matrices", skin.name);
        }
        auto& map = tables.skinJoints[s];
        map.resize(skin.joints.size(), 0);
        for (size_t k = 0; k < skin.joints.size(); ++k) {
            const size_t node = skin.joints[k];
            if (node >= nodeCount || nodeJoint[node] < 0) continue;
            int joint = -1;
            for (int candidate : tables.nodeJoints[node]) {
                const size_t c = static_cast<size_t>(candidate);
                if (!bound[c] || nearlyEqual(skeleton.joints[c].inverseBind, inverseBind[k])) {
                    joint = candidate;
                    break;
                }
            }
            if (joint < 0) {
                Joint copy = skeleton.joints[static_cast<size_t>(nodeJoint[node])];
                joint = static_cast<int>(skeleton.joints.size());
                skeleton.joints.push_back(std::move(copy));
                bound.push_back(false);
                tables.nodeJoints[node].push_back(joint);
            }
            skeleton.joints[static_cast<size_t>(joint)].inverseBind = inverseBind[k];
            bound[static_cast<size_t>(joint)] = true;
            map[k] = static_cast<u16>(joint);
        }
    }
}

// Keyframe times of an animation sampler; empty if they are unusable.
std::vector<float> readTimes(const fastgltf::Asset& gltf, size_t accessorIndex) {
    std::vector<float> times;
    const fastgltf::Accessor* acc = usableAccessor(gltf, accessorIndex);
    if (!acc || acc->type != fastgltf::AccessorType::Scalar) return times;
    times.resize(acc->count);
    fastgltf::iterateAccessorWithIndex<float>(gltf, *acc, [&](float t, size_t i) { times[i] = t; });
    return times;
}

// Fills a track from a sampler. CUBICSPLINE stores (in-tangent, value, out-tangent) per
// key; the values are kept and played back with linear interpolation.
template <typename T, typename Source, typename Convert>
bool readTrack(const fastgltf::Asset& gltf, const fastgltf::AnimationSampler& sampler, fastgltf::AccessorType type,
               Track<T>& track, Convert&& convert) {
    const fastgltf::Accessor* output = usableAccessor(gltf, sampler.outputAccessor);
    if (!output || output->type != type) return false;
    const fastgltf::Accessor& acc = *output;
    std::vector<float> times = readTimes(gltf, sampler.inputAccessor);
    const bool cubic = sampler.interpolation == fastgltf::AnimationInterpolation::CubicSpline;
    const size_t stride = cubic ? 3 : 1;
    if (times.empty() || acc.count < times.size() * stride) return false;
    track.values.resize(times.size());
    fastgltf::iterateAccessorWithIndex<Source>(gltf, acc, [&](const Source& v, size_t i) {
        if (i % stride == stride / 2 && i / stride < track.values.size()) track.values[i / stride] = convert(v);
    });
    track.times = std::move(times);
    track.interpolation = sampler.interpolation == fastgltf::AnimationInterpolation::Step ? Interpolation::Step
                                                                                         : Interpolation::Linear;
    return true;
}

void loadAnimations(const fastgltf::Asset& gltf, const SkinTables& tables, ModelData& out) {
    for (size_t a = 0; a < gltf.animations.size(); ++a) {
        const fastgltf::Animation& anim = gltf.animations[a];
        AnimationClip clip;
        clip.name = anim.name.empty() ? "animation " + std::to_string(a) : std::string(anim.name);
        bool warnedCubic = false;
        std::unordered_map<int, size_t> channelOfJoint; // joint -> index into clip.channels
        for (const auto& channel : anim.channels) {
            if (!channel.nodeIndex || *channel.nodeIndex >= tables.nodeJoints.size()) continue;
            if (channel.samplerIndex >= anim.samplers.size()) continue;
            const auto& joints = tables.nodeJoints[*channel.nodeIndex];
            if (joints.empty()) continue; // animates a node that is not a joint
            const auto& sampler = anim.samplers[channel.samplerIndex];
            if (sampler.interpolation == fastgltf::AnimationInterpolation::CubicSpline && !warnedCubic) {
                SD_WARN("glTF: animation '{}' uses CUBICSPLINE; it is played with linear interpolation", clip.name);
                warnedCubic = true;
            }

            Track<vec3> vectors;
            Track<quat> rotations;
            bool ok = false;
            if (channel.path == fastgltf::AnimationPath::Rotation) {
                ok = readTrack<quat, vec4>(gltf, sampler, fastgltf::AccessorType::Vec4, rotations, [](const vec4& v) {
                    const quat q(v.w, v.x, v.y, v.z);
                    return glm::dot(q, q) > 1e-12f ? glm::normalize(q) : quat(1.0f, 0.0f, 0.0f, 0.0f);
                });
            } else if (channel.path == fastgltf::AnimationPath::Translation ||
                       channel.path == fastgltf::AnimationPath::Scale) {
                ok = readTrack<vec3, vec3>(gltf, sampler, fastgltf::AccessorType::Vec3, vectors,
                                           [](const vec3& v) { return v; });
            } else {
                continue; // morph target weights
            }
            if (!ok) {
                SD_WARN("glTF: animation '{}' has a channel with unusable data; skipped", clip.name);
                continue;
            }
            const std::vector<float>& times = channel.path == fastgltf::AnimationPath::Rotation ? rotations.times
                                                                                                : vectors.times;
            for (float t : times) clip.duration = std::max(clip.duration, t);
            for (int joint : joints) {
                auto [it, added] = channelOfJoint.try_emplace(joint, clip.channels.size());
                if (added) {
                    clip.channels.emplace_back();
                    clip.channels.back().joint = joint;
                }
                JointChannel& jc = clip.channels[it->second];
                if (channel.path == fastgltf::AnimationPath::Rotation) jc.rotation = rotations;
                else if (channel.path == fastgltf::AnimationPath::Translation) jc.translation = vectors;
                else jc.scale = vectors;
            }
        }
        out.animations.push_back(std::move(clip));
    }
}

class Loader {
public:
    Loader(const fastgltf::Asset& asset, std::filesystem::path directory, Images images)
        : m_asset(asset), m_directory(std::move(directory)), m_images(images) {}

    // Skeleton and animations, when the file has skins. Call before addNode.
    void loadSkins() {
        if (m_asset.skins.empty()) return;
        buildSkeleton(m_asset, m_out.skeleton, m_skins);
        if (m_out.skeleton.empty()) return;
        loadAnimations(m_asset, m_skins, m_out);
    }

    void addNode(const fastgltf::Node& node, const mat4& world) {
        if (!node.meshIndex || *node.meshIndex >= m_asset.meshes.size()) return;
        const fastgltf::Mesh& mesh = m_asset.meshes[*node.meshIndex];
        for (size_t p = 0; p < mesh.primitives.size(); ++p) {
            ModelData::Part part;
            part.name = node.name.empty() ? std::string(mesh.name) : std::string(node.name);
            part.transform = world;
            if (!loadPrimitive(mesh.primitives[p], part)) {
                SD_WARN("glTF: skipping primitive {} of mesh '{}'", p, mesh.name);
                continue;
            }
            if (node.skinIndex && *node.skinIndex < m_skins.skinJoints.size() && !m_out.skeleton.empty() &&
                loadSkin(mesh.primitives[p], m_skins.skinJoints[*node.skinIndex], part.mesh)) {
                // A skinned mesh is placed by its joints alone (glTF ignores its node transform).
                part.transform = mat4(1.0f);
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
        const fastgltf::Accessor* positions = usableAccessor(m_asset, posIt->accessorIndex);
        if (!positions || positions->type != fastgltf::AccessorType::Vec3) return false;
        const fastgltf::Accessor& posAccessor = *positions;

        MeshData& mesh = part.mesh;
        mesh.vertices.resize(posAccessor.count, Vertex{vec3(0.0f), vec3(0.0f), vec2(0.0f)});
        fastgltf::iterateAccessorWithIndex<vec3>(
            m_asset, posAccessor, [&](vec3 p, size_t i) { mesh.vertices[i].position = p; });

        bool hasNormals = false;
        auto normIt = prim.findAttribute("NORMAL");
        if (normIt != prim.attributes.end()) {
            const fastgltf::Accessor* acc = usableAccessor(m_asset, normIt->accessorIndex);
            if (acc && acc->type == fastgltf::AccessorType::Vec3 && acc->count == posAccessor.count) {
                fastgltf::iterateAccessorWithIndex<vec3>(
                    m_asset, *acc, [&](vec3 n, size_t i) { mesh.vertices[i].normal = n; });
                hasNormals = true;
            }
        }

        auto uvIt = prim.findAttribute("TEXCOORD_0");
        if (uvIt != prim.attributes.end()) {
            const fastgltf::Accessor* acc = usableAccessor(m_asset, uvIt->accessorIndex);
            if (acc && acc->type == fastgltf::AccessorType::Vec2 && acc->count == posAccessor.count)
                fastgltf::iterateAccessorWithIndex<vec2>(
                    m_asset, *acc, [&](vec2 uv, size_t i) { mesh.vertices[i].uv = uv; });
        }

        if (prim.indicesAccessor) {
            const fastgltf::Accessor* acc = usableAccessor(m_asset, *prim.indicesAccessor);
            if (!acc || acc->type != fastgltf::AccessorType::Scalar) return false;
            mesh.indices.resize(acc->count);
            // Converts u8 / u16 / u32 component types to u32.
            fastgltf::iterateAccessorWithIndex<u32>(
                m_asset, *acc, [&](u32 idx, size_t i) { mesh.indices[i] = idx; });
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

        if (prim.materialIndex && *prim.materialIndex < m_asset.materials.size()) {
            const auto& mat = m_asset.materials[*prim.materialIndex];
            part.material = convertMaterial(mat);
            if (mat.pbrData.baseColorTexture)
                part.albedoImage = imageForTexture(mat.pbrData.baseColorTexture->textureIndex, true);
            if (mat.pbrData.metallicRoughnessTexture)
                part.metallicRoughnessImage = imageForTexture(mat.pbrData.metallicRoughnessTexture->textureIndex, false);
            if (mat.normalTexture) part.normalImage = imageForTexture(mat.normalTexture->textureIndex, false);
            if (mat.occlusionTexture) part.occlusionImage = imageForTexture(mat.occlusionTexture->textureIndex, false);
            if (mat.emissiveTexture) part.emissiveImage = imageForTexture(mat.emissiveTexture->textureIndex, true);
        }
        return true;
    }

    // JOINTS_0 / WEIGHTS_0 into mesh.skin, with joints remapped to skeleton indices and
    // weights normalised. Returns false (mesh stays unskinned) if the primitive has none.
    bool loadSkin(const fastgltf::Primitive& prim, const std::vector<u16>& skinJoints, MeshData& mesh) {
        auto jointIt = prim.findAttribute("JOINTS_0");
        auto weightIt = prim.findAttribute("WEIGHTS_0");
        if (jointIt == prim.attributes.end() || weightIt == prim.attributes.end() || skinJoints.empty()) return false;
        const fastgltf::Accessor* jointData = usableAccessor(m_asset, jointIt->accessorIndex);
        const fastgltf::Accessor* weightData = usableAccessor(m_asset, weightIt->accessorIndex);
        if (!jointData || !weightData) return false;
        const fastgltf::Accessor &jointAcc = *jointData, &weightAcc = *weightData;
        const size_t count = mesh.vertices.size();
        if (jointAcc.type != fastgltf::AccessorType::Vec4 || weightAcc.type != fastgltf::AccessorType::Vec4 ||
            jointAcc.count != count || weightAcc.count != count) {
            SD_WARN("glTF: JOINTS_0 / WEIGHTS_0 do not match the vertices; drawing the mesh unskinned");
            return false;
        }
        std::vector<glm::u16vec4> joints(count);
        std::vector<vec4> weights(count);
        // Converts u8 joints to u16 and normalised u8 / u16 weights to float.
        fastgltf::iterateAccessorWithIndex<glm::u16vec4>(m_asset, jointAcc,
                                                         [&](glm::u16vec4 j, size_t i) { joints[i] = j; });
        fastgltf::iterateAccessorWithIndex<vec4>(m_asset, weightAcc, [&](vec4 w, size_t i) { weights[i] = w; });

        mesh.skin.resize(count);
        bool badJoint = false;
        for (size_t i = 0; i < count; ++i) {
            SkinVertex& out = mesh.skin[i];
            float total = 0.0f;
            for (int k = 0; k < 4; ++k) {
                float w = std::isfinite(weights[i][k]) ? std::max(weights[i][k], 0.0f) : 0.0f;
                u16 joint = 0;
                if (w > 0.0f) {
                    if (joints[i][k] < skinJoints.size()) {
                        joint = skinJoints[joints[i][k]];
                    } else {
                        badJoint = true;
                        w = 0.0f;
                    }
                }
                out.joints[k] = joint;
                out.weights[k] = w;
                total += w;
            }
            if (total > 1e-8f) {
                for (float& w : out.weights) w /= total;
            } else {
                // Unweighted vertex: follow the skin's first joint rather than collapse to the origin.
                out.joints[0] = skinJoints[0];
                out.weights[0] = 1.0f;
            }
        }
        if (badJoint) SD_WARN("glTF: a skinned mesh refers to joints outside its skin");
        return true;
    }

    bool cookedAt(int image) const { return image >= 0 && m_out.images[static_cast<size_t>(image)].cooked; }

    // The file of an image that is left to the caller, or "".
    std::string sharedFile(const fastgltf::Image& image) const {
        const auto* uri = std::get_if<fastgltf::sources::URI>(&image.data);
        if (m_images != Images::Shared || !uri || !uri->uri->isLocalPath() || uri->fileByteOffset != 0) return {};
        std::error_code ec;
        const std::filesystem::path file = m_directory / uri->uri->fspath();
        return std::filesystem::exists(file, ec) ? file.lexically_normal().string() : std::string();
    }

    // Decodes each glTF image at most once; returns the ModelData::images index or -1. Only a cooked picture cares for
    // `srgb`: it was made for the one or the other.
    int imageForTexture(size_t textureIndex, bool srgb) {
        if (textureIndex >= m_asset.textures.size()) return -1;
        const auto& texture = m_asset.textures[textureIndex];
        if (!texture.imageIndex) {
            SD_WARN("glTF: texture {} has no PNG/JPEG image", textureIndex);
            return -1;
        }
        size_t imageIndex = *texture.imageIndex;
        if (imageIndex >= m_asset.images.size()) return -1;
        if (auto it = m_imageMap.find({imageIndex, true}); it != m_imageMap.end() && (srgb || !cookedAt(it->second))) return it->second;
        if (auto it = m_imageMap.find({imageIndex, false}); it != m_imageMap.end() && (!srgb || !cookedAt(it->second))) return it->second;

        int result = -1;
        if (m_images == Images::None) {
            result = static_cast<int>(m_out.images.size());
            m_out.images.emplace_back();
        } else if (std::string file = sharedFile(m_asset.images[imageIndex]); !file.empty()) {
            result = static_cast<int>(m_out.images.size());
            m_out.images.emplace_back();
            m_out.imageFiles.resize(m_out.images.size());
            m_out.imageFiles.back() = std::move(file);
        } else if (auto image = decodeImage(m_asset, m_asset.images[imageIndex], m_directory, m_images, srgb)) {
            result = static_cast<int>(m_out.images.size());
            m_out.images.push_back(std::move(*image));
        } else {
            SD_WARN("glTF: failed to decode image {} ('{}')", imageIndex,
                    m_asset.images[imageIndex].name);
        }
        m_imageMap[{imageIndex, srgb}] = result;
        return result;
    }

    const fastgltf::Asset& m_asset;
    std::filesystem::path m_directory;
    Images m_images;
    ModelData m_out;
    SkinTables m_skins;
    std::map<std::pair<size_t, bool>, int> m_imageMap; // glTF image and sRGB -> ModelData::images index
};

} // namespace

std::optional<ModelData> parse(const std::vector<u8>& bytes, const std::string& directory, Images images) {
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
                            fastgltf::Extensions::KHR_materials_unlit |
                            fastgltf::Extensions::KHR_materials_transmission |
                            fastgltf::Extensions::KHR_materials_ior);
    std::filesystem::path dir = directory.empty() ? std::filesystem::path(".") : std::filesystem::path(directory);
    auto asset = parser.loadGltf(data.get(), dir, fastgltf::Options::LoadExternalBuffers);
    if (asset.error() != fastgltf::Error::None) {
        SD_WARN("glTF: parse failed: {} ({})", fastgltf::getErrorName(asset.error()),
                fastgltf::getErrorMessage(asset.error()));
        return std::nullopt;
    }
    const fastgltf::Asset& gltf = asset.get();

    Loader loader(gltf, dir, images);
    loader.loadSkins();
    // Recursive walk computing node world transforms. A node has one place in the tree, so a
    // second visit means a damaged file (a cycle never ends).
    std::vector<bool> visited(gltf.nodes.size(), false);
    auto visit = [&](size_t nodeIndex, const mat4& parent, auto& self) -> void {
        if (nodeIndex >= gltf.nodes.size() || visited[nodeIndex]) return;
        visited[nodeIndex] = true;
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

std::optional<ModelData> parseFile(const std::string& fullPath, Images images) {
    auto bytes = readFile(fullPath);
    if (!bytes) {
        SD_WARN("glTF: cannot open '{}'", fullPath);
        return std::nullopt;
    }
    return parse(*bytes, std::filesystem::path(fullPath).parent_path().string(), images);
}

} // namespace sd::gltf
