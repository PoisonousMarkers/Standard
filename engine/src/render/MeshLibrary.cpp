#include "render/MeshLibrary.h"
#include <algorithm>

namespace sd {

namespace {
struct BuiltIn {
    const char* name;
    MeshData (*make)();
};
const BuiltIn kBuiltIns[] = {
    {"cube", [] { return primitives::cube(); }},
    {"sphere", [] { return primitives::sphere(0.5f, 32, 16); }},
    {"plane", [] { return primitives::plane(1.0f, 1.0f, 1); }},
};
} // namespace

MeshLibrary::MeshLibrary(Factory factory) : m_factory(std::move(factory)) {}

MeshRef MeshLibrary::get(const std::string& name) {
    if (auto it = m_meshes.find(name); it != m_meshes.end()) return it->second;
    if (!m_factory) return nullptr;
    for (const BuiltIn& b : kBuiltIns) {
        if (name == b.name) {
            MeshRef mesh = m_factory(b.make());
            m_meshes[name] = mesh;
            return mesh;
        }
    }
    return nullptr;
}

void MeshLibrary::add(const std::string& name, MeshRef mesh) { m_meshes[name] = std::move(mesh); }

bool MeshLibrary::contains(const std::string& name) const {
    if (m_meshes.count(name)) return true;
    for (const BuiltIn& b : kBuiltIns)
        if (name == b.name) return true;
    return false;
}

std::string MeshLibrary::nameOf(const Mesh* mesh) const {
    if (!mesh) return {};
    for (const auto& [name, ref] : m_meshes)
        if (ref.get() == mesh) return name;
    return {};
}

const MeshData* MeshLibrary::data(const std::string& name) {
    if (auto it = m_data.find(name); it != m_data.end()) return &it->second;
    for (const BuiltIn& b : kBuiltIns)
        if (name == b.name) return &m_data.emplace(name, b.make()).first->second;
    return nullptr;
}

void MeshLibrary::setData(const std::string& name, MeshData data) { m_data[name] = std::move(data); }

std::vector<std::string> MeshLibrary::names() const {
    std::vector<std::string> out;
    for (const BuiltIn& b : kBuiltIns) out.push_back(b.name);
    for (const auto& [name, ref] : m_meshes)
        if (std::find(out.begin(), out.end(), name) == out.end()) out.push_back(name);
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace sd
