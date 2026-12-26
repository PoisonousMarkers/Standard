#include "LookArt.h"
#include <algorithm>
#include <cmath>

namespace wl {
namespace {

// All dimensions below are millimetres in the bind pose. Group by finish so even a
// whole row of pins, teeth or windings costs just one draw for that finish.
enum Finish { Seal, Enamel, Alloy, Inlay, Count };
struct Bench {
    ModelData& data;
    std::array<ModelData::Part, Count> parts{};
    vec3 origin{}, right{}, up{}, out{};
    SkinVertex skin{};
    float scale = 1;

    Bench(ModelData& m, const Dress& dress, Trim style) : data(m) {
        const auto finish = [&](Finish f, vec3 rgb, float metal, float rough) {
            auto& mat = parts[f].material;
            mat.color = vec4(lookSrgb(rgb), 1);
            mat.metallic = metal;
            mat.roughness = rough;
        };
        const vec3 metal = style == Trim::Caisson ? vec3(.63f,.46f,.27f) :
                           style == Trim::Bobbin ? vec3(.49f,.31f,.22f) : vec3(.51f,.55f,.54f);
        finish(Seal, vec3(.018f,.022f,.024f), .05f, .78f);
        finish(Enamel, dress.colours[0].value_or(vec3(.392f,.389f,.344f)), .24f, .32f);
        finish(Alloy, metal, .88f, .26f);
        finish(Inlay, dress.colours[2].value_or(vec3(.68f,.85f,.75f)), .08f, .39f);
    }
    void flush() {
        for (auto& p : parts)
            if (!p.mesh.indices.empty()) {
                p.name = "armour_fitting";
                data.parts.push_back(std::move(p));
            }
    }
    bool mount(const std::string& joint, vec3 at, vec3 face, vec3 vertical, float size = 1) {
        const auto& joints = data.skeleton.joints;
        for (size_t i = 0; i < joints.size(); ++i) {
            if (joints[i].name != joint) continue;
            skin.joints[0] = static_cast<u16>(i);
            skin.weights[0] = 1;
            origin = at;
            out = glm::normalize(face);
            right = glm::normalize(glm::cross(vertical, out));
            up = glm::cross(out, right);
            scale = size;
            return true;
        }
        return false;
    }
    vec3 point(vec2 p, float z) const {
        return (origin + scale * (right*p.x + up*p.y + out*z)) * .001f;
    }

    // A convex stamping with a chamfer that catches the light on the outside edge.
    void stamp(Finish f, std::vector<vec2> rim, float back, float front, float bevel = .09f) {
        MeshData& m = parts[f].mesh;
        vec2 mid(0);
        float area = 0;
        const size_t n = rim.size();
        for (size_t i = 0; i < n; ++i) {
            mid += rim[i];
            const vec2 a = rim[i], b = rim[(i+1)%n];
            area += a.x*b.y - a.y*b.x;
        }
        mid /= static_cast<float>(n);
        if (area < 0) std::reverse(rim.begin(), rim.end());
        const auto vertex = [&](vec3 p, vec3 normal) {
            m.vertices.push_back({p, normal, vec2(0)});
            m.skin.push_back(skin);
        };
        const auto wall = [&](vec3 a, vec3 b, vec3 c, vec3 d) {
            const vec3 normal = glm::normalize(glm::cross(b-a, d-a));
            const auto i = static_cast<u32>(m.vertices.size());
            vertex(a,normal), vertex(b,normal), vertex(c,normal), vertex(d,normal);
            m.indices.insert(m.indices.end(), {i,i+1,i+2,i,i+2,i+3});
        };
        const float lip = front - std::min(2.5f,(front-back)*.35f);
        const auto inset = [&](vec2 p) { return point(p + (mid-p)*bevel, front); };
        const auto start = static_cast<u32>(m.vertices.size());
        for (vec2 p : rim) vertex(inset(p),out), vertex(point(p,back),-out);
        for (size_t i = 0; i < n; ++i) {
            const vec2 a = rim[i], b = rim[(i+1)%n];
            wall(point(a,back),point(b,back),point(b,lip),point(a,lip));
            wall(point(a,lip),point(b,lip),inset(b),inset(a));
            if (i > 0 && i+1 < n) {
                const auto j = start + 2*static_cast<u32>(i);
                m.indices.insert(m.indices.end(), {start,j,j+2,start+1,j+3,j+1});
            }
        }
    }
    void bar(Finish f, float x, float y, float w, float h, float a, float b) {
        const float dx = w/2, dy = h/2, c = std::min(dx,dy)*.44f;
        stamp(f, {{x-dx+c,y-dy},{x+dx-c,y-dy},{x+dx,y-dy+c},{x+dx,y+dy-c},
                  {x+dx-c,y+dy},{x-dx+c,y+dy},{x-dx,y+dy-c},{x-dx,y-dy+c}}, a,b,.045f);
    }
    void disc(Finish f, float x, float y, float r, float a, float b, int sides = 20) {
        std::vector<vec2> rim;
        for (int i = 0; i < sides; ++i) {
            const float t = 2*math::kPi*static_cast<float>(i)/static_cast<float>(sides);
            rim.emplace_back(x+r*std::cos(t),y+r*std::sin(t));
        }
        stamp(f,std::move(rim),a,b,.065f);
    }

    void valve() {
        disc(Seal,0,0,59,-39,5);
        disc(Alloy,0,0,55,4,16,24);
        disc(Enamel,0,0,47,15,19);
        disc(Seal,0,0,36,18,21);
        for (int i = 0; i < 8; ++i) {
            const float t = static_cast<float>(i)*math::kPi/4;
            disc(Alloy,42*std::cos(t),42*std::sin(t),3.6f,18,22,6);
        }
        for (float x : {-20.f,-10.f,0.f,10.f,20.f})
            bar(x == 0 ? Inlay : Alloy,x,0,5,64-std::abs(x)*.8f,20,25);
    }
    void vane(float s) {
        stamp(Seal,{{-37*s,-44},{-32*s,34},{61*s,93},{28*s,-15}},-32,4);
        stamp(Enamel,{{-34*s,-39},{-30*s,32},{59*s,91},{24*s,-12}},3,12);
        stamp(Alloy,{{-30*s,32},{59*s,91},{51*s,78},{-29*s,22}},11,15);
        stamp(Inlay,{{-23*s,6},{45*s,62},{25*s,20},{-22*s,-12}},12,16);
        disc(Seal,-13*s,-23,7,11,15);
        disc(Alloy,-13*s,-23,4,14,18,6);
    }
    void reeds() {
        bar(Seal,0,0,108,86,-38,4);
        for (float i : {-2.f,-1.f,0.f,1.f,2.f}) {
            const float x = i*20, h = 121-std::abs(i)*19;
            bar(Alloy,x,h/2-41,17,h,-8,11);
            bar(Enamel,x,h/2-42,14,h-5,10,16);
            bar(Inlay,x,h-54,11,9,15,18);
            bar(Seal,x,-10,7,36,15,18);
        }
        bar(Alloy,0,-32,110,10,16,21);
    }
    void scales(float s) {
        stamp(Seal,{{-56*s,-32},{-40*s,57},{51*s,48},{48*s,-34},{-6*s,-68}},-39,3);
        for (float i : {0.f,1.f,2.f}) {
            const float y = 28*i-39, z = 7*i, w = 47+i*6;
            stamp(Alloy,{{-w*s,y+21},{w*s,y+12},{(w-12)*s,y-9},{-6*s,y-30},{-w*s,y-12}},z,z+9);
            stamp(Enamel,{{-w*s,y+21},{w*s,y+12},{(w-12)*s,y-5},{-6*s,y-25},{-w*s,y-9}},z+8,z+14);
            stamp(Inlay,{{-39*s,y+5},{-10*s,y-6},{-10*s,y-15},{-39*s,y-4}},z+13,z+16);
        }
    }
    void spool() {
        bar(Seal,0,0,106,98,-42,2);
        disc(Alloy,0,0,54,1,8);
        disc(Seal,0,0,49,7,12);
        for (int i = 0; i < 5; ++i) {
            const float t = static_cast<float>(i);
            disc(i%2 ? Enamel : Inlay,0,0,45-5*t,11+t*2,14+t*2,28);
        }
        disc(Seal,0,0,21,21,25);
        disc(Alloy,0,0,16,24,30,8);
        disc(Seal,0,0,8,29,31,6);
        for (float x : {-1.f,1.f})
            stamp(Enamel,{{x*12,-7},{x*47,-25},{x*51,-10},{x*15,6}},22,27);
    }
    void motif(Trim style, float side) {
        switch (style) {
        case Trim::Caisson: valve(); break;
        case Trim::Tern: vane(side); break;
        case Trim::Sounder: reeds(); break;
        case Trim::Shale: scales(side); break;
        case Trim::Bobbin: spool(); break;
        default: break;
        }
    }

    // A bent guard or cable. Keep the seam on the same side through the bend.
    void bend(Finish f, vec3 a, vec3 b, vec3 c, vec3 d, float radius, vec3 axis) {
        MeshData& m = parts[f].mesh;
        constexpr u32 around = 10, steps = 18;
        for (u32 i = 0; i <= steps; ++i) {
            const float t = static_cast<float>(i)/steps, u = 1-t;
            const vec3 centre = u*u*u*a + 3*u*u*t*b + 3*u*t*t*c + t*t*t*d;
            const vec3 tangent = glm::normalize(u*u*(b-a) + 2*u*t*(c-b) + t*t*(d-c));
            const vec3 x = glm::normalize(glm::cross(axis,tangent)), y = glm::cross(tangent,x);
            const auto start = static_cast<u32>(m.vertices.size());
            for (u32 j = 0; j < around; ++j) {
                const float angle = 2*math::kPi*static_cast<float>(j)/around;
                const vec3 n = std::cos(angle)*x + std::sin(angle)*y;
                m.vertices.push_back({(centre + radius*n)*.001f,n,vec2(0)});
                m.skin.push_back(skin);
                if (i == 0) continue;
                const u32 p = start+j, q = start+(j+1)%around;
                m.indices.insert(m.indices.end(), {p-around,q-around,q,p-around,q,p});
            }
        }
    }

    void head(Trim style) {
        const vec3 vertical(0,1,0), rear(0,0,1);
        if (!mount("head",{0,1700,115},rear,vertical)) return;
        if (style == Trim::Tern) {
            for (float s : {-1.f,1.f}) {
                mount("head",{s*43,1736,113},{s*.35f,.12f,1},vertical,1.06f);
                vane(s);
            }
        } else {
            motif(style,1);
        }

        for (float s : {-1.f,1.f}) {
            // Keep the stock side clear below the ear.
            const float ear = style == Trim::Caisson ? 129.f : style == Trim::Sounder ? 119.f : 111.f;
            mount("head",{s*ear,1710,-18},{s,0,0},vertical,.78f);
            if (style == Trim::Caisson) {
                valve();
                bend(Alloy,{s*28,1748,116},{s*34,1877,86},{s*59,1831,-156},{s*62,1758,-154},7,{1,0,0});
            } else if (style == Trim::Bobbin) {
                bend(Seal,{s*44,1702,119},{s*118,1700,121},{s*134,1650,40},{s*117,1693,10},10,vertical);
                bend(Inlay,{s*40,1714,119},{s*111,1724,120},{s*131,1675,55},{s*119,1701,9},4,vertical);
                bar(Seal,0,0,106,78,-33,9);
                for (float y : {-30.f,30.f}) bar(Alloy,0,y,116,16,7,19);
                for (int i = -3; i <= 3; ++i)
                    bar(i == 0 ? Inlay : Enamel,static_cast<float>(i)*13,0,12,51,8,21);
            } else if (style == Trim::Sounder) {
                disc(Seal,0,0,43,-36,19);
                disc(Alloy,0,0,36,18,24);
                disc(Enamel,0,0,28,23,29);
                const float h = s < 0 ? 198.f : 96.f;
                bar(Seal,-12,h/2,14,h,-1,18);
                bar(Alloy,-12,h-12,17,32,4,22);
                bar(Inlay,-12,h-4,18,8,20,24);
                disc(Inlay,0,0,10,28,33);
            } else if (style == Trim::Tern) {
                stamp(Seal,{{-74*s,0},{-54*s,30},{87*s,60},{-4*s,-25}},-32,4);
                stamp(Alloy,{{-64*s,2},{-51*s,24},{85*s,58},{-4*s,-17}},3,10);
                stamp(Inlay,{{-45*s,6},{-38*s,18},{67*s,48}},9,14);
            } else scales(-s);
        }

        // A different brow line from the front. The runner keeps its uninterrupted glass.
        if (style == Trim::Caisson) {
            mount("head",{0,1756,-157},{0,.25f,-1},vertical);
            bar(Seal,0,0,182,35,-60,7);
            bar(Alloy,0,3,179,22,5,14);
            for (float x : {-70.f,-50.f,50.f,70.f}) disc(Seal,x,3,5,13,16,6);
            bar(Inlay,0,3,55,6,13,16);
        } else if (style == Trim::Shale) {
            for (float s : {-1.f,1.f}) {
                mount("head",{s*44,1763,-140},{s*.31f,.32f,-1},vertical);
                stamp(Seal,{{0,-28},{-64*s,5},{-43*s,41},{32*s,24},{38*s,-12}},-44,5);
                stamp(Enamel,{{0,-24},{-62*s,7},{-42*s,40},{31*s,23},{36*s,-9}},4,14);
                stamp(Inlay,{{0,-17},{-52*s,10},{-26*s,7},{3*s,-8}},13,17);
            }
        }
    }

    void cuff(Trim style) {
        bar(Seal,0,0,68,112,-27,4);
        bar(Alloy,0,0,64,106,3,8);
        bar(Enamel,0,0,58,97,7,12);
        if (style == Trim::Caisson || style == Trim::Bobbin) {
            disc(Seal,0,11,26,11,15);
            disc(Alloy,0,11,21,14,20);
            disc(Seal,0,11,17,19,22);
            stamp(Inlay,{{-4,6},{4,8},{9,25}},21,24);
            bar(Inlay,0,-30,32,5,11,13);
        } else {
            for (float y : {-24.f,0.f,24.f}) {
                if (style == Trim::Sounder) bar(Inlay,0,y,30+y*.5f,10,11,15);
                else stamp(y == 0 ? Inlay : Seal,{{-22,y+10},{22,y-1},{22,y-11},{-22,y}},11,15);
            }
        }
    }
    void limbs(Trim style, bool arms, bool heavy) {
        for (float s : {-1.f,1.f}) {
            const std::string side = s > 0 ? "_R" : "_L";
            if (arms) {
                const vec3 upArm(.65f*s,.76f,0);
                const vec3 shoulder = heavy ? vec3(314*s,1456,90) : vec3(282*s,1459,75);
                if (mount("plate_shoulder"+side,shoulder,{.55f*s,.56f,1},{-.36f*s,1,0},heavy ? 1.04f : .78f))
                    motif(style,s);
                const vec3 centre(575*s,1137,heavy ? 42.f : 33.f);
                if (mount("fore"+side,centre,upArm+vec3(0,0,1),{-.76f*s,.65f,0},.85f)) cuff(style);
            } else {
                if (mount("thigh"+side,{196*s,707,-39},{s,0,.12f},{0,1,0},.82f)) motif(style,s);
                if (mount("shin"+side,{(heavy ? 196.f : 185.f)*s,327,10},{s,0,.18f},{0,1,0},.87f)) cuff(style);
                if (mount("knee"+side,{103*s,506,heavy ? -124.f : -107.f},{0,0,-1},{0,1,0},.78f)) {
                    bar(Seal,0,0,98,38,-28,4);
                    bar(Alloy,0,0,93,30,3,9);
                    bar(Enamel,0,0,85,24,8,12);
                    for (float x : {-13.f,0.f,13.f}) bar(Inlay,x,0,6,18,11,15);
                }
            }
        }
    }
};
} // namespace

void fitArmour(ModelData& data, const Dress& dress, const std::string& model) {
    for (size_t i = 0; i < kLookParts; ++i) {
        const Trim style = dress.trim[i];
        if (style == Trim::None || dress.parts[i] != model) continue;
        Bench bench(data,dress,style);
        if (i == 0) bench.head(style);
        else bench.limbs(style,i == 1,model.ends_with("_heavy"));
        bench.flush();
        return;
    }
}

} // namespace wl

