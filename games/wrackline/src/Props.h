#pragma once
// The small models: what lies about, what can be opened and searched, and the gadgets (assets/models/props/<name>.glb). Each file is
// a few named meshes with their own origins, so a lid can turn and a lamp can go out. Collision boxes in a file
// (col_...) are left out: what is solid is decided in code.
#include "GunMods.h"
#include <Standard.h>
#include <map>

namespace wl {

struct PropPart {
    std::string name; // of the mesh in the file; one for each material it has
    MeshRef mesh;
    Material material;
    mat4 rest{1.0f};  // where it is in the model
};
struct Prop {
    std::vector<PropPart> parts;
    AABB bounds;
};

class Props {
public:
    // The names as they are in the folder: item_<id>, crew_locker, gadget_decoy_bell ...
    void load(Renderer& r);
    const Prop* find(const std::string& name) const;
    bool empty() const { return m_props.empty(); }
    static bool solidOnly(const std::string& mesh) { return mesh.starts_with("col_"); }

private:
    std::map<std::string, Prop, std::less<>> m_props;
};

// A thing that lies about: its own model, a gun with the parts that are on it, or a part. Nothing: a box stands in.
struct Art;
std::optional<Prop> propOf(const Art& art, const std::string& item, const std::vector<std::string>& mods);

} // namespace wl
