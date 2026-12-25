// Daylight in the rooms the sky does not reach (Environment::RoomDaylight): how much of the open sky's light each
// place in them gets through doors and holes, and from which side. One texture holds all of them, one behind the
// other. The includer declares SD_TEXTURE3D(RoomLight, slot) and includes frame.hlsli first.
#ifndef SD_ROOMS_HLSLI
#define SD_ROOMS_HLSLI

static const float3 kRoomPoints = float3(24.0, 10.0, 40.0);  // Environment::kMaxRoomPoints

static const float kRoomLeast = 0.022;  // what lamps throw back from the walls, everywhere

struct RoomDay {
    float inside;  // 0 outdoors .. 1 in a room
    float amount;  // of the open sky's light, from all sides
    float3 side;   // where it comes from; longer the more it does
};

// at: for a surface, a little way off it, or the light on the wall's other side would come through.
RoomDay roomDay(float3 at) {
    RoomDay r;
    r.inside = 0.0;
    r.amount = 1.0;
    r.side = 0.0;
    int count = (int)RoomParams.x;
    [loop] for (int i = 0; i < MAX_DARK_ROOMS; ++i) {
        if (i >= count) break;
        float3 lo = RoomMin[i].xyz, hi = RoomMax[i].xyz;
        float3 d = min(at - lo, hi - at);
        // Pits and trenches in its floor belong to a room, unless another room is down there.
        if (at.y < lo.y) d.y = max(d.y, min(at.y - lo.y + RoomMax[i].w, 0.0) - 0.02);
        float inside = saturate(min(d.x, min(d.y, d.z)) * 1.6 + 1.0);
        if (inside <= r.inside) continue;
        r.inside = inside;
        r.amount = 1.0 - RoomMin[i].w;
        r.side = 0.0;
        if (RoomGrid[i].w > 0.5) {
            float3 grid = saturate((at - lo) / (hi - lo)) * (RoomGrid[i].xyz - 1.0) + 0.5;
            grid.z += i * kRoomPoints.z;
            float4 t = RoomLight.SampleLevel(RoomLightSampler, grid / float3(kRoomPoints.xy, kRoomPoints.z * MAX_DARK_ROOMS), 0);
            // The eye reads a dark hall better than any screen can show it: the dark end is lifted, never to daylight.
            r.amount = pow(t.a, 1.25) * 0.85 + kRoomLeast;
            r.side = t.rgb * 2.0 - 1.0;
        }
    }
    return r;
}

// On a surface facing n, as a share of the open sky's.
float roomOnto(RoomDay r, float3 n) { return r.amount * max(1.0 + 2.0 * dot(r.side, n), 0.08); }
// Seen in a direction, as a mirror does: brighter towards the door.
float roomSeen(RoomDay r, float3 d) {
    float s = max(1.0 + 2.0 * dot(r.side, d), 0.0);
    return r.amount * (0.15 + 0.85 * s * s * 0.6);
}

#endif
