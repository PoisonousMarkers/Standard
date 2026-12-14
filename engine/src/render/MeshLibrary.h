#pragma once
// Named meshes, so scenes can refer to a mesh by name ("cube", "sphere", "plane",
// or anything a game registers) and the editor can list and save them.
//
//   MeshRef cube = app().renderer().meshes().get("cube");
//   app().renderer().meshes().add("rock", app().renderer().createMesh(myData));
#include "render/Mesh.h"
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace sd {

class MeshLibrary {
public:
    using Factory = std::function<MeshRef(const MeshData&)>;

    // Without a factory (unit tests, no GPU) built-ins can't be created, but
    // add / nameOf still work.
    explicit MeshLibrary(Factory factory = {});

    // Built-ins: "cube", "sphere" and "plane" (unit size; scale with the Transform).
    // Created on first use and cached. Returns nullptr for an unknown name.
    MeshRef get(const std::string& name);
    void add(const std::string& name, MeshRef mesh);
    bool contains(const std::string& name) const;

    // Name a mesh was registered under, or "" if it wasn't.
    std::string nameOf(const Mesh* mesh) const;

    // Every name that get() accepts (built-ins plus added), sorted.
    std::vector<std::string> names() const;

    // CPU copy of a named mesh, for things that need the vertices (collision shapes
    // saved by mesh name, see CollisionShape::fromMesh). Built-ins always have one;
    // other meshes only after setData. nullptr if there is none.
    const MeshData* data(const std::string& name);
    void setData(const std::string& name, MeshData data);

    void clear() {
        m_meshes.clear();
        m_data.clear();
    }

private:
    Factory m_factory;
    std::map<std::string, MeshRef> m_meshes;
    std::map<std::string, MeshData> m_data;
};

} // namespace sd
