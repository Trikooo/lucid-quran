#pragma once

#include <QtGlobal>
#include <algorithm>
#include <cmath>

namespace BookLighting {

// 5 physical light directions exposed in Settings -> Appearance -> Lighting.
enum Direction {
    TopLeft  = 0, // Iconic studio window angle matching the reference book
    Left     = 1, // Dramatic low side-raking light from the left
    Top      = 2, // Balanced overhead skylight
    Right    = 3, // Dramatic low side-raking light from the right
    TopRight = 4  // Mirror studio window angle from the upper right
};

struct Config {
    int direction = TopLeft;
    bool chiaroscuro = true;
    float paperGrain = 0.65f; // [0..1], default slightly lower than 1.0 for refined everyday reading

    bool operator==(const Config &o) const {
        return direction == o.direction
            && chiaroscuro == o.chiaroscuro
            && std::fabs(paperGrain - o.paperGrain) < 0.004f;
    }
};

struct Vec3 {
    float x, y, z;
};

struct ColorMul {
    float r, g, b;
};

inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

inline float smoothstepf(float e0, float e1, float x) {
    const float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Unified 3D unit directional light vector L (points FROM surface TOWARD the light source)
// in book screen coordinates: +X right, +Y down, +Z out of screen toward reader.
inline Vec3 lightVector(int direction) {
    Vec3 v;
    switch (direction) {
    case Left:     v = { -0.86f, -0.10f, 0.50f }; break;
    case Top:      v = {  0.00f, -0.58f, 0.815f }; break;
    case Right:    v = {  0.86f, -0.10f, 0.50f }; break;
    case TopRight: v = {  0.68f, -0.50f, 0.536f }; break;
    case TopLeft:
    default:       v = { -0.68f, -0.50f, 0.536f }; break;
    }
    const float inv = 1.0f / std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return { v.x * inv, v.y * inv, v.z * inv };
}

// Physical 3D open-book page arch height z(u) in logical-height units,
// where u in [-1, 1] spans the full open spread (u = 0 at sewn spine, -1 left outer edge, +1 right outer edge).
// Authentic elastic cantilever arch: steep rise out of the bound spine, broad crest near |u|=0.26,
// then gentle settle toward the outer fore-edge stack!
inline float pageArchHeight(float u, float stackAsym = 0.0f) {
    const float s = clampf(std::fabs(u), 0.0f, 1.0f);
    // Subtle asymmetry from thick vs thin page stacks (Page 1..604)
    const float sideLift = (u < 0.0f) ? (1.0f - 0.14f * stackAsym) : (1.0f + 0.14f * stackAsym);
    const float rise = 1.0f - std::exp(-s / 0.095f);
    const float settle = 1.0f - 0.24f * smoothstepf(0.24f, 0.96f, s);
    return 0.118f * sideLift * std::pow(rise, 1.12f) * settle;
}

// Analytic slope dz/du of pageArchHeight(u) via tight central difference.
inline float pageArchSlope(float u, float stackAsym = 0.0f) {
    constexpr float eps = 0.0025f;
    const float u0 = clampf(u - eps, -1.0f, 1.0f);
    const float u1 = clampf(u + eps, -1.0f, 1.0f);
    return (pageArchHeight(u1, stackAsym) - pageArchHeight(u0, stackAsym)) / std::max(1e-4f, u1 - u0);
}

// True 1D height-field raymarch horizon shadow at position u in [-1, 1] along light L.
// Returns visibility in [0, 1] (0 = shadowed by opposite page arch, 1 = fully lit).
// Automatically produces the razor-accurate asymmetric spine cast shadow observed in real books:
// when light comes from the left (lx < 0), the elevated left page casts a crisp, narrow shadow
// onto the innermost crease of the bright, light-facing right page!
inline float evalSpineCastShadow(float u, const Vec3 &L, float stackAsym = 0.0f) {
    if (std::fabs(L.x) < 0.04f)
        return 1.0f;

    const float z0 = pageArchHeight(u, stackAsym);
    // Step direction TOWARD the light source along the X axis
    const float stepDir = (L.x > 0.0f) ? 1.0f : -1.0f;
    // Ray slope dz/d|u| toward light (calibrated to open-book studio shadow reach ~u = 0.03)
    const float raySlope = (L.z / std::fabs(L.x)) * 0.46f;

    float maxOcc = 0.0f;
    // 14 crisp ray steps toward the light across the spine basin
    for (int i = 1; i <= 14; ++i) {
        const float dist = 0.007f * float(i) + 0.0018f * float(i * i);
        const float us = u + stepDir * dist;
        if (us < -1.0f || us > 1.0f)
            break;
        const float zs = pageArchHeight(us, stackAsym);
        const float rayZ = z0 + raySlope * dist;
        const float occ = (zs - rayZ) / std::max(0.010f, 0.014f + 0.12f * dist);
        if (occ > maxOcc)
            maxOcc = occ;
    }
    return 1.0f - clampf(maxOcc, 0.0f, 1.0f);
}

// Dramatic chiaroscuro window sunlight shaft factor in [0, 1] at unified book coordinates
// (bookU, bookV) where [0..1] x [0..1] spans the outer hardcover board (and extends smoothly onto desk).
// Automatically follows the selected Light Direction!
inline float evalChiaroscuroBeam(float bookU, float bookV, int direction) {
    // Beam axis direction vector (direction light TRAVELS across the book)
    float tx = 0.74f, ty = 0.67f;
    float cx = 0.50f, cy = 0.49f;
    float halfW = 0.255f;

    switch (direction) {
    case Left:
        tx = 0.96f; ty = 0.28f;
        cx = 0.48f; cy = 0.50f;
        halfW = 0.28f;
        break;
    case Top:
        tx = 0.06f; ty = 0.998f;
        cx = 0.50f; cy = 0.48f;
        halfW = 0.30f;
        break;
    case Right:
        tx = -0.96f; ty = 0.28f;
        cx = 0.52f; cy = 0.50f;
        halfW = 0.28f;
        break;
    case TopRight:
        tx = -0.74f; ty = 0.67f;
        cx = 0.50f; cy = 0.49f;
        halfW = 0.255f;
        break;
    case TopLeft:
    default:
        tx = 0.74f; ty = 0.67f;
        cx = 0.50f; cy = 0.49f;
        halfW = 0.255f;
        break;
    }

    const float du = bookU - cx;
    const float dv = bookV - cy;
    // Signed distance perpendicular to light beam + distance along beam (for realistic penumbra widening)
    const float perp = std::fabs(du * (-ty) + dv * tx);
    const float along = clampf(du * tx + dv * ty + 0.65f, 0.0f, 1.5f);
    const float penumbra = 0.095f + 0.055f * along;
    return smoothstepf(halfW + penumbra, halfW - penumbra, perp);
}

// Unified RGB lighting multiplier for chiaroscuro beam vs room ambient shadow at (bookU, bookV).
// Always keeps Arabic calligraphy comfortable to read even in the shadowed region!
inline ColorMul evalChiaroscuroColorMul(float bookU, float bookV, const Config &cfg, bool dark, bool isSepia) {
    if (!cfg.chiaroscuro)
        return { 1.0f, 1.0f, 1.0f };

    const float beam = evalChiaroscuroBeam(bookU, bookV, cfg.direction);
    if (dark) {
        // Night Ink: serene moonlight/warm-desk chiaroscuro contrast
        return {
            lerpf(0.76f, 1.14f, beam),
            lerpf(0.78f, 1.11f, beam),
            lerpf(0.84f, 1.05f, beam)
        };
    }
    if (isSepia) {
        // Warm Sepia: golden-hour window shaft over rich warm room shadow
        return {
            lerpf(0.79f, 1.06f, beam),
            lerpf(0.785f, 1.045f, beam),
            lerpf(0.77f, 1.01f, beam)
        };
    }
    // Mushaf Paper: calibrated studio-photo sunlit window shaft (~0.74 shadow-to-sun ratio)
    return {
        lerpf(0.79f, 1.055f, beam),
        lerpf(0.785f, 1.045f, beam),
        lerpf(0.775f, 1.015f, beam)
    };
}

// Compute physically accurate asymmetric open-book page lighting multiplier at spread position
// (u in [-1, 1], v in [0, 1]) combining:
//   1) True 3D arch surface normal N(u) dot L (asymmetric across the spine!)
//   2) True 1D height-field raycast shadow cast by the opposite page arch across the spine
//   3) Physical V-cavity sky occlusion right at the sewn spine crease
//   4) Warm inter-page radiosity bounce inside the shadowed curve
//   5) Subtle page-wide directional fall-off + optional dramatic chiaroscuro sunlight shaft
inline ColorMul evalPageLighting(float u,
                                 float v,
                                 const Config &cfg,
                                 bool dark,
                                 bool isSepia,
                                 float stackAsym = 0.0f) {
    const Vec3 L = lightVector(cfg.direction);
    const float slopeX = pageArchSlope(u, stackAsym);
    // Gentle vertical tension wobble near top/bottom bound edges
    const float absU = std::fabs(u);
    const float endAO = 1.0f - (dark ? 0.14f : 0.08f) * std::exp(-absU / 0.14f)
                             * (std::exp(-v * 10.0f) + std::exp(-(1.0f - v) * 10.0f));

    // Unit 3D surface normal N = normalize(-dz/du, 0, 1)
    // Note: near spine on LEFT page (u < 0), slopeX < 0 -> nx > 0 (tilts rightward, AWAY from left light).
    // Near spine on RIGHT page (u > 0), slopeX > 0 -> nx < 0 (tilts leftward, FACING left light!).
    const float nx0 = -slopeX * 1.15f;
    const float invN = 1.0f / std::sqrt(nx0 * nx0 + 1.0f);
    const float nx = nx0 * invN;
    const float nz = invN;

    // Direct Lambertian shading relative to flat horizontal reference (L.z)
    const float ndotl = std::max(0.0f, nx * L.x + nz * L.z);
    const float flatNdotl = std::max(0.15f, L.z);
    const float directRatio = ndotl / flatNdotl;

    // True horizon cast shadow from the opposite page's elevated arch
    const float castVis = evalSpineCastShadow(u, L, stackAsym);

    // Narrow sewn-spine V-cavity sky occlusion (crisp dark stitch valley strictly at |u| < 0.012)
    const float creaseAO = 1.0f - (dark ? 0.44f : 0.34f) * std::exp(-absU / 0.0085f);

    // Ambient sky/room bounce + direct light balance (keeps shadowed curve luminous ~0.68 like real paper)
    const float ambWeight = dark ? 0.50f : 0.54f;
    const float dirWeight = 1.0f - ambWeight;

    // Gentle directional fall-off across the full spread from light side to far side
    const float spreadGrad = 1.0f + (u * L.x * 0.055f) + ((v - 0.45f) * L.y * 0.045f);

    // Subtle outer fore-edge roll-off shadow (3% outermost strip)
    const float outerRoll = 1.0f - (dark ? 0.11f : 0.040f) * smoothstepf(0.955f, 1.0f, absU);

    // Subtle convex arch sheen on the light-facing slope near the crest
    const float hx = L.x;
    const float hz = L.z + 1.0f;
    const float invH = 1.0f / std::sqrt(hx * hx + hz * hz);
    const float ndoth = std::max(0.0f, (nx * hx + nz * hz) * invH);
    const float sheen = std::pow(ndoth, 14.0f) * castVis * (dark ? 0.022f : 0.032f);

    // Physical single-bounce warm inter-page radiosity:
    // The brightly sunlit opposite slope acts as a warm ivory diffuser shining straight back into
    // the shadowed slope's inner valley (peaking near |u| = 0.025, matching studio-book measurements!).
    const bool onShadowedSlope = (u * L.x > 0.0f);
    const float bounceEnv = onShadowedSlope
        ? (smoothstepf(0.002f, 0.018f, absU) * std::exp(-absU / 0.052f) * std::fabs(L.x))
        : 0.0f;
    const float bounceLum = bounceEnv * (dark ? 0.06f : 0.19f);

    // Combined scalar illumination (unclipped sunlit slope <= 1.055x, crisp stitch crease ~0.50x)
    const float directTerm = clampf(directRatio, 0.0f, 1.14f) * castVis;
    const float lum = clampf((ambWeight * creaseAO + dirWeight * directTerm * (0.42f + 0.58f * creaseAO) + bounceLum)
                             * endAO * spreadGrad * outerRoll + sheen,
                             dark ? 0.24f : 0.49f,
                             1.055f);

    // Warm paper-to-paper radiosity tint: shadowed curves & inter-page bounce warm gently
    const float shDepth = clampf(1.0f - lum, 0.0f, 0.55f);
    const float warmGain = shDepth * 0.55f + bounceEnv * 0.45f;
    const float rRad = dark ? (1.0f - shDepth * 0.04f) : (1.0f + warmGain * 0.13f);
    const float gRad = dark ? 1.0f                     : (1.0f + warmGain * 0.02f);
    const float bRad = dark ? (1.0f + shDepth * 0.08f) : (1.0f - warmGain * 0.17f);

    // Unified book-space chiaroscuro beam
    const float bookU = 0.5f + 0.46f * u; // maps spread [-1, 1] into outer-board [0.04, 0.96]
    const float bookV = 0.03f + 0.94f * v;
    const ColorMul ch = evalChiaroscuroColorMul(bookU, bookV, cfg, dark, isSepia);

    return {
        clampf(lum * rRad * ch.r, 0.18f, 1.08f),
        clampf(lum * gRad * ch.g, 0.18f, 1.07f),
        clampf(lum * bRad * ch.b, 0.18f, 1.05f)
    };
}

} // namespace BookLighting
