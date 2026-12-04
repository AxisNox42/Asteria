#pragma once
// ─────────────────────────────────────────────────────────────
// Regulus laser look. The fired buff / strike lasers went back to the instant
// buff-coloured flash on 2026-12-04 (EntityDraw.cpp); the white core with
// rainbow fringes (kFlash, kErase, kFringeHue) is still the nightmare royal
// wave's band.
// Kept free of game headers so tests can include it on its own.
// ─────────────────────────────────────────────────────────────
#include <algorithm>
#include <cmath>

namespace regulus_look {

inline constexpr float kFlash = 0.06f;
inline constexpr float kErase = 0.20f;
inline constexpr float kFringeHue = 0.17f;   // turns either side of the beam colour
inline constexpr float kLife = kFlash + kErase;

// A colour turned by `hue` turns (r, g, b in 0-1, in place).
inline void ShiftHue(float& r, float& g, float& b, float hue) {
    const float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b));
    const float d = mx - mn;
    float h = 0.0f;
    if (d > 1e-6f) {
        if (mx == r) h = std::fmod((g - b) / d + 6.0f, 6.0f);
        else if (mx == g) h = (b - r) / d + 2.0f;
        else h = (r - g) / d + 4.0f;
        h /= 6.0f;
    }
    const float s = mx > 1e-6f ? d / mx : 0.0f, v = mx;
    h = std::fmod(h + hue + 10.0f, 1.0f) * 6.0f;
    const int i = (int)h % 6;
    const float f = h - std::floor(h);
    const float p = v * (1.0f - s), q = v * (1.0f - s * f), t = v * (1.0f - s * (1.0f - f));
    switch (i) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    default: r = v; g = p; b = q; break;
    }
}

// ── Warning before a laser (2026-12-04, Docs/Plans/2026-12-04_레굴루스_피해범위_표시.md) ──
// The warning is drawn as a corridor as wide as the hit (two edge lines at
// the hit half-width, a pale centre line) in the fired laser's buff colour,
// readable from its first frame. `u` runs 0 -> 1 over
// the warning.
inline constexpr float kWarnAlphaStart = 0.45f;
inline constexpr float kWarnAlphaEnd = 0.90f;
inline constexpr float kWarnSqueeze = 0.15f;   // last share of the warning: the edges close on the centre

inline float WarnAlpha(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    return kWarnAlphaStart + (kWarnAlphaEnd - kWarnAlphaStart) * u;
}

// Distance of the corridor edges from the centre line.
inline float WarnEdge(float u, float hitHalfWidth) {
    u = std::clamp(u, 0.0f, 1.0f);
    const float s = std::clamp((u - (1.0f - kWarnSqueeze)) / kWarnSqueeze, 0.0f, 1.0f);
    return hitHalfWidth * (1.0f - 0.85f * s);
}

}  // namespace regulus_look
