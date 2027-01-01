#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Terrain and water preview. Keep the water calculation in sync with gpu.frag.
namespace surface {
using Color = uint32_t;
inline Color tint(Color a, Color b, float t) {
    unsigned k = unsigned(std::clamp(t, 0.f, 1.f) * 256);
    return ((((a & 0xff00ff) * (256 - k) + (b & 0xff00ff) * k) >> 8) & 0xff00ff) |
           ((((a & 0xff00) * (256 - k) + (b & 0xff00) * k) >> 8) & 0xff00);
}

// Central differences estimate the surface normal at each grid vertex.
// A soft directional key preserves detail already baked into the terrain.
inline Color terrain(Color color, float dx, float dy) {
    float cosine = (.80f + .48f * dx - .36f * dy) / std::sqrt(1 + dx * dx + dy * dy);
    float gain = .64f + .43f * std::max(0.f, cosine);
    return gain <= 1 ? tint(0, color, gain) : tint(color, 0xffefcf, gain - 1);
}

inline float wave(float x) {
    float y = (x - std::floor(x)) * 2 - 1;
    return 1 - 2 * std::abs(y);
}

// World-anchored wave bands keep the detail stationary when panning or
// sculpting. Fade out short wavelengths in the distance to limit aliasing.
inline Color water(Color bed, float depth, float x, float y, float distance) {
    if (depth <= 0)
        return bed;
    float warp = wave(.085f * x - .161f * y) + .6f * wave(.44f * x + .29f * y);
    float a = wave(.133f * x + .41f * y);
    float b = wave(-.27f * x + .69f * y + a * .18f);
    float n = wave(.38f * x + 1.56f * y + b * .22f + warp * .55f) + .6f * b + .4f * a;
    float fade = std::clamp(1.3f - distance / 100.f, 0.f, 1.f);
    Color water = tint(0x569388, 0x184256, depth / (depth + 1.6f));
    water = tint(water, 0xbddeeb,
                 .12f + n * .055f * fade + std::clamp((n - 1.48f) * .76f, 0.f, .34f) * fade);
    return depth >= .608f ? water : tint(bed, water, .24f + depth * 1.25f);
}
} // namespace surface
